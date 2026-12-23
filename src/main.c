// SPDX-License-Identifier: GPL-2.0-only
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <libfdt.h>
#include "backend.h"
#include "bootcfg.h"
#include "dt.h"
#include "fileio.h"

/* Room for the properties the edits add. */
#define DTB_SLACK 4096
#define MAX_BACKEND_OPTS 16
/* Below the boot directory: the result never replaces the DTB it is made from. */
#define OUT_DIR "dtfixup"
/* The tree this kernel was started with: the input when --output has no --dtb. */
#define RUNNING_FDT "/sys/firmware/fdt"

struct opts {
	const char *backend, *mtd, *boot_dir, *dtb_dir, *dt_dir, *label;
	const char *dtb, *output;
	uint64_t offset;
	int apply;
	struct { const char *name, *value; } extra[MAX_BACKEND_OPTS];
	int nextra;
};

static int fail(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static int fail(const char *fmt, ...)
{
	va_list ap;

	printf("DTFIXUP: FAILURE ");
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
	return 1;
}

static void usage(void)
{
	const struct backend_option *bo;
	size_t i;

	puts("usage: dtfixup [--apply] [--label LABEL] [options]\n"
	     "       dtfixup --output FILE [--dtb FILE] [options]\n"
	     "Reads the block that describes this unit from flash, installs the matching DTB\n"
	     "in the boot directory with the block's values edited in, and points boot.cfg at\n"
	     "it. Dry run unless --apply.\n\n"
	     "  --apply           write the files\n"
	     "  --output FILE     only write the edited DTB to FILE; no boot.cfg\n"
	     "  --dtb FILE        input for --output; default " RUNNING_FDT "\n"
	     "  --label LABEL     change this boot.cfg entry; default: add a fitted copy\n"
	     "                    of the entry that boots by default\n"
	     "  --backend NAME    board family; default: from the running device tree\n"
	     "  --mtd FILE        block to read; default: the backend's MTD partition\n"
	     "  --offset BYTES    where the block starts in the --mtd file; default 0\n"
	     "  --boot-dir DIR    boot directory with boot.cfg; the DTB goes in its\n"
	     "                    dtfixup directory; default /boot\n"
	     "  --dtb-dir DIR     unmodified DTBs, only read; default /boot\n"
	     "  --dt-dir DIR      running device tree; default /proc/device-tree\n"
	     "  --version, --help");
	for (i = 0; backends[i]; i++) {
		printf("\nbackend %s\n", backends[i]->name);
		for (bo = backends[i]->options; bo && bo->name; bo++)
			printf("  %s%s%s  %s\n", bo->name, bo->value ? " " : "",
			       bo->value ? bo->value : "", bo->help);
	}
}

static const struct backend_option *find_option(const struct backend *be, const char *name)
{
	const struct backend_option *bo;

	for (bo = be->options; bo && bo->name; bo++)
		if (!strcmp(bo->name, name))
			return bo;
	return NULL;
}

static int parse_offset(const char *s, uint64_t *v)
{
	/* Not base 0, which takes a leading zero for octal. */
	int base = !strncmp(s, "0x", 2) || !strncmp(s, "0X", 2) ? 16 : 10;
	char *end;
	unsigned long long n;

	/* klibc takes a bare "0x" for zero. */
	if (base == 16 && !isxdigit((unsigned char)s[2]))
		return -1;
	errno = 0;
	n = strtoull(s, &end, base);
	if (errno || end == s || *end || *s == '-' || n > INT64_MAX)
		return -1;
	*v = n;
	return 0;
}

/* Returns 0, or -1 after a message. Backend options are only collected here. */
static int parse_args(int argc, char **argv, struct opts *o)
{
	const struct backend_option *bo;
	int i;
	size_t b;

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];
		const char *v = i + 1 < argc ? argv[i + 1] : NULL;

		if (!strcmp(a, "--apply")) {
			o->apply = 1;
			continue;
		}
		if (v && !strcmp(a, "--mtd")) o->mtd = v;
		else if (v && !strcmp(a, "--backend")) o->backend = v;
		else if (v && !strcmp(a, "--boot-dir")) o->boot_dir = v;
		else if (v && !strcmp(a, "--dtb-dir")) o->dtb_dir = v;
		else if (v && !strcmp(a, "--dt-dir")) o->dt_dir = v;
		else if (v && !strcmp(a, "--label")) o->label = v;
		else if (v && !strcmp(a, "--dtb")) o->dtb = v;
		else if (v && !strcmp(a, "--output")) o->output = v;
		else if (v && !strcmp(a, "--offset") && !parse_offset(v, &o->offset)) ;
		else {
			for (b = 0, bo = NULL; backends[b] && !bo; b++)
				bo = find_option(backends[b], a);
			if (!bo || (bo->value && !v) || o->nextra == MAX_BACKEND_OPTS) {
				usage();
				fail("bad argument %s", a);
				return -1;
			}
			o->extra[o->nextra].name = a;
			o->extra[o->nextra++].value = bo->value ? v : NULL;
			i += bo->value != NULL;
			continue;
		}
		i++;
	}
	if (o->output && (o->apply || o->label || o->boot_dir || o->dtb_dir)) {
		fail("--output takes no --apply, --label, --boot-dir or --dtb-dir");
		return -1;
	}
	if (o->dtb && !o->output) {
		fail("--dtb needs --output");
		return -1;
	}
	if (o->offset && !o->mtd) {
		fail("--offset needs --mtd");
		return -1;
	}
	return 0;
}

static const struct backend *pick_backend(const struct opts *o)
{
	const struct backend *be = NULL, *found = NULL;
	char path[4096], *list = NULL;
	size_t len = 0;

	if (!path_join(path, sizeof(path), o->dt_dir, "compatible"))
		list = slurp(path, 0, 65536, &len);
	if (list)
		found = backend_by_compatible(list, len);
	if (o->backend) {
		be = backend_by_name(o->backend);
		if (!be)
			fail("no backend named %s", o->backend);
		else
			printf("backend: %s, forced%s\n", be->name,
			       found && found != be ? " against the running device tree" : "");
	} else if (found) {
		be = found;
		printf("backend: %s\n", be->name);
	} else if (!list) {
		fail("cannot read %s: %s; choose a board family with --backend",
		     path, strerror(errno));
	} else {
		fail("no backend for the running board %s", *list ? list : "(empty)");
	}
	free(list);
	return be;
}

/*
 * kexecboot mounts a partition, reads /boot/boot.cfg on it and takes the paths
 * inside from the root of that partition. Anywhere else the file is not read, or
 * the DTB path written into it is wrong.
 */
static const char *check_boot_dir(const char *dir, const char *cfgpath)
{
	char up[4096], *real = realpath(dir, NULL);
	const char *base, *err = NULL;
	struct stat d, u, f;

	if (!real)
		return strerror(errno);
	base = strrchr(real, '/');
	if (strcmp(base, "/boot"))
		err = "is not the /boot directory of a partition, kexecboot reads no other";
	else if (path_join(up, sizeof(up), real, "..") || stat(real, &d) || stat(up, &u))
		err = "cannot be examined";
	else if (d.st_dev != u.st_dev)
		err = "is a mount point; kexecboot reads boot/boot.cfg below it, "
		      "so --boot-dir has to name that boot directory";
	else if (!lstat(cfgpath, &f) && !S_ISREG(f.st_mode))
		err = "has a boot.cfg that is not a regular file";
	free(real);
	return err;
}

/* A boot directory without boot.cfg: kexecboot starts its zImage. */
static const char plain_cfg[] = "LABEL=Linux\nKERNEL=/boot/zImage\nPRIORITY=1\n";

static int same_file(const char *a, const char *b)
{
	struct stat x, y;

	return !stat(a, &x) && !stat(b, &y) && x.st_dev == y.st_dev &&
	       x.st_ino == y.st_ino;
}

/* The result must go to a real directory that is not the one it is made from. */
static const char *check_out_dir(const char *out, const char *dtb_dir)
{
	char *a, *b;
	const char *err = NULL;
	struct stat s;

	if (lstat(out, &s))
		return errno == ENOENT ? NULL : strerror(errno);
	if (!S_ISDIR(s.st_mode))
		return "is not a directory";
	a = realpath(out, NULL);
	b = realpath(dtb_dir, NULL);
	if (a && b && !strcmp(a, b))
		err = "is also --dtb-dir, which is only read";
	free(a);
	free(b);
	return err;
}

int main(int argc, char **argv)
{
	struct opts o = { .dt_dir = "/proc/device-tree" };
	const struct backend *be;
	struct unit u;
	struct block blk = { 0 };
	struct dt x;
	struct bootcfg_stats st;
	const char *err;
	void *state = NULL;
	char *model, *dtb = NULL, *old = NULL, *cfg = NULL, *ncfg = NULL, *grown;
	char src[4096], dst[4096], cfgpath[4096], path[4096], dtbval[512];
	char outdir[4096];
	size_t mlen, slen = 0, olen = 0, clen = 0, nlen = 0;
	int i, n, need_dtb, need_cfg, notes, new_cfg = 0, rc = 1;

	if (argc == 2 && !strcmp(argv[1], "--help")) {
		usage();
		return 0;
	}
	if (argc == 2 && !strcmp(argv[1], "--version")) {
		puts("dtfixup " DTFIXUP_VERSION);
		return 0;
	}
	if (parse_args(argc, argv, &o))
		return 1;
	if (!o.boot_dir)
		o.boot_dir = "/boot";
	if (!o.dtb_dir)
		o.dtb_dir = "/boot";
	be = pick_backend(&o);
	if (!be)
		return 1;
	state = calloc(1, be->state_size);
	if (!state)
		return fail("out of memory");
	for (i = 0; i < o.nextra; i++) {
		if (!find_option(be, o.extra[i].name)) {
			rc = fail("backend %s has no option %s", be->name, o.extra[i].name);
			goto out;
		}
		if (be->set_option(state, o.extra[i].name, o.extra[i].value)) {
			usage();
			rc = fail("bad argument %s", o.extra[i].name);
			goto out;
		}
	}

	if (block_load(be, state, o.mtd, o.offset, "/proc/mtd", "/dev", &u, &blk)) {
		rc = fail("%s", blk.err);
		goto out;
	}
	printf("block: %s\n", blk.where);
	notes = be->print(be, state, blk.data, blk.len);

	model = path_join(path, sizeof(path), o.dt_dir, "model") ? NULL :
		slurp(path, 0, 256, &mlen);
	if (model) {
		printf("running device tree: %s\n", model);
		free(model);
	}

	if (o.output) {
		n = snprintf(src, sizeof(src), "%s", o.dtb ? o.dtb : RUNNING_FDT);
		if (n < 0 || (size_t)n >= sizeof(src)) {
			rc = fail("path too long");
			goto out;
		}
		if (same_file(src, o.output)) {
			rc = fail("%s is also the input, which is only read", o.output);
			goto out;
		}
	} else {
		if (path_join(src, sizeof(src), o.dtb_dir, u.dtb) ||
		    path_join(outdir, sizeof(outdir), o.boot_dir, OUT_DIR) ||
		    path_join(dst, sizeof(dst), outdir, u.dtb) ||
		    path_join(cfgpath, sizeof(cfgpath), o.boot_dir, "boot.cfg")) {
			rc = fail("path too long");
			goto out;
		}
		err = check_boot_dir(o.boot_dir, cfgpath);
		if (err) {
			rc = fail("%s: %s", o.boot_dir, err);
			goto out;
		}
		err = check_out_dir(outdir, o.dtb_dir);
		if (err) {
			rc = fail("%s: %s", outdir, err);
			goto out;
		}
		snprintf(dtbval, sizeof(dtbval), "/boot/" OUT_DIR "/%s", u.dtb);
		/* Images that pick a DTB at boot name them by compatible. */
		if (access(src, F_OK) && errno == ENOENT) {
			n = snprintf(path, sizeof(path), "%s/dtb/%s.dtb", o.dtb_dir,
				     u.dtb_compat);
			if (n > 0 && (size_t)n < sizeof(src) && !access(path, F_OK))
				memcpy(src, path, (size_t)n + 1);
		}
	}

	dtb = slurp(src, 0, 0, &slen);
	if (!dtb) {
		rc = fail("cannot read DTB %s: %s", src, strerror(errno));
		goto out;
	}
	if (slen < sizeof(struct fdt_header) || slen > 1 << 20 ||
	    fdt_check_header(dtb) || fdt_totalsize(dtb) > slen) {
		rc = fail("%s is not a complete DTB", src);
		goto out;
	}
	grown = realloc(dtb, slen + DTB_SLACK);
	if (!grown) {
		rc = fail("out of memory");
		goto out;
	}
	dtb = grown;
	printf("base device tree: %s\n", src);
	if (!dt_open(&x, dtb, (int)(slen + DTB_SLACK), u.dtb_compat, o.dt_dir))
		be->edit(be, state, &x);
	if (dt_close(&x)) {
		rc = fail("%s", x.err);
		goto out;
	}
	notes += x.notes;
	slen = fdt_totalsize(dtb);

	if (o.output) {
		if (write_atomic(o.output, dtb, slen)) {
			rc = fail("writing %s failed", o.output);
			goto out;
		}
		printf("write %s, %d properties differ from the input\n", o.output, x.edits);
		printf("DTFIXUP: OK backend=%s variant=%s dtb=%s mode=output dtb_changed=%d cfg_stanzas_changed=0 notes=%d\n",
		       be->name, u.variant, u.dtb, x.edits > 0, notes);
		rc = 0;
		goto out;
	}

	old = slurp(dst, 0, 0, &olen);
	if (!old && errno != ENOENT) {
		rc = fail("cannot read %s: %s", dst, strerror(errno));
		goto out;
	}
	need_dtb = !old || olen != slen || memcmp(old, dtb, slen);

	cfg = slurp(cfgpath, 0, 0, &clen);
	if (!cfg) {
		int err_no = errno;

		if (err_no != ENOENT || o.label ||
		    path_join(path, sizeof(path), o.boot_dir, "zImage") ||
		    access(path, F_OK)) {
			rc = fail("cannot read %s: %s", cfgpath, strerror(err_no));
			goto out;
		}
		cfg = strdup(plain_cfg);
		if (!cfg) {
			rc = fail("out of memory");
			goto out;
		}
		clen = strlen(cfg);
		new_cfg = 1;
	}
	if (o.label ? bootcfg_set_dtb(cfg, clen, o.label, dtbval, &ncfg, &nlen, &st)
		    : bootcfg_add_fitted(cfg, clen, dtbval, &ncfg, &nlen, &st)) {
		rc = fail("cannot edit boot.cfg in memory");
		goto out;
	}
	if (st.selected == st.no_kernel && o.label) {
		rc = fail("no selected boot.cfg stanza has a KERNEL (%d stanzas)", st.stanzas);
		goto out;
	}
	if (!st.selected) {
		rc = fail("no boot.cfg stanza has a KERNEL (%d stanzas)", st.stanzas);
		goto out;
	}
	need_cfg = st.changed > 0;

	printf("%s %s, %d properties differ from the base\n",
	       !need_dtb ? "unchanged" : o.apply ? "write" : "would write", dst, x.edits);
	if (o.label)
		printf("%s %s: DTB=%s in %d stanzas, %d of %d skipped without a KERNEL\n",
		       !need_cfg ? "unchanged" : o.apply ? "write" : "would write",
		       cfgpath, dtbval, st.changed, st.no_kernel, st.selected);
	else
		printf("%s %s: %d fitted stanzas added with DTB=%s\n",
		       !need_cfg ? "unchanged" : o.apply ? "write" : "would write",
		       cfgpath, st.changed, dtbval);

	if (o.apply) {
		if (need_dtb && mkdir(outdir, 0755) && errno != EEXIST) {
			rc = fail("cannot make %s: %s", outdir, strerror(errno));
			goto out;
		}
		if (need_dtb && old && backup_file(dst, old, olen)) {
			rc = fail("backup of %s failed: %s", dst, strerror(errno));
			goto out;
		}
		if (need_dtb && write_atomic(dst, dtb, slen)) {
			rc = fail("writing %s failed", dst);
			goto out;
		}
		if (need_cfg && !new_cfg && backup_file(cfgpath, cfg, clen)) {
			rc = fail("backup of %s failed: %s", cfgpath, strerror(errno));
			goto out;
		}
		if (need_cfg && write_atomic(cfgpath, ncfg, nlen)) {
			rc = fail("writing %s failed", cfgpath);
			goto out;
		}
	}
	printf("DTFIXUP: OK backend=%s variant=%s dtb=%s mode=%s dtb_changed=%d cfg_stanzas_changed=%d notes=%d\n",
	       be->name, u.variant, u.dtb, o.apply ? "apply" : "dry-run", need_dtb, st.changed, notes);
	rc = 0;
out:
	free(state); free(blk.data); free(dtb); free(old); free(cfg); free(ncfg);
	return rc;
}
