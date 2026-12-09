/*
 * Minimal file system: read-only QVFS image in MRAM + writable RAM files.
 */
#include "mramfs.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "platform.h"

#define QVFS_MAGIC 0x53465651u /* "QVFS" little endian */
#define QVFS_NAME_LEN 120

struct qvfs_header {
	uint32_t magic;
	uint32_t version;
	uint32_t count;
	uint32_t reserved;
};

struct qvfs_entry {
	char name[QVFS_NAME_LEN];
	uint32_t offset;
	uint32_t size;
};

#define FD_BASE 3
#define MAX_FDS 32
#define MAX_RAM_FILES 16

struct ram_file {
	char name[QVFS_NAME_LEN];
	uint8_t *data;
	uint32_t size;
	uint32_t cap;
};

struct open_file {
	int used;
	const uint8_t *ro_data; /* read-only image file */
	struct ram_file *rf;    /* or writable RAM file */
	uint32_t size;
	uint32_t pos;
};

static const struct qvfs_header *hdr;
static const struct qvfs_entry *entries;
static struct ram_file ram_files[MAX_RAM_FILES];
static struct open_file fds[MAX_FDS];

/* normalise "./id1/PAK0.PAK" -> "id1/pak0.pak" */
static void normalise(const char *in, char *out) {
	while (in[0] == '.' && in[1] == '/') in += 2;
	while (*in == '/') in++;
	size_t i = 0;
	for (; in[i] && i < QVFS_NAME_LEN - 1; i++) out[i] = (char)tolower((unsigned char)in[i]);
	out[i] = 0;
}

int mramfs_init(void) {
	const struct qvfs_header *h = (const struct qvfs_header *)MRAM_ROOT_BASE;
	if (h->magic != QVFS_MAGIC || h->version != 1) {
		hdr = NULL;
		return -1;
	}
	hdr = h;
	entries = (const struct qvfs_entry *)(h + 1);
	return (int)h->count;
}

static const struct qvfs_entry *find_entry(const char *name) {
	if (!hdr) return NULL;
	for (uint32_t i = 0; i < hdr->count; i++)
		if (strncmp(entries[i].name, name, QVFS_NAME_LEN) == 0) return &entries[i];
	return NULL;
}

static struct ram_file *find_ram_file(const char *name, int create) {
	for (int i = 0; i < MAX_RAM_FILES; i++)
		if (ram_files[i].data && strcmp(ram_files[i].name, name) == 0) return &ram_files[i];
	if (!create) return NULL;
	for (int i = 0; i < MAX_RAM_FILES; i++) {
		if (!ram_files[i].data) {
			strcpy(ram_files[i].name, name);
			ram_files[i].cap = 4096;
			ram_files[i].data = malloc(ram_files[i].cap);
			ram_files[i].size = 0;
			return ram_files[i].data ? &ram_files[i] : NULL;
		}
	}
	return NULL;
}

const void *mramfs_map(const char *path, uint32_t *size) {
	char name[QVFS_NAME_LEN];
	normalise(path, name);
	const struct qvfs_entry *e = find_entry(name);
	if (!e) return NULL;
	if (size) *size = e->size;
	return (const uint8_t *)hdr + e->offset;
}

int mramfs_open(const char *path, int flags) {
	char name[QVFS_NAME_LEN];
	normalise(path, name);

	int slot = -1;
	for (int i = 0; i < MAX_FDS; i++)
		if (!fds[i].used) {
			slot = i;
			break;
		}
	if (slot < 0) {
		errno = EMFILE;
		return -1;
	}
	struct open_file *of = &fds[slot];
	memset(of, 0, sizeof(*of));

	int acc = flags & O_ACCMODE;
	if (acc == O_RDONLY) {
		/* RAM files shadow image files (a file written in this session) */
		struct ram_file *rf = find_ram_file(name, 0);
		if (rf) {
			of->rf = rf;
			of->size = rf->size;
		} else {
			const struct qvfs_entry *e = find_entry(name);
			if (!e) {
				errno = ENOENT;
				return -1;
			}
			of->ro_data = (const uint8_t *)hdr + e->offset;
			of->size = e->size;
		}
	} else {
		struct ram_file *rf = find_ram_file(name, (flags & O_CREAT) != 0);
		if (!rf) {
			errno = (flags & O_CREAT) ? ENOSPC : ENOENT;
			return -1;
		}
		if (flags & O_TRUNC) rf->size = 0;
		of->rf = rf;
		of->size = rf->size;
		if (flags & O_APPEND) of->pos = rf->size;
	}
	of->used = 1;
	return slot + FD_BASE;
}

static struct open_file *get(int fd) {
	int i = fd - FD_BASE;
	if (i < 0 || i >= MAX_FDS || !fds[i].used) return NULL;
	return &fds[i];
}

int mramfs_is_open(int fd) { return get(fd) != NULL; }

int mramfs_close(int fd) {
	struct open_file *of = get(fd);
	if (!of) {
		errno = EBADF;
		return -1;
	}
	of->used = 0;
	return 0;
}

int mramfs_read(int fd, void *buf, size_t len) {
	struct open_file *of = get(fd);
	if (!of) {
		errno = EBADF;
		return -1;
	}
	uint32_t size = of->rf ? of->rf->size : of->size;
	if (of->pos >= size) return 0;
	if (len > size - of->pos) len = size - of->pos;
	const uint8_t *src = of->rf ? of->rf->data : of->ro_data;
	memcpy(buf, src + of->pos, len);
	of->pos += (uint32_t)len;
	return (int)len;
}

int mramfs_write(int fd, const void *buf, size_t len) {
	struct open_file *of = get(fd);
	if (!of || !of->rf) {
		errno = EBADF;
		return -1;
	}
	struct ram_file *rf = of->rf;
	uint32_t end = of->pos + (uint32_t)len;
	if (end > rf->cap) {
		uint32_t cap = rf->cap;
		while (cap < end) cap *= 2;
		uint8_t *p = realloc(rf->data, cap);
		if (!p) {
			errno = ENOSPC;
			return -1;
		}
		rf->data = p;
		rf->cap = cap;
	}
	memcpy(rf->data + of->pos, buf, len);
	of->pos = end;
	if (end > rf->size) rf->size = end;
	return (int)len;
}

long mramfs_lseek(int fd, long offset, int whence) {
	struct open_file *of = get(fd);
	if (!of) {
		errno = EBADF;
		return -1;
	}
	long size = of->rf ? (long)of->rf->size : (long)of->size;
	long base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (long)of->pos : size;
	long np = base + offset;
	if (np < 0) {
		errno = EINVAL;
		return -1;
	}
	of->pos = (uint32_t)np;
	return np;
}

long mramfs_size(int fd) {
	struct open_file *of = get(fd);
	if (!of) return -1;
	return of->rf ? (long)of->rf->size : (long)of->size;
}
