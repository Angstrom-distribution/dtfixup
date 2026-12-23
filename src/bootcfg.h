/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef BOOTCFG_H
#define BOOTCFG_H
#include <stddef.h>

struct bootcfg_stats {
	int stanzas;            /* LABEL stanzas seen */
	int selected;           /* stanzas matching the label filter */
	int changed;            /* stanzas whose DTB line was set, inserted or deduplicated */
	int no_kernel;          /* selected stanzas skipped for lack of KERNEL */
};

/*
 * Set DTB=<dtb> in every selected stanza that has a KERNEL line, reading the
 * file as kexecboot does. A NULL only_label selects all stanzas. *out is
 * malloc'd and NUL-terminated. Returns 0 on success, -1 when out of memory or
 * when dtb does not fit in a kexecboot line.
 */
int bootcfg_set_dtb(const char *in, size_t len, const char *only_label,
		    const char *dtb, char **out, size_t *outlen,
		    struct bootcfg_stats *st);

/*
 * Keep the entry kexecboot starts by default (the highest PRIORITY with a
 * KERNEL, the first of equals) and append a copy of it that loads dtb and
 * sorts above it. *out is unchanged from the input when the default already
 * loads dtb or its copy exists. st->selected is 0 when no entry has a KERNEL.
 * Returns as bootcfg_set_dtb.
 */
int bootcfg_add_fitted(const char *in, size_t len, const char *dtb,
		       char **out, size_t *outlen, struct bootcfg_stats *st);
#endif
