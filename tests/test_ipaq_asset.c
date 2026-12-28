// SPDX-License-Identifier: GPL-2.0-only
/*
 * Arguments: tool, boot.cfg fixture, DTBs of h2200, h3800, h3900, hx4700 and
 * hw6515. All records are made up; no serial number or address is a real unit's.
 */
#include <unistd.h>
#include <libfdt.h>
#include "harness.h"

#define REC 0x13f0
#define MEM_PXA "/memory@a0000000"
#define MEM_SA  "/memory@c0000000"
#define BTUART  "/soc/serial@40200000"
#define ASIC2_UART "/soc/memory-controller@a0000010/companion-chip@5,1000000/serial"

static unsigned char rec[REC];

static void put16(size_t off, unsigned int v)
{
	rec[off] = (unsigned char)v;
	rec[off + 1] = (unsigned char)(v >> 8);
}

static void put_text(size_t off, const char *s)
{
	for (; *s; s++, off += 2)
		put16(off, (unsigned char)*s);
	put16(off, 0);
}

static void compaq(const char *module, char bt, unsigned int mib)
{
	memset(rec, 0, REC);
	put_text(0x000, "1.1");
	put_text(0x00a, "SYNTHETIC123");
	put_text(0x032, "Compaq Computer Corporation");
	put_text(0x098, module);
	put_text(0x0b6, "9.9");
	put16(0x3d8, (unsigned char)bt);
	if (bt == 'Y')
		put_text(0x404, "BC-01");
	put16(0x5ea, mib);
}

/* What every record of the older layout sets. */
static void want_older(const char *module, const char *revision)
{
	want_reset();
	want_str("/:serial-number", "SYNTHETIC123");
	want_str("/:hp,module-id", module);
	if (revision)
		want_str("/:hp,product-revision", revision);
}

static void running_memory(const char *path, const uint32_t *v, int n)
{
	fdt32_t be[16];
	char p[400];
	int i;

	for (i = 0; i < n; i++)
		be[i] = cpu_to_fdt32(v[i]);
	sh("mkdir -p '%s/dt%s'", tmp, path);
	snprintf(p, sizeof(p), "%s/dt%s/reg", tmp, path);
	store(p, be, (size_t)n * 4);
}

static void test_h2200(void)
{
	memset(rec, 0, REC);
	put_text(0x00a, "SYNTHETIC123");
	put_text(0x032, "Hewlett-Packard Company.");
	put_text(0x098, "hp iPAQ h2200");
	put16(0x3d8, 'Y');
	running_compatible("hp,ipaq-h2200");
	setup("h2200", rec, REC);
	TCHECK(run("") == 0 && sentinel("OK backend=h2200 variant=h2200 ") && entries() == 1);
	TCHECK(run("--apply") == 0 && strstr(out, "dtb_changed=1 cfg_stanzas_changed=1"));
	want_older("hp iPAQ h2200", NULL);
	compare(0);
	TCHECK(run("--apply") == 0 && strstr(out, "dtb_changed=0 cfg_stanzas_changed=0"));

	put16(0x00a, 0x263a);
	setup("h2200, serial number is not plain text", rec, REC);
	TCHECK(run("") == 0 && strstr(out, "notes=2"));

	compaq("hp iPAQ h2200", 'Y', 32);
	setup("h2200, other manufacturer", rec, REC);
	expect_refused("--apply");
}

static void test_h3900(void)
{
	static const uint32_t mem64[] = { 0xa0000000, 0x04000000 };
	static const uint32_t banks[] = { 0xa0000000, 0x02000000, 0xa4000000, 0x02000000 };
	static const uint32_t wrong[] = { 0xc0000000, 0x04000000 };
	static const uint32_t empty[] = { 0xa0000000, 0 };
	static const uint32_t three[] = { 0xa0000000, 0x04000000, 0 };
	fdt32_t be[4];
	int i;

	running_compatible("hp,ipaq-h3900");
	compaq("iPAQ 3900", 'N', 32);
	setup("h3900, no running memory node", rec, REC);
	expect_refused("--apply");
	TCHECK(strstr(out, "RAM size is unknown"));

	running_memory(MEM_PXA, mem64, 2);
	setup("h3900, 32 MiB, no Bluetooth", rec, REC);
	TCHECK(run("--apply") == 0 && sentinel("OK backend=h3900 ") && strstr(out, "notes=0"));
	want_older("iPAQ 3900", "9.9");
	want_str("/rfkill-bluetooth:status", "disabled");
	want_str(BTUART ":status", "disabled");
	want_str("/flash@4000000:status", "disabled");
	compare(2);
	TCHECK(run("--apply") == 0 && strstr(out, "dtb_changed=0"));

	compaq("iPAQ 3900", 'Y', 48);
	setup("h3900, 48 MiB, Bluetooth", rec, REC);
	TCHECK(run("--apply") == 0);
	want_older("iPAQ 3900", "9.9");
	compare(2);

	setup("h3900, fitted parts disabled in the base", rec, REC);
	patch_src(2, "/rfkill-bluetooth", "status", "disabled", 9);
	patch_src(2, "/flash@4000000", "status", "disabled", 9);
	TCHECK(run("--apply") == 0);
	want_older("iPAQ 3900", "9.9");
	want_str("/rfkill-bluetooth:status", "okay");
	want_str("/flash@4000000:status", "okay");
	compare(2);

	/* the RAM size in use replaces the placeholder */
	running_memory(MEM_PXA, banks, 4);
	setup("h3900, two banks", rec, REC);
	TCHECK(run("--apply") == 0);
	for (i = 0; i < 4; i++)
		be[i] = cpu_to_fdt32(banks[i]);
	want_older("iPAQ 3900", "9.9");
	want_bytes(MEM_PXA ":reg", be, sizeof(be));
	compare(2);
	setup("h3900, unusable running memory", rec, REC);
	running_memory(MEM_PXA, wrong, 2);
	expect_refused("--apply");
	running_memory(MEM_PXA, empty, 2);
	expect_refused("--apply");
	running_memory(MEM_PXA, three, 3);
	expect_refused("--apply");
	running_memory(MEM_PXA, mem64, 2);

	/* Bluetooth fields that disagree, and an unknown flash size */
	put_text(0x404, "");
	put16(0x5ea, 64);
	setup("h3900, unclear fields", rec, REC);
	TCHECK(run("--apply") == 0 && strstr(out, "notes=2"));
	want_older("iPAQ 3900", "9.9");
	compare(2);
	compaq("iPAQ 3900", 'N', 48);
	put_text(0x404, "BC-01");
	setup("h3900, no Bluetooth but a module type", rec, REC);
	TCHECK(run("--apply") == 0 && strstr(out, "notes=1"));
	compare(2);

	/* not a record of this board */
	compaq("iPAQ 3800", 'Y', 32);
	setup("h3800 record on an h3900", rec, REC);
	expect_refused("--apply");
	compaq("iPAQ 3900", 'Y', 32);
	put_text(0x000, "2.0");
	setup("other record version", rec, REC);
	expect_refused("--apply");
	compaq("iPAQ 3900", 'Y', 32);
	setup("short record", rec, REC - 1);
	expect_refused("--apply");
	TCHECK(strstr(out, "truncated"));
	memset(rec, 0xff, REC);
	setup("erased flash", rec, REC);
	expect_refused("--apply");
	memset(rec, 0, REC);
	setup("zeroed flash", rec, REC);
	expect_refused("--apply");
}

static void test_h3800(void)
{
	static const uint32_t mem32[] = { 0xc0000000, 0x02000000 };
	fdt32_t be[2] = { cpu_to_fdt32(0xc0000000), cpu_to_fdt32(0x02000000) };

	running_compatible("hp,ipaq-h3800");
	running_memory(MEM_SA, mem32, 2);
	compaq("iPAQ 3800", 'N', 32);
	setup("h3800, 32 MiB of RAM, no Bluetooth", rec, REC);
	TCHECK(run("--apply") == 0 && sentinel("OK backend=h3800 "));
	want_older("iPAQ 3800", "9.9");
	want_bytes(MEM_SA ":reg", be, sizeof(be));
	want_str("/rfkill-bluetooth:status", "disabled");
	want_str(ASIC2_UART ":status", "disabled");
	compare(1);

	/* a forced backend still checks the record */
	setup("h3800 record, h3900 forced", rec, REC);
	expect_refused("--apply --backend h3900");
}

/* Locally administered, so no maker can have assigned them. */
static const unsigned char wifi[6] = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
static const unsigned char bt[6] = { 0x02, 0xaa, 0xbb, 0xcc, 0xdd, 0xee };
static const unsigned char bt_lsb[6] = { 0xee, 0xdd, 0xcc, 0xbb, 0xaa, 0x02 };

static void later(const char *model)
{
	memset(rec, 0, REC);
	put_text(0x00a, "SYNTHETIC123");
	put_text(0x098, model);
	put_text(0x0b6, "Z9");
	put_text(0x418, "A");
	put_text(0x42c, "12345678");     /* fills its field */
	put_text(0x468, "8765432");
	memcpy(rec + 0x460, wifi, 6);
	memcpy(rec + 0x49c, bt, 6);
}

static void want_later(void)
{
	want_reset();
	want_str("/:serial-number", "SYNTHETIC123");
	want_str("/:hp,product-revision", "Z9");
}

static void test_hx4700(void)
{
	static const uint32_t mem64[] = { 0xa0000000, 0x04000000 };
	static const unsigned char bad[][6] = {
		{ 0 }, { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff },
		{ 0x01, 0x00, 0x5e, 0x00, 0x00, 0x01 },
	};
	size_t i;

	running_compatible("hp,ipaq-hx4700");
	running_memory(MEM_PXA, mem64, 2);
	later("hp iPAQ hx4700");
	setup("hx4700", rec, REC);
	TCHECK(run("--apply") == 0 && sentinel("OK backend=hx4700 variant=hx4700 "));
	TCHECK(strstr(out, "notes=0") && strstr(out, "firmware version: \"12345678\"\n"));
	TCHECK(strstr(out, "Wi-Fi address: 02:11:22:33:44:55\n"));
	TCHECK(strstr(out, "Bluetooth address: 02:aa:bb:cc:dd:ee\n"));
	/* the model of the tree differs in case only, and stays */
	want_later();
	want_bytes("/wlan@15000000:local-mac-address", wifi, 6);
	want_bytes("/bluetooth:local-bd-address", bt_lsb, 6);
	compare(3);
	TCHECK(run("--apply") == 0 && strstr(out, "dtb_changed=0"));

	for (i = 0; i < 3; i++) {
		later("HP iPAQ hx4705");
		memcpy(rec + 0x460, bad[i], 6);
		memcpy(rec + 0x49c, bad[i], 6);
		setup("hx4700, unusable addresses", rec, REC);
		TCHECK(run("--apply") == 0 && strstr(out, "notes=2"));
		TCHECK(strstr(out, "no usable Wi-Fi address"));
		TCHECK(strstr(out, "no usable Bluetooth address"));
		want_later();
		want_str("/:model", "HP iPAQ hx4705");
		compare(3);
	}

	/* the controller moves below its serial port one day */
	later("hp iPAQ hx4700");
	setup("hx4700, Bluetooth node below a serial port", rec, REC);
	patch_src(3, "/serial", "reg", "", 0);
	patch_src(3, "/serial/bluetooth", "reg", "", 0);
	TCHECK(run("--apply") == 0 && strstr(out, "no single Bluetooth node"));
	want_later();
	want_bytes("/wlan@15000000:local-mac-address", wifi, 6);
	compare(3);

	later("hp iPAQ hw6515");
	setup("hw6515 record on an hx4700", rec, REC);
	expect_refused("--apply");
	memset(rec, 0xff, REC);
	setup("hx4700, erased flash", rec, REC);
	expect_refused("--apply");
	memset(rec, 0, REC);
	setup("hx4700, zeroed flash", rec, REC);
	expect_refused("--apply");
}

static void test_hw6515(void)
{
	running_compatible("hp,ipaq-hw6515");
	later("hp iPAQ hw6510");
	setup("hw6515, no Bluetooth node", rec, REC);
	TCHECK(run("--apply") == 0 && sentinel("OK backend=hw6515 variant=hw6510 "));
	TCHECK(strstr(out, "notes=1") && strstr(out, "no single Bluetooth node"));
	/* the vendor never reads this field on the board */
	TCHECK(!strstr(out, "Wi-Fi"));
	want_later();
	want_str("/:model", "hp iPAQ hw6510");
	compare(4);

	setup("hw6515, a node for the controller", rec, REC);
	patch_src(4, "/usb", "reg", "", 0);
	patch_src(4, "/usb/bluetooth@1", "reg", "\0\0\0\1", 4);
	TCHECK(run("--apply") == 0 && strstr(out, "notes=0"));
	want_later();
	want_str("/:model", "hp iPAQ hw6510");
	want_bytes("/usb/bluetooth@1:local-bd-address", bt_lsb, 6);
	compare(4);

	/* a name that fills its field runs into the revision */
	later("hp iPAQ hw6515c");
	setup("hw6515, a 15 character model name", rec, REC);
	TCHECK(run("--apply") == 0 && sentinel("OK backend=hw6515 variant=hw6515c "));
	want_later();
	want_str("/:model", "hp iPAQ hw6515c");
	compare(4);
}

int main(int argc, char **argv)
{
	if (argc != 8)
		return 99;
	harness_init(argc, argv);
	test_h2200();
	test_h3900();
	test_h3800();
	test_hx4700();
	test_hw6515();
	return harness_finish("test_ipaq_asset");
}
