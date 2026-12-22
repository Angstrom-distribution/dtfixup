// SPDX-License-Identifier: GPL-2.0-only
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "backend.h"
#include "fileio.h"

const struct backend *backend_by_name(const char *name)
{
	size_t i;

	for (i = 0; backends[i]; i++)
		if (!strcmp(backends[i]->name, name))
			return backends[i];
	return NULL;
}

const struct backend *backend_by_compatible(const char *list, size_t len)
{
	const char *s, *end;
	size_t i, j;

	for (s = list; s < list + len; s = end + 1) {
		end = memchr(s, '\0', (size_t)(list + len - s));
		if (!end)
			break;
		for (i = 0; backends[i]; i++)
			for (j = 0; backends[i]->compatible[j]; j++)
				if (!strcmp(backends[i]->compatible[j], s))
					return backends[i];
	}
	return NULL;
}

int mtd_find(const char *procfile, const char *name)
{
	char line[256], label[128];
	unsigned int idx;
	int found = -1;
	FILE *f = fopen(procfile, "r");

	if (!f)
		return -1;
	while (found < 0 && fgets(line, sizeof(line), f))
		if (sscanf(line, "mtd%u: %*x %*x \"%127[^\"]\"", &idx, label) == 2 &&
		    !strcmp(label, name))
			found = (int)idx;
	fclose(f);
	return found;
}

static int try_block(const struct backend *be, void *state, const char *path,
		     uint64_t offset, struct unit *u, struct block *blk)
{
	const char *err;

	free(blk->data);
	snprintf(blk->where, sizeof(blk->where), "%s", path);
	blk->data = (uint8_t *)slurp(path, offset, be->block_size, &blk->len);
	if (!blk->data) {
		snprintf(blk->err, sizeof(blk->err), "cannot read %s: %s",
			 blk->where, strerror(errno));
		return -1;
	}
	memset(u, 0, sizeof(*u));
	err = be->decode(be, state, blk->data, blk->len, u);
	if (!err)
		return 0;
	if (offset)
		snprintf(blk->err, sizeof(blk->err), "%s at 0x%llx: %s", blk->where,
			 (unsigned long long)offset, err);
	else
		snprintf(blk->err, sizeof(blk->err), "%s: %s", blk->where, err);
	free(blk->data);
	blk->data = NULL;
	return -1;
}

int block_load(const struct backend *be, void *state, const char *path,
	       uint64_t offset, const char *procfile, const char *devdir,
	       struct unit *u, struct block *blk)
{
	const struct block_source *s;
	char dev[256];
	size_t n;
	int tried = 0, idx;

	memset(blk, 0, sizeof(*blk));
	if (path)
		return try_block(be, state, path, offset, u, blk);

	for (s = be->sources; s->mtd_name; s++) {
		idx = mtd_find(procfile, s->mtd_name);
		if (idx < 0)
			continue;
		if (tried++)
			printf("skip  %s\n", blk->err);
		snprintf(dev, sizeof(dev), "%s/mtd%d", devdir, idx);
		if (!try_block(be, state, dev, s->offset, u, blk))
			return 0;
	}
	if (tried)
		return -1;
	n = (size_t)snprintf(blk->err, sizeof(blk->err), "no MTD partition named ");
	for (s = be->sources; s->mtd_name; s++)
		n += (size_t)snprintf(blk->err + n, sizeof(blk->err) - n, "%s%s",
				      s == be->sources ? "" : " or ", s->mtd_name);
	snprintf(blk->err + n, sizeof(blk->err) - n, "; use --mtd");
	return -1;
}
