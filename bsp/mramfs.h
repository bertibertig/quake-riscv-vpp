/*
 * Minimal file system for bare-metal programs on RISC-V VP++:
 *  - read-only files from a "QVFS" image in the MRAM (see scripts/mkimage.py)
 *  - writable files kept in RAM (lost at power-off), e.g. config.cfg, savegames
 * Used by the newlib syscalls (_open/_read/_write/_lseek/_close/_fstat).
 */
#ifndef BSP_MRAMFS_H
#define BSP_MRAMFS_H

#include <stddef.h>
#include <stdint.h>

/* returns number of files in the image, or -1 if no valid image is mapped */
int mramfs_init(void);

int mramfs_open(const char *path, int flags);
int mramfs_close(int fd);
int mramfs_read(int fd, void *buf, size_t len);
int mramfs_write(int fd, const void *buf, size_t len);
long mramfs_lseek(int fd, long offset, int whence);
long mramfs_size(int fd);
int mramfs_is_open(int fd);

/* direct (zero-copy) access to a read-only file in the image; NULL if not found */
const void *mramfs_map(const char *path, uint32_t *size);

#endif /* BSP_MRAMFS_H */
