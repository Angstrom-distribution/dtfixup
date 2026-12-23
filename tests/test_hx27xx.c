// SPDX-License-Identifier: GPL-2.0-only
/* Arguments: tool, boot.cfg fixture, DTBs of hx2750, hx2755, hx2790 and hx2790b. */
#include <unistd.h>
#include <libfdt.h>
#include "harness.h"
#include "hx27xx-synthetic.h"

#define BLK 0x11490

static const char *const names[4] = { "hx2750", "hx2755", "hx2790", "hx2790b" };
static unsigned char full[BLK], blk[BLK];
static const unsigned char *block;      /* of the current case */

static void use(const char *what, const unsigned char *b)
{
	block = b;
	setup(what, b, BLK);
}

/* Every installed tree carries the block's IDs; nothing else is wanted yet. */
static void want_none(void)
{
	char product[8], model[4] = "";

	want_reset();
	want_u32("/:hp,board-id", block[1]);
	snprintf(product, sizeof(product), "%u%u", block[2], block[3]);
	want_str("/:hp,product-id", product);
	memcpy(model, block + 4, 3);
	if (model[0])
		want_str("/:hp,model-id", model);
}

/* Highest clock and voltage the kernel would enable for the installed grade. */
static void check_rating(uint32_t max_mhz, uint32_t max_uv)
{
	int cpu = fdt_path_offset(got, "/cpus/cpu@0"), t, o, rows = 0;
	const fdt32_t *g = fdt_getprop(got, cpu, "marvell,speed-grade", NULL);
	uint32_t hz = 0, uv = 0;

	TCHECK(g != NULL);
	if (!g)
		return;
	t = fdt_path_offset(got, "/opp-table-hx27xx");
	fdt_for_each_subnode(o, got, t) {
		const fdt32_t *hw = fdt_getprop(got, o, "opp-supported-hw", NULL);
		const fdt32_t *f = fdt_getprop(got, o, "opp-hz", NULL);
		const fdt32_t *v = fdt_getprop(got, o, "opp-microvolt", NULL);

		if (!(fdt32_ld(hw) >> fdt32_ld(g) & 1))
			continue;
		rows++;
		if (fdt32_ld(f + 1) > hz) hz = fdt32_ld(f + 1);
		if (fdt32_ld(v) > uv) uv = fdt32_ld(v);
	}
	TCHECK(rows >= 2 && hz == max_mhz * 1000000 && uv == max_uv);
}

static void want_panel(int mqsr)
{
	static const char *const k[6] = {
		"/panel/panel-timing:hfront-porch", "/panel/panel-timing:hback-porch",
		"/panel/panel-timing:hsync-len", "/panel/panel-timing:vfront-porch",
		"/panel/panel-timing:vback-porch", "/panel/panel-timing:vsync-len",
	};
	static const uint32_t v[2][6] = { { 18, 42, 20, 4, 3, 4 }, { 6, 21, 8, 2, 2, 3 } };
	int i;

	for (i = 0; i < 6; i++)
		want_u32(k[i], v[mqsr][i]);
	want_u32("/backlight:post-pwm-on-delay-ms", mqsr ? 145 : 95);
	if (!mqsr)
		want_bytes("/panel:enable-gpios", "", -1);
}

#define SOCKET "/pcmcia/socket@1:status"
#define GRADE  "/cpus/cpu@0:marvell,speed-grade"
#define SERIAL "/:serial-number"
#define PRODUCT "/:hp,product-number"

/* A base tree that describes the sensor gets it switched by the block. */
static void compare_unit(int n, const unsigned char *block)
{
	load(base_dtb(n), base, DTBMAX);
	if (fdt_path_offset(base, "/soc/spi@41900000/fingerprint@0") >= 0)
		want_str("/soc/spi@41900000:status", block[0x0c] ? "okay" : "disabled");
	compare(n);
}

static void test_run(void)
{
	static const char serial[] = "SYNTHETIC1";
	char p[400];
	int n;

	/* the fastest grade, with the texts a real block has */
	synthetic(full, BLK, "HP iPAQ hx2790b");
	full[7] = 3;
	memcpy(full + 0x12, "XX000X#ABU", 10);
	memcpy(full + 0x40, serial, sizeof(serial));
	use("synthetic hx2790b, dry run", full);
	TCHECK(run("") == 0 && sentinel("OK ") && strstr(out, "mode=dry-run"));
	TCHECK(entries() == 1);
	sh("cmp '%s/boot.cfg' '%s'", boot, cfg_fixture);

	cur = "synthetic hx2790b, apply";
	TCHECK(run("--apply") == 0 && sentinel("OK ") && strstr(out, "variant=hx2790b"));
	TCHECK(strstr(out, "dtb_changed=1 cfg_stanzas_changed=1"));
	want_none();
	want_str(SERIAL, serial);
	want_str(PRODUCT, "XX000X#ABU");
	want_str(SOCKET, "okay");
	compare_unit(3, full);
	check_rating(624, 1550355);
	TCHECK(entries() == 3);
	sh("test $(grep -c '^DTB=/boot/dtfixup/pxa270-hp-ipaq-hx2790b.dtb$' '%s/boot.cfg') = 1", boot);
	sh("grep -q '^DTB=/old.dtb$' '%s/boot.cfg'", boot);
	sh("cmp '%s'/boot.cfg.bak-* '%s'", boot, cfg_fixture);
	sh("cmp '%s' '%s/pxa270-hp-ipaq-hx2790b.dtb'", base_dtb(3), src);

	cur = "synthetic hx2790b, second apply";
	sh("rm -rf '%s/snap' && cp -a '%s' '%s/snap'", tmp, boot, tmp);
	TCHECK(run("--apply") == 0 && strstr(out, "dtb_changed=0 cfg_stanzas_changed=0"));
	sh("diff -r '%s' '%s/snap'", boot, tmp);
	snprintf(p, sizeof(p), "%s/hw", tmp);
	n = (int)load(p, blk, BLK);
	TCHECK(n == BLK && !memcmp(blk, full, BLK));

	cur = "synthetic hx2790b, its own straps";
	TCHECK(run("--apply --straps c4000000") == 0 && strstr(out, "dtb_changed=0"));

	/* As installed: the kernel's DTBs are in the boot directory itself. */
	use("synthetic hx2790b, source is the boot directory", full);
	sh("cp '%s'/*.dtb '%s'", src, boot);
	n = entries();
	{
		char args[400];

		snprintf(args, sizeof(args), "--apply --dtb-dir '%s'", boot);
		TCHECK(run(args) == 0 && strstr(out, "dtb_changed=1"));
		compare_unit(3, full);
		/* dtfixup/ and the boot.cfg backup; the source is untouched */
		TCHECK(entries() == n + 2);
		sh("cmp '%s' '%s/pxa270-hp-ipaq-hx2790b.dtb'", base_dtb(3), boot);
		TCHECK(run(args) == 0 && strstr(out, "dtb_changed=0 cfg_stanzas_changed=0"));
		TCHECK(entries() == n + 2);
	}

	use("synthetic hx2790b, output directory refused", full);
	{
		char args[400];

		sh("mkdir '%s/dtfixup' && cp '%s'/*.dtb '%s/dtfixup'", boot, src, boot);
		snprintf(args, sizeof(args), "--apply --dtb-dir '%s/dtfixup'", boot);
		TCHECK(run(args) == 1 && strstr(out, "also --dtb-dir"));
		sh("rm -r '%s/dtfixup' && ln -s '%s' '%s/dtfixup'", boot, src, boot);
		TCHECK(run("--apply") == 1 && strstr(out, "not a directory"));
		sh("cmp '%s/boot.cfg' '%s'", boot, cfg_fixture);
	}

	use("synthetic hx2790b, one label", full);
	TCHECK(run("--apply --label 'Linux SD'") == 0 && strstr(out, "cfg_stanzas_changed=1"));
	sh("grep -q '^DTB=/old.dtb$' '%s/boot.cfg'", boot);

	use("synthetic hx2790b, no label", full);
	TCHECK(run_as_is("--apply") == 0 && strstr(out, "cfg_stanzas_changed=1"));
	sh("grep -q '^LABEL=.* (fitted)$' '%s/boot.cfg'", boot);
	sh("grep -q '^DTB=/old.dtb$' '%s/boot.cfg'", boot);
	TCHECK(run_as_is("--apply") == 0 && strstr(out, "dtb_changed=0 cfg_stanzas_changed=0"));

	use("synthetic hx2790b, no boot.cfg", full);
	sh("rm '%s/boot.cfg'", boot);
	TCHECK(run_as_is("--apply") == 1);              /* nothing to start */
	sh("touch '%s/zImage'", boot);
	TCHECK(run_as_is("--apply") == 0 && sentinel("OK "));
	sh("grep -q '^LABEL=Linux (fitted)$' '%s/boot.cfg'", boot);
	sh("grep -q '^DTB=/boot/dtfixup/pxa270-hp-ipaq-hx2790b.dtb$' '%s/boot.cfg'", boot);

	use("synthetic hx2790b, tree named by compatible", full);
	sh("mkdir '%s/dtb' && mv '%s/pxa270-hp-ipaq-hx2790b.dtb' '%s/dtb/hp,ipaq-hx2790b.dtb'",
	   src, src, src);
	TCHECK(run("--apply") == 0 && sentinel("OK "));

	use("synthetic hx2790b, refusals", full);
	TCHECK(entries() == 1);
	expect_refused("--apply --label Recovery");
	expect_refused("--apply --label None");
	expect_refused("--apply --bogus");
	expect_refused("--apply --straps");
	expect_refused("--apply --straps zz");
	expect_refused("--apply --straps 0");
	expect_refused("--apply --straps c4000001");
	expect_refused("--apply --straps 84000000");    /* 520 MHz straps */
	expect_refused("--apply --straps 44000000");    /* no such grade */
	expect_refused("--apply --mtd /nonexistent");
	expect_refused("--apply --dtb-prefix /");
	{
		char args[400];

		sh("mkdir '%s/other' && cp '%s/boot.cfg' '%s/other'", tmp, boot, tmp);
		snprintf(args, sizeof(args), "--apply --boot-dir '%s/other'", tmp);
		expect_refused(args);
		sh("test $(ls '%s/other' | wc -l) = 1 && rm -r '%s/other'", tmp, tmp);
	}
	sh("head -c 65535 '%s/hw' > '%s/short' && mv '%s/short' '%s/hw'", tmp, tmp, tmp, tmp);
	expect_refused("--apply");
	TCHECK(strstr(out, "truncated"));
	use("synthetic hx2790b, boot.cfg is a link", full);
	sh("mv '%s/boot.cfg' '%s/real.cfg' && ln -s ../real.cfg '%s/boot.cfg'", boot, tmp, boot);
	expect_refused("--apply");
	sh("test -L '%s/boot.cfg'", boot);
	use("synthetic hx2790b, boot.cfg mode", full);
	sh("chmod 600 '%s/boot.cfg'", boot);
	TCHECK(run("--apply") == 0);
	sh("test $(stat -c %%a '%s/boot.cfg') = 600", boot);

	use("synthetic hx2790b, damaged source trees", full);
	sh("rm '%s/pxa270-hp-ipaq-hx2790b.dtb'", src);
	expect_refused("--apply");
	sh("head -c 2000 '%s' > '%s/pxa270-hp-ipaq-hx2790b.dtb'", base_dtb(3), src);
	expect_refused("--apply");
	sh("cp '%s' '%s/pxa270-hp-ipaq-hx2790b.dtb'", base_dtb(0), src);
	expect_refused("--apply");
}

static void test_synthetic(void)
{
	static const uint32_t mhz[4] = { 0, 312, 520, 624 };
	static const uint32_t uv[4] = { 0, 1261308, 1445247, 1550355 };
	static const unsigned char bad_cpu[] = { 0, 4, 0x13, 0xff };
	char name[64], model[32];
	unsigned int m, g, i;

	/* every model at every grade */
	for (m = 0; m < 4; m++)
		for (g = 1; g <= 3; g++) {
			snprintf(model, sizeof(model), "HP iPAQ %s", names[m]);
			snprintf(name, sizeof(name), "synthetic %s type %u", names[m], g);
			synthetic(blk, BLK, model);
			blk[7] = (unsigned char)g;
			use(name, blk);
			TCHECK(run("--apply") == 0 && sentinel("OK "));
			want_none();
			want_u32(GRADE, g);
			want_str(SOCKET, "okay");
			want_str("/flash@8000000:status", "okay");
			if (g == 1)
				want_u32("/opp-table-hx27xx/opp-416000000:opp-supported-hw", 0xd);
			compare_unit((int)m, blk);
			check_rating(mhz[g], uv[g]);
			TCHECK(run("--apply") == 0 && strstr(out, "dtb_changed=0"));
		}

	/* everything absent, strobe on GPIO53 */
	synthetic(blk, BLK, "HP iPAQ hx2750");
	blk[0] = 0;
	blk[7] = 1;
	memset(blk + 8, 0, 6);
	memcpy(blk + 0x40, "SYNTHETIC0123456", 16);
	use("synthetic hx2750, all parts absent, GPIO53", blk);
	expect_refused("--apply");
	TCHECK(strstr(out, "--allow-gpio53-strobe"));
	TCHECK(run("--apply --allow-gpio53-strobe") == 0);
	want_none();
	want_str(SERIAL, "SYNTHETIC0123456");
	want_u32(GRADE, 1);
	want_u32("/opp-table-hx27xx/opp-416000000:opp-supported-hw", 0xd);
	want_str(SOCKET, "disabled");
	want_str("/soc/serial@40200000:status", "disabled");
	want_str("/flash@8000000:status", "disabled");
	want_str("/soc/irda@40800000:status", "disabled");
	want_bytes("/sound/simple-audio-card,cpu:playback-only", "", 0);
	want_bytes("/soc/pinctrl@40e00054/latch-pins/latch-out-pins:groups", "P53\0P52\0P88", 12);
	want_bytes("/soc/pinctrl@40e00054/latch-pins/latch-sense-pins:groups", "P18", 4);
	{
		const fdt32_t *old;
		fdt32_t cs[3];

		load(base_dtb(0), base, DTBMAX);
		old = fdt_getprop(base, fdt_path_offset(base, "/spi"), "cs-gpios", NULL);
		memcpy(cs, old, sizeof(cs));
		cs[1] = cpu_to_fdt32(53);
		want_bytes("/spi:cs-gpios", cs, sizeof(cs));
	}
	compare_unit(0, blk);

	/* each flag moves its own node and no other */
	for (i = 0; i < 5; i++) {
		static const char *const key[5] = {
			SOCKET, "/soc/serial@40200000:status", "/flash@8000000:status",
			"/soc/irda@40800000:status", "/sound/simple-audio-card,cpu:playback-only",
		};
		static const unsigned char off[5] = { 0x08, 0x09, 0x0a, 0x0b, 0x0d };

		synthetic(blk, BLK, "HP iPAQ hx2790b");
		blk[off[i]] = 0;
		snprintf(name, sizeof(name), "synthetic hx2790b, byte 0x%02x cleared", off[i]);
		use(name, blk);
		TCHECK(run("--apply") == 0);
		want_none();
		want_u32(GRADE, 2);
		if (i)
			want_str(SOCKET, "okay");
		if (i < 4)
			want_str(key[i], "disabled");
		else
			want_bytes(key[i], "", 0);
		compare_unit(3, blk);
	}

	/* undefined flag values leave their nodes alone */
	synthetic(blk, BLK, "HP iPAQ hx2790b");
	blk[7] = 3;
	memset(blk + 8, 0x5a, 5);
	use("synthetic hx2790b, undefined flags", blk);
	TCHECK(run("--apply") == 0 && strstr(out, "Wi-Fi value 0x5a is undefined"));
	read_got(3);
	TCHECK(!fdt_getprop(got, fdt_path_offset(got, "/pcmcia/socket@1"), "status", NULL));

	/* models without a device tree of their own */
	synthetic(blk, BLK, "HP iPAQ hx2795b");
	use("synthetic hx2795b", blk);
	TCHECK(run("--apply") == 0 && strstr(out, "variant=hx2795b"));
	want_none();
	want_str("/:model", "HP iPAQ hx2795b");
	want_u32(GRADE, 2);
	want_str(SOCKET, "okay");
	compare_unit(3, blk);

	/* panel */
	synthetic(blk, BLK, "HP iPAQ hx2790");
	use("synthetic hx2790, MQSR straps", blk);
	TCHECK(run("--apply --straps 84000000") == 0);
	want_none();
	want_u32(GRADE, 2);
	want_str(SOCKET, "okay");
	want_str("/flash@8000000:status", "okay");
	want_panel(1);
	{
		fdt32_t en[3];

		load(base_dtb(2), base, DTBMAX);
		en[0] = cpu_to_fdt32(fdt_get_phandle(base, fdt_path_offset(base, "/spi/gpio@0")));
		en[1] = cpu_to_fdt32(12);
		en[2] = 0;
		want_bytes("/panel:enable-gpios", en, sizeof(en));
	}
	compare_unit(2, blk);

	synthetic(blk, BLK, "HP iPAQ hx2790b");
	blk[0x1e] = 1;
	use("synthetic hx2790b, panel selector 1", blk);
	TCHECK(run("--apply") == 0);
	want_none();
	want_u32(GRADE, 2);
	want_str(SOCKET, "okay");
	want_panel(0);
	compare_unit(3, blk);
	TCHECK(run("--apply --straps 84000000") == 0);
	read_got(3);
	TCHECK(fdt_getprop(got, fdt_path_offset(got, "/panel"), "enable-gpios", NULL) != NULL);

	blk[0x1e] = 2;
	use("synthetic hx2790b, panel selector 2", blk);
	TCHECK(run("--apply") == 0 && strstr(out, "panel left alone"));
	want_none();
	want_u32(GRADE, 2);
	want_str(SOCKET, "okay");
	compare_unit(3, blk);

	/* a tree with a sensor node */
	for (i = 0; i < 2; i++) {
		synthetic(blk, BLK, "HP iPAQ hx2790");
		blk[0x0c] = (unsigned char)i;
		use(i ? "synthetic sensor fitted" : "synthetic sensor absent", blk);
		patch_src(2, "/soc/spi@41900000/fingerprint@0", "reg", "\0\0\0", 4);
		TCHECK(run("--apply") == 0);
		want_none();
		want_u32(GRADE, 2);
		want_str(SOCKET, "okay");
		want_str("/flash@8000000:status", "okay");
		want_str("/soc/spi@41900000:status", i ? "okay" : "disabled");
		compare_unit(2, blk);
	}

	/* a base tree with the wrong bank size gets the model's */
	{
		fdt32_t reg[2] = { cpu_to_fdt32(0xa0000000), cpu_to_fdt32(0x08000000) };

		synthetic(blk, BLK, "HP iPAQ hx2790");
		blk[0x1148c] = 0x80;
		use("synthetic hx2790 with a 128 MiB base", blk);
		patch_src(2, "/memory@a0000000", "reg", reg, sizeof(reg));
		TCHECK(run("--apply") == 0 && strstr(out, "model rule 64 MiB"));
		read_got(2);
		reg[1] = cpu_to_fdt32(0x04000000);
		TCHECK(!memcmp(fdt_getprop(got, fdt_path_offset(got, "/memory@a0000000"),
					   "reg", NULL), reg, sizeof(reg)));
	}

	/* ratings: anything unknown or beyond them is refused */
	for (i = 0; i < sizeof(bad_cpu); i++) {
		synthetic(blk, BLK, "HP iPAQ hx2750");
		blk[7] = bad_cpu[i];
		use("synthetic undefined CPU type", blk);
		expect_refused("--apply");
		expect_refused("");
	}
	synthetic(blk, BLK, "HP iPAQ hx2750");
	{
		fdt32_t hot[3] = { cpu_to_fdt32(1550355), cpu_to_fdt32(1550355), cpu_to_fdt32(1705000) };
		fdt32_t over[3] = { cpu_to_fdt32(1445247), cpu_to_fdt32(1445247), cpu_to_fdt32(1800000) };
		fdt32_t minhot[3] = { cpu_to_fdt32(1445247), cpu_to_fdt32(1550355), cpu_to_fdt32(1705000) };
		fdt32_t lim = cpu_to_fdt32(1800000);
		const char *opp = "/opp-table-hx27xx/opp-520000000";
		const char *reg = "/soc/i2c@40f00180/regulator@14/regulators/v3";

		use("synthetic tree: 624 MHz voltage on a type 2 part", blk);
		patch_src(0, opp, "opp-microvolt", hot, sizeof(hot));
		expect_refused("--apply");
		use("synthetic tree: only the minimum is above the rating", blk);
		patch_src(0, opp, "opp-microvolt", minhot, sizeof(minhot));
		expect_refused("--apply");
		use("synthetic tree: single-value voltage", blk);
		patch_src(0, opp, "opp-microvolt", over, 4);
		expect_refused("--apply");
		use("synthetic tree: voltage above the regulator limit", blk);
		patch_src(0, opp, "opp-microvolt", over, sizeof(over));
		expect_refused("--apply");
		use("synthetic tree: regulator limit above the CPU's", blk);
		patch_src(0, reg, "regulator-max-microvolt", &lim, 4);
		expect_refused("--apply");
		use("synthetic tree: operating point without a grade mask", blk);
		patch_src(0, opp, "opp-supported-hw", NULL, -1);
		expect_refused("--apply");
		use("synthetic tree: no operating points", blk);
		patch_src(0, "/cpus/cpu@0", "operating-points-v2", NULL, -1);
		expect_refused("--apply");
	}

	/* rejected blocks */
	memset(blk, 0xff, BLK);
	use("synthetic erased block", blk);
	expect_refused("--apply");
	synthetic(blk, BLK, "HP iPAQ hx2490");
	use("synthetic hx2490 block", blk);
	expect_refused("--apply");
	synthetic(blk, BLK, "");
	use("synthetic block without a model, like the WM5 template", blk);
	expect_refused("--apply");
}

static void test_selection(void)
{
	synthetic(blk, BLK, "HP iPAQ hx2750");
	use("backend from the running tree", blk);
	running_compatible("hp,ipaq-hx2790b");
	common_args = "";
	/* The block decides about the model, the running tree only about the family. */
	TCHECK(run("") == 0 && sentinel("OK backend=hx27xx variant=hx2750 "));

	use("running board without a backend", blk);
	running_compatible("vendor,unknown-board");
	expect_refused("--apply");
	TCHECK(strstr(out, "no backend for the running board vendor,unknown-board"));
	TCHECK(run("--apply --backend hx27xx") == 0 && sentinel("OK backend=hx27xx "));

	use("another board is running", blk);
	running_compatible("hp,ipaq-h2200");
	expect_refused("--apply");
	expect_refused("--apply --straps 84000000");
	TCHECK(strstr(out, "backend h2200 has no option --straps"));
	expect_refused("--apply --backend nope");

	use("no running tree", blk);
	expect_refused("--apply --dt-dir /nonexistent");
	TCHECK(strstr(out, "--backend"));

	use("bad straps", blk);
	running_compatible("hp,ipaq-hx2790b");
	expect_refused("--apply --straps xyz");
	TCHECK(strstr(out, "usage: dtfixup") && strstr(out, "bad argument --straps"));

	use("offset", blk);
	running_compatible("hp,ipaq-hx2790b");
	sh("{ head -c 4096 /dev/zero; cat '%s/hw'; } > '%s/shifted'", tmp, tmp);
	{
		char args[400];

		snprintf(args, sizeof(args), "--offset 0x1000 --mtd '%s/shifted'", tmp);
		TCHECK(run(args) == 0 && sentinel("OK "));
		snprintf(args, sizeof(args), "--offset 04096 --mtd '%s/shifted'", tmp);
		TCHECK(run(args) == 0 && sentinel("OK "));
		snprintf(args, sizeof(args), "--offset 0 --mtd '%s/shifted'", tmp);
		expect_refused(args);
	}
	expect_refused("--offset -1");
	expect_refused("--offset 12x");
	expect_refused("--offset 0x");
}

int main(int argc, char **argv)
{
	if (argc != 7)
		return 99;
	harness_init(argc, argv);
	common_args = "--backend hx27xx";
	test_run();
	test_synthetic();
	test_selection();
	return harness_finish("test_hx27xx");
}
