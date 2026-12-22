/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef DT_H
#define DT_H
#include <stdint.h>

/*
 * A device tree being edited. The first failure is kept in err and turns every
 * later helper into a no-op, so a backend can call them without checking each.
 * Every helper prints one line per decision.
 */
struct dt {
	void *fdt;
	const char *running;    /* directory of the running tree, for dt_running() */
	int edits;              /* properties changed */
	int notes;              /* values worth a look */
	int failed;
	char err[200];
};

/* Opens a tree in a buffer of bufsize bytes; it must carry the compatible. */
int dt_open(struct dt *x, void *fdt, int bufsize, const char *compat,
	    const char *running);
/* Packs the tree. After a failure the buffer must be discarded. */
int dt_close(struct dt *x);

void dt_fail(struct dt *x, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void dt_note(struct dt *x, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

/* Offset of a node; a missing one is a failure. */
int dt_node(struct dt *x, const char *path);
int dt_has_node(struct dt *x, const char *path);
/* Follows a single phandle property. */
int dt_by_phandle(struct dt *x, const char *path, const char *prop);
/* Reads up to max cells; returns the count, or 0 when missing or malformed. */
int dt_cells(struct dt *x, int node, const char *prop, uint32_t *v, int max);

void dt_set(struct dt *x, const char *path, const char *prop,
	    const void *val, int len, const char *shown);
void dt_set_str(struct dt *x, const char *path, const char *prop, const char *s);
void dt_set_u32(struct dt *x, const char *path, const char *prop, uint32_t v);
void dt_del(struct dt *x, const char *path, const char *prop);

/*
 * Reads a property of the running device tree, up to max bytes. Returns its
 * length, or 0 when it is missing or longer.
 */
int dt_running(struct dt *x, const char *path, const char *prop, void *val, int max);
#endif
