// SPDX-License-Identifier: GPL-2.0-only
/* Arguments: tool, boot.cfg fixture, DTB of the h5000. The records are made up. */
#include <libfdt.h>
#include "harness.h"

#define REC 0x14a4
#define MEM "/memory@a0000000"

static unsigned char rec[REC];

static void put(size_t off, const char *s)
{
	memcpy(rec + off, s, strlen(s));
}

static void record(const char *model, unsigned char mib)
{
	memset(rec, 0, REC);
	put(0x06, "SYNTHETIC123");
	put(0x1a, "Synthetic Maker");
	put(0x4e, model);
	put(0x5e, "Z9.99");             /* fills its field */
	rec[0x148c] = mib;
}

static void running_memory(uint32_t size)
{
	fdt32_t be[2] = { cpu_to_fdt32(0xa0000000), cpu_to_fdt32(size) };
	char p[400];

	sh("mkdir -p '%s/dt" MEM "'", tmp);
	snprintf(p, sizeof(p), "%s/dt" MEM "/reg", tmp);
	store(p, be, sizeof(be));
}

static void want_common(const char *model)
{
	want_reset();
	want_str("/:model", model);
	want_str("/:serial-number", "SYNTHETIC123");
	want_str("/:hp,product-revision", "Z9.99");
}

int main(int argc, char **argv)
{
	fdt32_t reg[2] = { cpu_to_fdt32(0xa0000000), cpu_to_fdt32(0x04000000) };

	if (argc != 4)
		return 99;
	harness_init(argc, argv);
	running_compatible("hp,ipaq-h5000");

	record("hp iPAQ h5550", 0x80);
	setup("h5550, RAM size unknown", rec, REC);
	expect_refused("--apply");

	running_memory(0x08000000);
	setup("h5550", rec, REC);
	TCHECK(run("--apply") == 0 && sentinel("OK backend=h5000 variant=h5550 "));
	TCHECK(strstr(out, "notes=0"));
	want_common("hp iPAQ h5550");
	compare(0);
	TCHECK(run("--apply") == 0 && strstr(out, "dtb_changed=0"));

	running_memory(0x04000000);
	setup("h5550, record and RAM disagree", rec, REC);
	TCHECK(run("--apply") == 0 && strstr(out, "notes=1"));
	record("HP iPAQ h5450  ", 0x40);
	rec[0x06] = 0x07;
	setup("h5450, padded name, serial number is not plain text", rec, REC);
	TCHECK(run("--apply") == 0 && strstr(out, "notes=2"));
	want_reset();
	want_str("/:model", "HP iPAQ h5450");
	want_str("/:hp,product-revision", "Z9.99");
	want_bytes(MEM ":reg", reg, sizeof(reg));
	compare(0);

	record("hp iPAQ h5550", 0x80);
	running_memory(0x08000000);
	setup("output file", rec, REC);
	{
		const char *file = strrchr(base_dtb(0), '/');
		char in[700], to[700], args[1500];

		file = file ? file + 1 : base_dtb(0);
		snprintf(in, sizeof(in), "%s/%s", src, file);
		snprintf(to, sizeof(to), "%s/dtfixup/%s", boot, file);
		sh("mkdir '%s/dtfixup'", boot);
		snprintf(args, sizeof(args), "--dtb '%s' --output '%s'", in, to);
		TCHECK(run_output(args) == 0 && sentinel("OK backend=h5000 variant=h5550 "));
		TCHECK(strstr(out, "mode=output dtb_changed=1"));
		want_common("hp iPAQ h5550");
		compare(0);
		sh("cmp '%s/boot.cfg' '%s'", boot, cfg_fixture);
		sh("cmp '%s' '%s'", in, base_dtb(0));

		/* A tree that was fixed up before comes out as it is. */
		snprintf(args, sizeof(args), "--dtb '%s' --output '%s2'", to, to);
		TCHECK(run_output(args) == 0 && strstr(out, "dtb_changed=0"));
		sh("cmp '%s' '%s2'", to, to);

		snprintf(args, sizeof(args), "--dtb '%s' --output '%s'", in, in);
		TCHECK(run_output(args) == 1 && sentinel("FAILURE "));
		sh("cmp '%s' '%s'", in, base_dtb(0));
		snprintf(args, sizeof(args), "--dtb '%s'", in);
		TCHECK(run_output(args) == 1 && sentinel("FAILURE "));
		snprintf(args, sizeof(args), "--apply --label x --output '%s3'", to);
		TCHECK(run_output(args) == 1 && sentinel("FAILURE "));
		snprintf(args, sizeof(args), "--dtb '%s/hw' --output '%s3'", tmp, to);
		TCHECK(run_output(args) == 1 && sentinel("FAILURE "));
		sh("test ! -e '%s3'", to);
	}

	record("hp iPAQ h2200", 0x40);
	setup("another board's name", rec, REC);
	expect_refused("--apply");
	record("", 0x40);
	setup("no name", rec, REC);
	expect_refused("--apply");
	record("hp iPAQ h5550", 0x80);
	setup("short read", rec, REC - 1);
	expect_refused("--apply");
	TCHECK(strstr(out, "truncated"));
	memset(rec, 0xff, REC);
	setup("erased flash", rec, REC);
	expect_refused("--apply");
	return harness_finish("test_h5000");
}
