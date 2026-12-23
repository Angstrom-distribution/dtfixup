// SPDX-License-Identifier: GPL-2.0-only
#include "check.h"
#include "bootcfg.h"

static char *run(const char *in, const char *label, struct bootcfg_stats *st)
{
	char *out; size_t n;

	if (bootcfg_set_dtb(in, strlen(in), label, "/x.dtb", &out, &n, st))
		exit(99);
	return out;
}

int main(int argc, char **argv)
{
	struct bootcfg_stats st;
	char path[4096], *in = malloc(4096), *o, *o2;
	FILE *f;
	size_t n;

	snprintf(path, sizeof(path), "%s/boot.cfg", argv[1]);
	(void)argc;
	f = fopen(path, "r"); n = fread(in, 1, 4095, f); in[n] = 0; fclose(f);

	o = run(in, NULL, &st);
	CHECK(st.stanzas == 3 && st.selected == 3 && st.changed == 2 && st.no_kernel == 1);
	CHECK(strstr(o, "KERNEL=/zImage\nDTB=/x.dtb\nAPPEND=root=/dev/mmcblk0p2") != NULL);
	CHECK(strstr(o, "DTB=/old.dtb") == NULL);
	CHECK(strstr(o, "LABEL=Recovery\nAPPEND=nothing") != NULL);
	o2 = run(o, NULL, &st);
	CHECK(st.changed == 0 && !strcmp(o, o2));
	free(o); free(o2);

	o = run(in, "Linux SD", &st);
	CHECK(st.selected == 1 && st.changed == 1 && strstr(o, "DTB=/old.dtb") != NULL);
	free(o);
	o = run(in, "Nope", &st);
	CHECK(st.selected == 0 && !strcmp(o, in));
	free(o);

	o = run("LABEL=a\r\nKERNEL=/k\r\nAPPEND=q\r\n", NULL, &st);
	CHECK(!strcmp(o, "LABEL=a\r\nKERNEL=/k\r\nDTB=/x.dtb\r\nAPPEND=q\r\n"));
	free(o);
	o = run("LABEL=a\nKERNEL=/k", NULL, &st);
	CHECK(!strcmp(o, "LABEL=a\nKERNEL=/k\nDTB=/x.dtb"));
	o2 = run(o, NULL, &st);
	CHECK(st.changed == 0 && !strcmp(o, o2));
	free(o); free(o2);
	o = run("LABEL=a\nKERNEL=/k\nDTB=/a\nDTB=/b\n", NULL, &st);
	CHECK(!strcmp(o, "LABEL=a\nKERNEL=/k\nDTB=/x.dtb\n") && st.changed == 1);
	free(o);

	/* the spellings kexecboot accepts */
	o = run("label = a\n kernel=/k\n  DTB = /old.dtb\n\tLabel=b \nKERNEL\t= /k2\n", NULL, &st);
	CHECK(st.stanzas == 2 && st.changed == 2);
	CHECK(!strcmp(o, "label = a\n kernel=/k\nDTB=/x.dtb\n\tLabel=b \nKERNEL\t= /k2\nDTB=/x.dtb\n"));
	free(o);
	o = run("LABEL=a\nKERNEL=/k\n  label=b\nkernel=/k2\ndtb=/b.dtb\n", "a", &st);
	CHECK(st.stanzas == 2 && st.selected == 1 && st.changed == 1);
	CHECK(!strcmp(o, "LABEL=a\nKERNEL=/k\nDTB=/x.dtb\n  label=b\nkernel=/k2\ndtb=/b.dtb\n"));
	free(o);
	o = run("LABEL=a\nKERNEL=/k\n dtb = /x.dtb \n", NULL, &st);
	CHECK(st.changed == 0 && !strcmp(o, "LABEL=a\nKERNEL=/k\n dtb = /x.dtb \n"));
	free(o);
	/* and what it ignores: comments, other keys, keys without a value */
	o = run("KERNEL=/none\nLABEL=a\n#KERNEL=/c\nKERNELS=/k\nKERNEL\nKERNEL=\n", NULL, &st);
	CHECK(st.stanzas == 1 && st.no_kernel == 1 && st.changed == 0);
	free(o);
	o = run("LABEL=a\nKERNEL=/k\nLABEL=\n#DTB=/c\nDTB=\n", NULL, &st);
	CHECK(st.stanzas == 1 && !strcmp(o, "LABEL=a\nKERNEL=/k\nDTB=/x.dtb\nLABEL=\n#DTB=/c\nDTB=\n"));
	free(o);
	{
		const char *two = "DEFAULT=x\nLABEL=old\nKERNEL=/o\nLABEL=new\nKERNEL=/n\n"
				  "PRIORITY=5\nDTB=/a\nAPPEND=q";
		char *p, *p2;
		size_t len, len2;

		CHECK(!bootcfg_add_fitted(two, strlen(two), "/x.dtb", &p, &len, &st));
		CHECK(st.changed == 1 && !strncmp(p, two, strlen(two)));
		CHECK(!strcmp(p + strlen(two), "\nLABEL=new (fitted)\nKERNEL=/n\nAPPEND=q\n"
					       "DTB=/x.dtb\nPRIORITY=6\n"));
		CHECK(!bootcfg_add_fitted(p, len, "/x.dtb", &p2, &len2, &st));
		CHECK(st.changed == 0 && !strcmp(p, p2));
		free(p); free(p2);
		CHECK(!bootcfg_add_fitted("LABEL=a\nAPPEND=q\n", 17, "/x.dtb", &p, &len, &st));
		CHECK(st.selected == 0 && st.changed == 0);
		free(p);
	}
	o = run("", NULL, &st);
	CHECK(st.stanzas == 0 && o[0] == 0);
	free(o); free(in);
	return finish("test_bootcfg");
}
