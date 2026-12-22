/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef FILEIO_H
#define FILEIO_H
#include <stddef.h>
#include <stdint.h>

/*
 * Reads up to max bytes from offset, or the whole rest when max is 0. The
 * result is malloc'd and NUL-terminated. Returns NULL with errno set.
 */
char *slurp(const char *path, uint64_t offset, size_t max, size_t *len);

/* Joins two paths; -1 when the result leaves no room for a file name suffix. */
int path_join(char *out, size_t n, const char *dir, const char *file);

/* Replaces path by a synced rename and reads the result back. */
int write_atomic(const char *path, const char *data, size_t n);

/* Saves data as <path>.bak-<UTC time>, never over an existing file. */
int backup_file(const char *path, const char *data, size_t n);
#endif
