// SPDX-License-Identifier: GPL-2.0-only
/* Backend selection and the search for the block, with two made-up sources. */
#include <sys/stat.h>
#include <unistd.h>
#include "check.h"
#include "backend.h"

static const char *decode(const struct backend *be, void *state,
			  const uint8_t *b, size_t len, struct unit *u)
{
	(void)be;
	if (len < 4)
		return "too short";
	if (memcmp(b, "GOOD", 4))
		return "not valid";
	*(int *)state = 1;
	u->dtb = "x.dtb";
	return NULL;
}

static const struct block_source sources[] = { { "bank two", 16 }, { "asset", 0 }, { NULL, 0 } };
static const struct backend fake = {
	.name = "fake", .sources = sources, .block_size = 4,
	.state_size = sizeof(int), .decode = decode,
};

static char proc[64], dir[] = "backend-test-XXXXXX";

static void put(const char *name, const char *text)
{
	char p[64];
	FILE *f;

	snprintf(p, sizeof(p), "%s/%s", dir, name);
	f = fopen(p, "w");
	if (!f || fputs(text, f) < 0 || fclose(f))
		exit(99);
}

int main(void)
{
	static const char two[] = "hp,ipaq-hx2755\0marvell,pxa270";
	static const char generic_first[] = "marvell,pxa270\0hp,ipaq-hx2790b";
	struct block blk;
	struct unit u;
	char path[64];
	size_t i, j;
	int state = 0;

	CHECK(backend_by_name("hx27xx") && !backend_by_name("hx27") && !backend_by_name(""));
	CHECK(backend_by_compatible(two, sizeof(two)) == backend_by_name("hx27xx"));
	CHECK(backend_by_compatible(generic_first, sizeof(generic_first)) ==
	      backend_by_name("hx27xx"));
	CHECK(!backend_by_compatible("hp,ipaq-hx27", 13));
	CHECK(!backend_by_compatible("", 0) && !backend_by_compatible("", 1));
	/* a list cut off before its last NUL */
	CHECK(!backend_by_compatible("hp,ipaq-hx2755", 14));
	/* every backend is complete, and no board belongs to two */
	for (i = 0; backends[i]; i++) {
		const struct backend *b = backends[i];

		CHECK(b->name && b->sources[0].mtd_name && b->block_size && b->state_size);
		CHECK(b->decode && b->print && b->edit && (!b->options || b->set_option));
		CHECK(backend_by_name(b->name) == b);
		for (j = 0; b->compatible[j]; j++)
			CHECK(backend_by_compatible(b->compatible[j],
						    strlen(b->compatible[j]) + 1) == b);
		CHECK(j > 0);
	}

	if (!mkdtemp(dir))
		return 99;
	snprintf(proc, sizeof(proc), "%s/proc-mtd", dir);
	CHECK(mtd_find(proc, "asset") == -1);
	CHECK(block_load(&fake, &state, NULL, 0, proc, dir, &u, &blk));
	CHECK(strstr(blk.err, "no MTD partition named bank two or asset") != NULL);

	put("proc-mtd", "dev:    size   erasesize  name\n"
	    "mtd0: 00030000 00010000 \"pre-boot\"\n"
	    "mtd3: 00050000 00010000 \"bank two\"\n"
	    "mtd12: 00050000 00010000 \"asset\"\n");
	CHECK(mtd_find(proc, "asset") == 12 && mtd_find(proc, "bank two") == 3);
	CHECK(mtd_find(proc, "asse") == -1 && mtd_find(proc, "dev") == -1);

	/* the first source wins when valid, at its offset */
	put("mtd3", "GOOD............GOOD");
	put("mtd12", "GOOD");
	CHECK(!block_load(&fake, &state, NULL, 0, proc, dir, &u, &blk));
	CHECK(state == 1 && strstr(blk.where, "/mtd3") && blk.len == 4);
	free(blk.data);
	/* else the next one */
	put("mtd3", "GOOD............BAD!");
	CHECK(!block_load(&fake, &state, NULL, 0, proc, dir, &u, &blk));
	CHECK(strstr(blk.where, "/mtd12") != NULL);
	free(blk.data);
	put("mtd3", "GOOD");
	CHECK(!block_load(&fake, &state, NULL, 0, proc, dir, &u, &blk));
	free(blk.data);
	/* none valid */
	put("mtd12", "NONE");
	CHECK(block_load(&fake, &state, NULL, 0, proc, dir, &u, &blk));
	CHECK(!blk.data && strstr(blk.err, "/mtd12: not valid"));
	/* a file named by the user is the only source */
	snprintf(path, sizeof(path), "%s/mtd12", dir);
	CHECK(block_load(&fake, &state, path, 0, proc, dir, &u, &blk) && !blk.data);
	snprintf(path, sizeof(path), "%s/absent", dir);
	CHECK(block_load(&fake, &state, path, 0, proc, dir, &u, &blk));
	CHECK(strstr(blk.err, "cannot read ") != NULL);

	unlink(proc);
	for (i = 3; i <= 12; i += 9) {
		snprintf(path, sizeof(path), "%s/mtd%zu", dir, i);
		unlink(path);
	}
	rmdir(dir);
	return finish("test_backend");
}
