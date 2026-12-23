/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Runs the tool in a scratch directory and compares the whole installed tree
 * with its base: every wanted property must be there and nothing else may differ.
 */
#ifndef HARNESS_H
#define HARNESS_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DTBMAX 262144

extern int checks, failures;
extern const char *cur;                 /* name of the current case */
extern char tmp[], src[], boot[], out[];
extern unsigned char base[], got[];
extern const char *cfg_fixture;

#define TCHECK(c) do { checks++; if (!(c)) { failures++; \
	fprintf(stderr, "[%s] %s:%d: %s\n%s\n", cur, __FILE__, __LINE__, #c, out); } } while (0)

/* args: tool, boot.cfg fixture, base DTBs. Copies of the DTBs keep their names. */
void harness_init(int argc, char **argv);
int harness_finish(const char *name);
/* Path of the n-th base DTB. */
const char *base_dtb(int n);

void sh(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void store(const char *path, const void *d, size_t n);
size_t load(const char *path, unsigned char *b, size_t max);

/* A new boot directory, pristine base DTBs and the block to read. */
void setup(const char *what, const unsigned char *block, size_t len);
/* The running device tree the tool sees: root compatible, NUL-terminated. */
void running_compatible(const char *compat);
/* Edits one base DTB before the run; len -1 deletes the property. */
void patch_src(int n, const char *path, const char *prop, const void *v, int len);

/* Arguments added to every run(), such as a forced backend. */
extern const char *common_args;
int run_as_is(const char *args);
/* A run for --output, which takes neither --boot-dir nor --dtb-dir. */
int run_output(const char *args);
/* As run_as_is(), with a --label when --apply has none. */
int run(const char *args);
/* The result line must be the last line and the only one. */
int sentinel(const char *want);
int entries(void);
/* The run fails and leaves the boot directory alone. */
void expect_refused(const char *args);

void want_reset(void);
void want_bytes(const char *key, const void *v, int len);  /* len -1: deleted */
void want_str(const char *key, const char *s);
void want_u32(const char *key, uint32_t v);
void read_got(int n);
void compare(int n);
#endif
