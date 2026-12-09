/*
 * Minimal newlib system call layer for bare-metal operation.
 * stdout/stderr go to UART0, other files are served by mramfs (MRAM image + RAM files).
 */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/times.h>

#include "bsp.h"
#include "mramfs.h"

#undef errno
extern int errno;

extern char _end[];       /* from link.ld */
extern char __heap_end[]; /* from link.ld */

static char *heap_ptr = _end;

void *_sbrk(ptrdiff_t incr) {
	char *prev = heap_ptr;
	if (heap_ptr + incr > __heap_end || heap_ptr + incr < _end) {
		errno = ENOMEM;
		return (void *)-1;
	}
	heap_ptr += incr;
	return prev;
}

int _write(int fd, const char *buf, int len) {
	if (fd != 1 && fd != 2) return mramfs_write(fd, buf, (size_t)len);
	for (int i = 0; i < len; i++) {
		if (buf[i] == '\n') uart_putc('\r');
		uart_putc(buf[i]);
	}
	return len;
}

int _read(int fd, char *buf, int len) {
	if (fd != 0) return mramfs_read(fd, buf, (size_t)len);
	int n = 0;
	while (n < len) {
		int c = uart_getc();
		if (c < 0) break;
		buf[n++] = (char)c;
	}
	return n;
}

int _open(const char *path, int flags, int mode) {
	(void)mode;
	return mramfs_open(path, flags);
}

int _close(int fd) {
	if (fd <= 2) return 0;
	return mramfs_close(fd);
}

int _lseek(int fd, int offset, int whence) {
	if (fd <= 2) return 0;
	return (int)mramfs_lseek(fd, offset, whence);
}

int _fstat(int fd, struct stat *st) {
	memset(st, 0, sizeof(*st));
	if (fd <= 2) {
		st->st_mode = S_IFCHR;
		return 0;
	}
	long size = mramfs_size(fd);
	if (size < 0) {
		errno = EBADF;
		return -1;
	}
	st->st_mode = S_IFREG;
	st->st_size = size;
	st->st_blksize = 4096;
	return 0;
}

int _stat(const char *path, struct stat *st) {
	int fd = mramfs_open(path, 0);
	if (fd < 0) return -1;
	int r = _fstat(fd, st);
	mramfs_close(fd);
	return r;
}

int _unlink(const char *path) {
	(void)path;
	errno = ENOENT;
	return -1;
}

int _isatty(int fd) { return fd <= 2; }

int _gettimeofday(struct timeval *tv, void *tz) {
	(void)tz;
	uint64_t us = time_us();
	tv->tv_sec = (time_t)(us / 1000000);
	tv->tv_usec = (suseconds_t)(us % 1000000);
	return 0;
}

clock_t _times(struct tms *buf) {
	clock_t t = (clock_t)time_us();
	if (buf) {
		buf->tms_utime = t;
		buf->tms_stime = 0;
		buf->tms_cutime = 0;
		buf->tms_cstime = 0;
	}
	return t;
}

int _getpid(void) { return 1; }

int _kill(int pid, int sig) {
	(void)pid;
	(void)sig;
	errno = EINVAL;
	return -1;
}

void _exit(int code) { bsp_poweroff(code); }

/* newlib's __libc_init_array may call these */
void __attribute__((weak)) _init(void) {}
void __attribute__((weak)) _fini(void) {}
