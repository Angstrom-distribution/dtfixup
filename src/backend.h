/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef BACKEND_H
#define BACKEND_H
#include <stddef.h>
#include <stdint.h>
#include "dt.h"

/* A place to look for the block: an MTD device by name and an offset in it. */
struct block_source {
	const char *mtd_name;
	uint64_t offset;
};

struct backend_option {
	const char *name;       /* with the leading dashes */
	const char *value;      /* name of the value for the usage text, or NULL */
	const char *help;
};

/* What decoding found out about the unit. */
struct unit {
	char variant[16];       /* short model name for the result line */
	const char *dtb;        /* file name of the base device tree */
	const char *dtb_compat; /* compatible the base must carry */
};

struct backend {
	const char *name;
	const char *const *compatible;          /* root compatibles, NULL-terminated */
	const struct block_source *sources;     /* tried in order, NULL-terminated */
	size_t block_size;                      /* bytes to read */
	size_t state_size;                      /* zeroed before use */
	const struct backend_option *options;   /* or NULL */
	const void *data;                       /* for a file that serves several boards */

	/* Returns -1 for an unusable value. */
	int (*set_option)(void *state, const char *name, const char *value);
	/*
	 * Fills state and unit. Returns NULL, or the reason the block is
	 * rejected. May run several times, once per source.
	 */
	const char *(*decode)(const struct backend *be, void *state,
			      const uint8_t *b, size_t len, struct unit *u);
	/* Prints every field; returns the number of values worth a look. */
	int (*print)(const struct backend *be, const void *state,
		     const uint8_t *b, size_t len);
	/* Applies the block with the dt_ helpers; dt_fail() refuses. */
	void (*edit)(const struct backend *be, const void *state, struct dt *x);
};

/* All backends, NULL-terminated. */
extern const struct backend *const backends[];

const struct backend *backend_by_name(const char *name);
/* Picks by a root compatible property: strings, each with its NUL. */
const struct backend *backend_by_compatible(const char *list, size_t len);

/* Finds the number of a named device in a /proc/mtd style file, or -1. */
int mtd_find(const char *procfile, const char *name);

struct block {
	uint8_t *data;
	size_t len;
	char where[4096];       /* file it came from */
	char err[4400];         /* set on failure */
};

/*
 * Reads and decodes the block: from path at offset, or with a NULL path from
 * the first source of the backend that holds a valid one.
 */
int block_load(const struct backend *be, void *state, const char *path,
	       uint64_t offset, const char *procfile, const char *devdir,
	       struct unit *u, struct block *blk);
#endif
