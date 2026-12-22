// SPDX-License-Identifier: GPL-2.0-only
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libfdt.h>
#include "dt.h"
#include "fileio.h"

void dt_fail(struct dt *x, const char *fmt, ...)
{
	va_list ap;

	if (x->failed)
		return;
	x->failed = 1;
	va_start(ap, fmt);
	vsnprintf(x->err, sizeof(x->err), fmt, ap);
	va_end(ap);
}

void dt_note(struct dt *x, const char *fmt, ...)
{
	va_list ap;

	x->notes++;
	printf("note: ");
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	putchar('\n');
}

int dt_open(struct dt *x, void *fdt, int bufsize, const char *compat,
	    const char *running)
{
	int rc;

	memset(x, 0, sizeof(*x));
	x->fdt = fdt;
	x->running = running;
	rc = fdt_check_header(fdt);
	if (!rc)
		rc = fdt_open_into(fdt, fdt, bufsize);
	if (rc)
		dt_fail(x, "not a usable device tree: %s", fdt_strerror(rc));
	else if (fdt_node_check_compatible(fdt, 0, compat))
		dt_fail(x, "device tree is not compatible with %s", compat);
	return x->failed ? -1 : 0;
}

int dt_close(struct dt *x)
{
	int rc;

	if (!x->failed) {
		rc = fdt_pack(x->fdt);
		if (rc)
			dt_fail(x, "cannot pack the device tree: %s", fdt_strerror(rc));
	}
	return x->failed ? -1 : 0;
}

int dt_node(struct dt *x, const char *path)
{
	int o;

	if (x->failed)
		return -1;
	o = fdt_path_offset(x->fdt, path);
	if (o < 0)
		dt_fail(x, "device tree has no usable node %s: %s", path, fdt_strerror(o));
	return o;
}

int dt_has_node(struct dt *x, const char *path)
{
	return fdt_path_offset(x->fdt, path) >= 0;
}

int dt_by_phandle(struct dt *x, const char *path, const char *prop)
{
	int o = dt_node(x, path);
	uint32_t ph;

	if (o < 0)
		return -1;
	if (dt_cells(x, o, prop, &ph, 1) != 1 ||
	    (o = fdt_node_offset_by_phandle(x->fdt, ph)) < 0) {
		dt_fail(x, "%s has no usable %s", path, prop);
		return -1;
	}
	return o;
}

int dt_cells(struct dt *x, int node, const char *prop, uint32_t *v, int max)
{
	int len, i;
	const fdt32_t *p = fdt_getprop(x->fdt, node, prop, &len);

	if (!p || len <= 0 || len % 4 || len / 4 > max)
		return 0;
	for (i = 0; i < len / 4; i++)
		v[i] = fdt32_ld(p + i);
	return len / 4;
}

/*
 * Unchanged properties are not written: a second run over an edited tree then
 * leaves the blob byte for byte the same.
 */
void dt_set(struct dt *x, const char *path, const char *prop,
	    const void *val, int len, const char *shown)
{
	int o = dt_node(x, path), old, rc;
	const void *p;

	if (o < 0)
		return;
	p = fdt_getprop(x->fdt, o, prop, &old);
	if (p && old == len && (!len || !memcmp(p, val, (size_t)len))) {
		printf("keep  %s %s = %s\n", path, prop, shown);
		return;
	}
	rc = fdt_setprop(x->fdt, o, prop, val, len);
	if (rc) {
		dt_fail(x, "cannot set %s %s: %s", path, prop, fdt_strerror(rc));
		return;
	}
	x->edits++;
	printf("edit  %s %s = %s\n", path, prop, shown);
}

void dt_set_str(struct dt *x, const char *path, const char *prop, const char *s)
{
	dt_set(x, path, prop, s, (int)strlen(s) + 1, s);
}

void dt_set_u32(struct dt *x, const char *path, const char *prop, uint32_t v)
{
	fdt32_t be = cpu_to_fdt32(v);
	char shown[16];

	snprintf(shown, sizeof(shown), "%u", v);
	dt_set(x, path, prop, &be, sizeof(be), shown);
}

void dt_del(struct dt *x, const char *path, const char *prop)
{
	int o = dt_node(x, path), rc;

	if (o < 0)
		return;
	if (!fdt_getprop(x->fdt, o, prop, NULL)) {
		printf("keep  %s %s absent\n", path, prop);
		return;
	}
	rc = fdt_delprop(x->fdt, o, prop);
	if (rc) {
		dt_fail(x, "cannot delete %s %s: %s", path, prop, fdt_strerror(rc));
		return;
	}
	x->edits++;
	printf("edit  %s %s deleted\n", path, prop);
}

int dt_running(struct dt *x, const char *path, const char *prop, void *val, int max)
{
	char file[4096];
	size_t len;
	char *d;
	int n = snprintf(file, sizeof(file), "%s%s/%s", x->running, path, prop);

	if (n < 0 || (size_t)n >= sizeof(file))
		return 0;
	d = slurp(file, 0, (size_t)max + 1, &len);
	if (!d)
		return 0;
	if (len > (size_t)max)
		len = 0;
	memcpy(val, d, len);
	free(d);
	return (int)len;
}
