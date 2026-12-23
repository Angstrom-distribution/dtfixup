// SPDX-License-Identifier: GPL-2.0-only
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include "fileio.h"

char *slurp(const char *path, uint64_t offset, size_t max, size_t *len)
{
	FILE *f = fopen(path, "rb");
	char *d, *bigger;
	size_t cap = max ? max : 1 << 16, n = 0, r;
	int e;

	if (!f)
		return NULL;
	if (offset && fseeko(f, (off_t)offset, SEEK_SET)) {
		e = errno;
		fclose(f);
		errno = e;
		return NULL;
	}
	d = malloc(cap + 1);
	while (d && (r = fread(d + n, 1, cap - n, f)) > 0) {
		n += r;
		if (n == cap) {
			if (max)
				break;
			cap *= 2;
			bigger = realloc(d, cap + 1);
			if (!bigger)
				free(d);
			d = bigger;
		}
	}
	if (!d || ferror(f)) {
		e = d ? errno : ENOMEM;
		free(d);
		fclose(f);
		errno = e;
		return NULL;
	}
	fclose(f);
	d[n] = '\0';
	*len = n;
	return d;
}

int path_join(char *out, size_t n, const char *dir, const char *file)
{
	int r = snprintf(out, n, "%s/%s", dir, file);

	return r < 0 || (size_t)r + 64 > n ? -1 : 0;
}

/* Without this a power cut can undo a rename that was already reported as done. */
static int sync_dir_of(const char *path)
{
	char dir[4096], *slash;
	int fd, rc;

	snprintf(dir, sizeof(dir), "%s", path);
	slash = strrchr(dir, '/');
	if (slash)
		*slash = '\0';
	fd = open(!slash ? "." : *dir ? dir : "/", O_RDONLY | O_DIRECTORY);
	if (fd < 0)
		return -1;
	rc = fsync(fd);
	close(fd);
	/* EINVAL: the file system has no fsync for directories. */
	return rc && errno != EINVAL ? -1 : 0;
}

static int write_all(int fd, const char *data, size_t n)
{
	int rc = 0;

	while (n) {
		ssize_t w = write(fd, data, n);

		if (w < 0 && errno == EINTR)
			continue;
		if (w <= 0) {
			rc = -1;
			break;
		}
		data += w;
		n -= (size_t)w;
	}
	if (!rc)
		rc = fsync(fd);
	if (close(fd))
		rc = -1;
	return rc;
}

/* Rename within one directory keeps the file whole across a power cut. */
int write_atomic(const char *path, const char *data, size_t n)
{
	char tmp[4096], *back;
	struct stat old;
	size_t bl;
	int fd;

	snprintf(tmp, sizeof(tmp), "%s.tmp-dtfixup", path);
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0)
		return -1;
	/* Best effort: vfat has no modes to keep. */
	if (!lstat(path, &old) && S_ISREG(old.st_mode) && fchmod(fd, old.st_mode & 07777))
		printf("cannot keep the mode of %s\n", path);
	if (write_all(fd, data, n) || rename(tmp, path)) {
		unlink(tmp);
		return -1;
	}
	if (sync_dir_of(path))
		return -1;
	back = slurp(path, 0, 0, &bl);
	if (!back || bl != n || memcmp(back, data, n)) {
		free(back);
		return -1;
	}
	free(back);
	return 0;
}

static void backup_stamp(char *ts, size_t n)
{
	time_t t = time(NULL);
#ifdef __KLIBC__
	/* klibc has no calendar functions. */
	snprintf(ts, n, "%lld", (long long)t);
#else
	struct tm tm;

	gmtime_r(&t, &tm);
	strftime(ts, n, "%Y%m%d-%H%M%S", &tm);
#endif
}

int backup_file(const char *path, const char *data, size_t n)
{
	char ts[32], bak[4200];
	int fd = -1;

	backup_stamp(ts, sizeof(ts));
	for (int i = 0; i < 100; i++) {
		if (i)
			snprintf(bak, sizeof(bak), "%s.bak-%s.%d", path, ts, i);
		else
			snprintf(bak, sizeof(bak), "%s.bak-%s", path, ts);
		fd = open(bak, O_WRONLY | O_CREAT | O_EXCL, 0644);
		if (fd >= 0 || errno != EEXIST)
			break;
	}
	if (fd < 0)
		return -1;
	if (write_all(fd, data, n)) {
		unlink(bak);
		return -1;
	}
	printf("backup: %s\n", bak);
	return 0;
}
