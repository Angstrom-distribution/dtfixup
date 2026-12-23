// SPDX-License-Identifier: GPL-2.0-only
#include <dirent.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <libfdt.h>
#include "harness.h"

#define MAXP 4096
#define MAXDTB 8

int checks, failures;
const char *cur = "", *cfg_fixture, *common_args = "";
char tmp[256], src[300], boot[300], out[65536];
unsigned char base[DTBMAX], got[DTBMAX];
static char bin[2048], dt[300];
static const char *dtb_arg[MAXDTB];
static int ndtb;

static const char *file_of(int n)
{
	const char *s = strrchr(dtb_arg[n], '/');

	return s ? s + 1 : dtb_arg[n];
}

const char *base_dtb(int n)
{
	return dtb_arg[n];
}

void harness_init(int argc, char **argv)
{
	int i;

	if (argc < 4 || argc - 3 > MAXDTB)
		exit(99);
	snprintf(bin, sizeof(bin), "%s", argv[1]);
	cfg_fixture = argv[2];
	/* custom targets are passed relative to the build directory */
	ndtb = argc - 3;
	for (i = 0; i < ndtb; i++)
		dtb_arg[i] = argv[3 + i];
	snprintf(tmp, sizeof(tmp), "dtfixup-test-XXXXXX");
	if (!mkdtemp(tmp))
		exit(99);
	snprintf(src, sizeof(src), "%s/src", tmp);
	snprintf(boot, sizeof(boot), "%s/boot", tmp);
	snprintf(dt, sizeof(dt), "%s/dt", tmp);
	sh("mkdir '%s'", dt);
}

int harness_finish(const char *name)
{
	sh("rm -rf '%s'", tmp);
	printf("%s: %d checks, %d failures\n", name, checks, failures);
	return failures ? 1 : 0;
}

void sh(const char *fmt, ...)
{
	char c[8192];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(c, sizeof(c), fmt, ap);
	va_end(ap);
	if (system(c)) {
		fprintf(stderr, "setup failed: %s\n", c);
		exit(99);
	}
}

void store(const char *path, const void *d, size_t n)
{
	FILE *f = fopen(path, "wb");

	if (!f || fwrite(d, 1, n, f) != n || fclose(f)) {
		perror(path);
		exit(99);
	}
}

size_t load(const char *path, unsigned char *b, size_t max)
{
	FILE *f = fopen(path, "rb");
	size_t n;

	if (!f) {
		perror(path);
		exit(99);
	}
	n = fread(b, 1, max, f);
	fclose(f);
	return n;
}

void setup(const char *what, const unsigned char *block, size_t len)
{
	char p[400];
	int i;

	cur = what;
	sh("rm -rf '%s' '%s' && mkdir '%s' '%s'", src, boot, src, boot);
	for (i = 0; i < ndtb; i++)
		sh("cp '%s' '%s/%s'", dtb_arg[i], src, file_of(i));
	sh("cp '%s' '%s/boot.cfg'", cfg_fixture, boot);
	snprintf(p, sizeof(p), "%s/hw", tmp);
	store(p, block, len);
}

void running_compatible(const char *compat)
{
	char p[400];

	snprintf(p, sizeof(p), "%s/compatible", dt);
	store(p, compat, strlen(compat) + 1);
}

static int capture(const char *c);

int run_as_is(const char *args)
{
	char c[8192];

	snprintf(c, sizeof(c), "'%s' --mtd '%s/hw' --boot-dir '%s' --dtb-dir '%s' "
		 "--dt-dir '%s' %s %s 2>&1", bin, tmp, boot, src, dt, common_args, args);
	return capture(c);
}

static int capture(const char *c)
{
	size_t n;
	FILE *p = popen(c, "r");
	int st;

	if (!p)
		exit(99);
	n = fread(out, 1, 65535, p);
	out[n] = '\0';
	st = pclose(p);
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

int run_output(const char *args)
{
	char c[8192];

	snprintf(c, sizeof(c), "'%s' --mtd '%s/hw' --dt-dir '%s' %s %s 2>&1",
		 bin, tmp, dt, common_args, args);
	return capture(c);
}

int run(const char *args)
{
	char c[4096];

	if (!strstr(args, "--apply") || strstr(args, "--label"))
		return run_as_is(args);
	snprintf(c, sizeof(c), "%s --label 'Linux SD'", args);
	return run_as_is(c);
}

int sentinel(const char *want)
{
	char *s = strstr(out, "DTFIXUP: "), *nl;

	if (!s || strncmp(s + 9, want, strlen(want)) || strstr(s + 1, "DTFIXUP: "))
		return 0;
	nl = strchr(s, '\n');
	return nl && !nl[1] && (s == out || s[-1] == '\n');
}

int entries(void)
{
	DIR *d = opendir(boot);
	struct dirent *e;
	int n = 0;

	while (d && (e = readdir(d)))
		n += e->d_name[0] != '.';
	if (d)
		closedir(d);
	return n;
}

void expect_refused(const char *args)
{
	TCHECK(run(args) == 1);
	TCHECK(sentinel("FAILURE "));
	TCHECK(entries() == 1);
	sh("cmp '%s/boot.cfg' '%s'", boot, cfg_fixture);
}

struct prop { char *key; const void *val; int len; };

static int cmp_prop(const void *a, const void *b)
{
	return strcmp(((const struct prop *)a)->key, ((const struct prop *)b)->key);
}

/* One record per node and per property, sorted by "path:name". */
static int flatten(const void *fdt, struct prop *p)
{
	int o, po, n = 0, len;
	char path[512];

	for (o = 0; o >= 0; o = fdt_next_node(fdt, o, NULL)) {
		if (fdt_get_path(fdt, o, path, sizeof(path)))
			exit(99);
		if (n + 1 >= MAXP)
			exit(99);
		p[n].key = malloc(strlen(path) + 2);
		sprintf(p[n].key, "%s:", path);
		p[n].val = "";
		p[n++].len = 0;
		fdt_for_each_property_offset(po, fdt, o) {
			const char *name;
			const void *v = fdt_getprop_by_offset(fdt, po, &name, &len);

			if (n >= MAXP)
				exit(99);
			p[n].key = malloc(strlen(path) + strlen(name) + 2);
			sprintf(p[n].key, "%s:%s", path, name);
			p[n].val = v;
			p[n++].len = len;
		}
	}
	qsort(p, (size_t)n, sizeof(*p), cmp_prop);
	return n;
}

struct want { const char *key; const void *val; int len; };  /* len -1: deleted */
static struct want w[64];
static int nw;
static unsigned char pool[4096];
static size_t npool;

void want_reset(void)
{
	nw = 0;
	npool = 0;
}

void want_bytes(const char *key, const void *v, int len)
{
	w[nw].key = key;
	w[nw].val = pool + npool;
	w[nw++].len = len;
	if (len > 0) {
		memcpy(pool + npool, v, (size_t)len);
		npool += (size_t)len;
	}
}

void want_str(const char *key, const char *s) { want_bytes(key, s, (int)strlen(s) + 1); }

void want_u32(const char *key, uint32_t v)
{
	fdt32_t be = cpu_to_fdt32(v);

	want_bytes(key, &be, 4);
}

static int same(const struct prop *a, const void *v, int len)
{
	return a->len == len && (!len || !memcmp(a->val, v, (size_t)len));
}

void read_got(int n)
{
	char p[400];

	snprintf(p, sizeof(p), "%s/dtfixup/%s", boot, file_of(n));
	memset(got, 0, DTBMAX);
	if (access(p, R_OK))
		return;
	load(p, got, DTBMAX);
	snprintf(p, sizeof(p), "%s/%s", src, file_of(n));
	load(p, base, DTBMAX);
}

void compare(int n)
{
	static struct prop a[MAXP], b[MAXP];
	int na, nb, i = 0, j = 0, k, seen = 0;

	read_got(n);
	TCHECK(!fdt_check_header(got));
	if (fdt_check_header(got))
		return;
	na = flatten(base, a);
	nb = flatten(got, b);
	for (k = 0; k < nw; k++) {
		int found = 0;

		for (j = 0; j < nb; j++)
			if (!strcmp(b[j].key, w[k].key)) {
				found = 1;
				if (w[k].len >= 0 && !same(&b[j], w[k].val, w[k].len)) {
					failures++;
					fprintf(stderr, "[%s] wrong value: %s\n", cur, w[k].key);
				}
			}
		checks++;
		if (found != (w[k].len >= 0)) {
			failures++;
			fprintf(stderr, "[%s] presence wrong: %s\n", cur, w[k].key);
		}
	}
	for (i = j = 0; i < na || j < nb; ) {
		int c = i == na ? 1 : j == nb ? -1 : strcmp(a[i].key, b[j].key);
		const char *key = c <= 0 ? a[i].key : b[j].key;

		if (c || !same(&a[i], b[j].val, b[j].len)) {
			for (k = 0; k < nw && strcmp(w[k].key, key); k++)
				;
			seen++;
			if (k == nw) {
				failures++;
				fprintf(stderr, "[%s] unexpected change: %s\n", cur, key);
			}
		}
		i += c <= 0;
		j += c >= 0;
	}
	checks++;
	if (!nw || !seen) {
		failures++;
		fprintf(stderr, "[%s] comparison saw no change\n", cur);
	}
	for (i = 0; i < na; i++) free(a[i].key);
	for (j = 0; j < nb; j++) free(b[j].key);
}

void patch_src(int n, const char *path, const char *prop, const void *v, int len)
{
	static unsigned char d[DTBMAX];
	char p[400];
	int o, r;

	snprintf(p, sizeof(p), "%s/%s", src, file_of(n));
	load(p, d, sizeof(d));
	r = fdt_open_into(d, d, sizeof(d));
	o = fdt_path_offset(d, path);
	if (o < 0) {
		char parent[200];
		const char *slash = strrchr(path, '/');

		snprintf(parent, sizeof(parent), "%.*s",
			 slash == path ? 1 : (int)(slash - path), path);
		o = fdt_add_subnode(d, fdt_path_offset(d, parent), slash + 1);
	}
	if (r || o < 0 || (len < 0 ? fdt_delprop(d, o, prop) : fdt_setprop(d, o, prop, v, len)))
		exit(99);
	fdt_pack(d);
	store(p, d, fdt_totalsize(d));
}
