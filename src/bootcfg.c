// SPDX-License-Identifier: GPL-2.0-only
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bootcfg.h"

/* kexecboot reads lines into a buffer of this size and splits longer ones. */
#define KEXECBOOT_LINE 256

struct line { const char *p; size_t len; };   /* len includes the newline */

static size_t content_len(const struct line *l)
{
	size_t n = l->len;

	while (n && (l->p[n - 1] == '\n' || l->p[n - 1] == '\r'))
		n--;
	return n;
}

static int blank(char c)
{
	return c == ' ' || (c >= '\t' && c <= '\r');
}

/*
 * Matches a line the way kexecboot reads it: white space around the key and the
 * value is dropped, the key's case is ignored, and a key without a value has no
 * effect. Any looser or stricter match edits a stanza kexecboot does not see.
 */
static int value_of(const struct line *l, const char *key, const char **v, size_t *vlen)
{
	const char *p = l->p, *end = p + l->len, *eq, *kend;

	while (p < end && blank(*p))
		p++;
	eq = memchr(p, '=', (size_t)(end - p));
	if (!eq)
		return 0;
	for (kend = eq; kend > p && blank(kend[-1]); kend--)
		;
	if ((size_t)(kend - p) != strlen(key) || strncasecmp(p, key, strlen(key)))
		return 0;
	for (p = eq + 1; p < end && blank(*p); p++)
		;
	while (end > p && blank(end[-1]))
		end--;
	*v = p;
	*vlen = (size_t)(end - p);
	return end > p;
}

static int has_key(const struct line *l, const char *key)
{
	const char *v;
	size_t n;

	return value_of(l, key, &v, &n);
}

static int value_is(const struct line *l, const char *key, const char *want)
{
	const char *v;
	size_t n;

	return value_of(l, key, &v, &n) && n == strlen(want) && !memcmp(v, want, n);
}

struct buf { char *d; size_t n, cap; };

static int put(struct buf *b, const char *s, size_t n)
{
	if (b->n + n + 1 > b->cap) {
		size_t c = b->cap ? b->cap : 256;
		char *d;

		while (c < b->n + n + 1)
			c *= 2;
		d = realloc(b->d, c);
		if (!d)
			return -1;
		b->d = d;
		b->cap = c;
	}
	memcpy(b->d + b->n, s, n);
	b->n += n;
	b->d[b->n] = '\0';
	return 0;
}

int bootcfg_set_dtb(const char *in, size_t len, const char *only_label,
		    const char *dtb, char **out, size_t *outlen,
		    struct bootcfg_stats *st)
{
	struct line *ls = NULL;
	size_t nl = 0, i, s, e, p;
	struct buf b = { 0 };
	char new_line[KEXECBOOT_LINE];
	size_t new_len;
	int rc = -1;

	memset(st, 0, sizeof(*st));
	new_len = (size_t)snprintf(new_line, sizeof(new_line), "DTB=%s", dtb);
	if (new_len + 3 > sizeof(new_line))
		return -1;

	ls = calloc(len + 2, sizeof(*ls));
	if (!ls)
		return -1;
	for (p = 0; p < len; ) {
		const char *nlp = memchr(in + p, '\n', len - p);
		size_t l = nlp ? (size_t)(nlp - (in + p)) + 1 : len - p;

		ls[nl].p = in + p;
		ls[nl].len = l;
		nl++;
		p += l;
	}

	/* kexecboot ignores everything before the first LABEL. */
	for (i = 0; i < nl && !has_key(&ls[i], "LABEL"); i++)
		if (put(&b, ls[i].p, ls[i].len))
			goto out;

	for (s = i; s < nl; s = e) {
		size_t k, kernel = nl, first_dtb = nl;
		int edit, changed = 0;

		for (e = s + 1; e < nl && !has_key(&ls[e], "LABEL"); e++)
			;
		st->stanzas++;
		edit = !only_label || value_is(&ls[s], "LABEL", only_label);
		if (edit) {
			st->selected++;
			for (k = s; k < e; k++) {
				if (kernel == nl && has_key(&ls[k], "KERNEL"))
					kernel = k;
				if (first_dtb == nl && has_key(&ls[k], "DTB"))
					first_dtb = k;
			}
			if (kernel == nl) {
				st->no_kernel++;
				edit = 0;
			}
		}
		for (k = s; k < e; k++) {
			size_t cl = content_len(&ls[k]);
			int crlf = cl + 2 <= ls[k].len && ls[k].p[cl] == '\r';
			const char *eol = crlf ? "\r\n" : "\n";

			if (edit && has_key(&ls[k], "DTB")) {
				/* The last DTB wins in kexecboot, so only one may stay. */
				if (k != first_dtb) {
					changed = 1;
					continue;
				}
				if (!value_is(&ls[k], "DTB", dtb)) {
					changed = 1;
					if (put(&b, new_line, new_len) ||
					    put(&b, ls[k].p + cl, ls[k].len - cl))
						goto out;
					continue;
				}
			}
			if (put(&b, ls[k].p, ls[k].len))
				goto out;
			if (edit && k == kernel && first_dtb == nl) {
				/* Kernel line may lack a trailing newline at EOF. */
				if (ls[k].len == cl && put(&b, eol, strlen(eol)))
					goto out;
				if (put(&b, new_line, new_len))
					goto out;
				if (ls[k].len != cl && put(&b, eol, strlen(eol)))
					goto out;
				changed = 1;
			}
		}
		st->changed += changed;
	}
	if (!b.d && put(&b, "", 0))
		goto out;
	*out = b.d;
	*outlen = b.n;
	b.d = NULL;
	rc = 0;
out:
	free(b.d);
	free(ls);
	return rc;
}

#define FITTED " (fitted)"

struct stanza {
	const char *label, *dtb;
	size_t label_len, dtb_len, start, end;
	int kernel, priority;
};

/* The last line of a key wins, as in kexecboot. */
static void read_stanza(const struct line *ls, struct stanza *t)
{
	const char *v;
	size_t k, n;

	for (k = t->start; k < t->end; k++) {
		if (value_of(&ls[k], "LABEL", &v, &n)) {
			t->label = v;
			t->label_len = n;
		}
		if (value_of(&ls[k], "DTB", &v, &n)) {
			t->dtb = v;
			t->dtb_len = n;
		}
		if (value_of(&ls[k], "PRIORITY", &v, &n))
			t->priority = (int)strtol(v, NULL, 10);
		if (has_key(&ls[k], "KERNEL"))
			t->kernel = 1;
	}
}

int bootcfg_add_fitted(const char *in, size_t len, const char *dtb,
		       char **out, size_t *outlen, struct bootcfg_stats *st)
{
	struct line *ls = NULL;
	size_t nl = 0, i, s, e, p, k;
	struct buf b = { 0 };
	struct stanza def = { 0 };
	char text[KEXECBOOT_LINE], label[KEXECBOOT_LINE];
	const char *eol = "\n";
	int n, found = 0, rc = -1;

	memset(st, 0, sizeof(*st));
	ls = calloc(len + 2, sizeof(*ls));
	if (!ls)
		return -1;
	for (p = 0; p < len; ) {
		const char *nlp = memchr(in + p, '\n', len - p);
		size_t l = nlp ? (size_t)(nlp - (in + p)) + 1 : len - p;

		ls[nl].p = in + p;
		ls[nl].len = l;
		nl++;
		p += l;
	}
	if (nl && ls[0].len >= 2 && ls[0].p[ls[0].len - 2] == '\r')
		eol = "\r\n";

	for (i = 0; i < nl && !has_key(&ls[i], "LABEL"); i++)
		;
	for (s = i; s < nl; s = e) {
		struct stanza t = { .start = s };

		for (e = s + 1; e < nl && !has_key(&ls[e], "LABEL"); e++)
			;
		t.end = e;
		read_stanza(ls, &t);
		st->stanzas++;
		if (!t.kernel) {
			st->no_kernel++;
		} else if (!found || t.priority > def.priority) {
			def = t;
			found = 1;
		}
	}
	if (put(&b, in, len))
		goto out;
	if (!found)
		goto done;
	st->selected = 1;
	if (def.dtb && def.dtb_len == strlen(dtb) && !memcmp(def.dtb, dtb, def.dtb_len))
		goto done;
	if (def.label_len >= strlen(FITTED) &&
	    !memcmp(def.label + def.label_len - strlen(FITTED), FITTED, strlen(FITTED)))
		goto done;
	n = snprintf(label, sizeof(label), "%.*s" FITTED, (int)def.label_len, def.label);
	if (n < 0 || n + (int)sizeof("LABEL=\r\n") > KEXECBOOT_LINE)
		goto out;
	for (k = i; k < nl; k++)
		if (value_is(&ls[k], "LABEL", label))
			goto done;

	if (len && in[len - 1] != '\n' && put(&b, eol, strlen(eol)))
		goto out;
	n = snprintf(text, sizeof(text), "LABEL=%s%s", label, eol);
	if (put(&b, text, (size_t)n))
		goto out;
	for (k = def.start; k < def.end; k++) {
		if (has_key(&ls[k], "LABEL") || has_key(&ls[k], "DTB") ||
		    has_key(&ls[k], "PRIORITY") || !content_len(&ls[k]))
			continue;
		if (put(&b, ls[k].p, content_len(&ls[k])) || put(&b, eol, strlen(eol)))
			goto out;
	}
	n = snprintf(text, sizeof(text), "DTB=%s%sPRIORITY=%d%s", dtb, eol,
		     def.priority + 1, eol);
	if (n < 0 || n >= (int)sizeof(text) || put(&b, text, (size_t)n))
		goto out;
	st->changed = 1;
done:
	if (!b.d && put(&b, "", 0))
		goto out;
	*out = b.d;
	*outlen = b.n;
	b.d = NULL;
	rc = 0;
out:
	free(b.d);
	free(ls);
	return rc;
}
