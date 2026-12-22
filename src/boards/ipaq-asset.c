// SPDX-License-Identifier: GPL-2.0-only
/* iPAQ h2200, h3800 and h3900: the asset record, see docs/ipaq-asset.md. */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <libfdt.h>
#include "boards.h"

#define ASSET_SIZE 0x13f0       /* what the vendor's readers fetch */
#define MAX_BANKS 8

struct board {
	const char *version, *maker, *module;   /* text that marks a record; version may be NULL */
	const char *dtb, *compat;
	/* Nodes the record decides about, NULL where it does not. */
	const char *memory, *rfkill, *bt_uart, *second_bank;
};

struct asset {
	char version[6];        /* +0x000 */
	char serial[21];        /* +0x00a */
	char maker[29];         /* +0x032 */
	char module[16];        /* +0x098 */
	char revision[6];       /* +0x0b6 */
	char cpu[16];           /* +0x0c0 */
	uint16_t mhz;           /* +0x0de */
	uint16_t country;       /* +0x3d4 */
	uint16_t bt_flag;       /* +0x3d8, 'Y' or 'N' */
	char bt_type[11];       /* +0x404 */
	uint16_t rom_mib;       /* +0x5ea */
	int serial_bad;
};

static uint16_t le16(const uint8_t *p)
{
	return (uint16_t)(p[0] | p[1] << 8);
}

/* Reads UTF-16LE text that ends within n characters; -1 when it is not plain. */
static int text(char *dst, const uint8_t *b, size_t off, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++) {
		uint16_t c = le16(b + off + 2 * i);

		if (c && (c < 0x20 || c > 0x7e))
			break;
		dst[i] = (char)c;
		if (!c)
			return 0;
	}
	dst[0] = '\0';
	return -1;
}

static const char *decode(const struct backend *be, void *state,
			  const uint8_t *b, size_t len, struct unit *u)
{
	const struct board *bd = be->data;
	struct asset *a = state;

	memset(a, 0, sizeof(*a));
	if (len < ASSET_SIZE)
		return "asset record is truncated";
	/* The record has no checksum, so its fixed texts have to match. */
	if (text(a->version, b, 0x000, 5) || text(a->maker, b, 0x032, 28) ||
	    text(a->module, b, 0x098, 15) || strcmp(a->maker, bd->maker) ||
	    strcasecmp(a->module, bd->module) ||
	    (bd->version && strcmp(a->version, bd->version)))
		return "no asset record of this board";

	a->serial_bad = text(a->serial, b, 0x00a, 20);
	text(a->revision, b, 0x0b6, 5);
	text(a->cpu, b, 0x0c0, 15);
	a->mhz = le16(b + 0x0de);
	a->country = le16(b + 0x3d4);
	a->bt_flag = le16(b + 0x3d8);
	if (text(a->bt_type, b, 0x404, 10))
		strcpy(a->bt_type, "?");
	a->rom_mib = le16(b + 0x5ea);

	snprintf(u->variant, sizeof(u->variant), "%s", be->name);
	u->dtb = bd->dtb;
	u->dtb_compat = bd->compat;
	return NULL;
}

/* 1 or 0 when the two Bluetooth fields agree, else -1. */
static int bluetooth(const struct asset *a)
{
	if (a->bt_flag == 'Y' && a->bt_type[0] && a->bt_type[0] != '?')
		return 1;
	if (a->bt_flag == 'N' && !a->bt_type[0])
		return 0;
	return -1;
}

static int print(const struct backend *be, const void *state,
		 const uint8_t *b, size_t len)
{
	const struct board *bd = be->data;
	const struct asset *a = state;

	(void)b;
	(void)len;
	printf("+0x000\tHM version: \"%s\"\n", a->version);
	printf("+0x00a\tserial number: \"%s\"%s\n", a->serial,
	       a->serial_bad ? " (not plain text)" : "");
	printf("+0x032\tmanufacturer: \"%s\"\n", a->maker);
	printf("+0x098\tmodule ID: \"%s\"\n", a->module);
	printf("+0x0b6\tproduct revision: \"%s\"\n", a->revision);
	printf("+0x0c0\tprocessor: \"%s\"\n", a->cpu);
	printf("+0x0de\tprocessor clock: %u MHz\n", a->mhz);
	printf("+0x3d4\tcountry: %u\n", a->country);
	printf("+0x3d8\tBluetooth: '%c' (0x%04x)\n",
	       a->bt_flag < 0x7f && isprint(a->bt_flag) ? a->bt_flag : '.', a->bt_flag);
	/* The h2200 kernel reports a GPIO level instead of this field. */
	if (bd->rfkill)
		printf("+0x404\tBluetooth module: \"%s\"\n", a->bt_type);
	printf("+0x5ea\tflash size: %u MiB\n", a->rom_mib);
	return a->serial_bad != 0;
}

/* A node without a status property is enabled and stays as it is. */
static void enable(struct dt *x, const char *path, int on)
{
	int o = dt_node(x, path);

	if (o < 0)
		return;
	if (on && !fdt_getprop(x->fdt, o, "status", NULL))
		printf("keep  %s enabled\n", path);
	else
		dt_set_str(x, path, "status", on ? "okay" : "disabled");
}

/*
 * The boot loaders of these boards pass the RAM size in ATAGs, which the kernel
 * merges into an appended tree only. A tree that kexecboot loads keeps the size
 * written in it, and that is a placeholder, so take the size in use now.
 */
static void memory(struct dt *x, const char *path)
{
	fdt32_t reg[2 * MAX_BANKS];
	uint32_t base[2];
	char shown[32];
	uint64_t total = 0;
	int o = dt_node(x, path), len, i;

	if (o < 0)
		return;
	if (dt_cells(x, o, "reg", base, 2) != 2) {
		dt_fail(x, "%s reg is not a single bank", path);
		return;
	}
	len = dt_running(x, path, "reg", reg, sizeof(reg));
	if (len < 8 || len % 8 || fdt32_ld(reg) != base[0]) {
		dt_fail(x, "the running device tree has no usable %s reg, "
			"so the RAM size is unknown", path);
		return;
	}
	for (i = 0; i < len / 8; i++) {
		uint32_t size = fdt32_ld(reg + 2 * i + 1);

		if (!size || size & 0xfffff) {
			dt_fail(x, "%s of the running device tree has a bank of 0x%x bytes",
				path, size);
			return;
		}
		total += size;
	}
	snprintf(shown, sizeof(shown), "%u MiB, as running", (unsigned int)(total >> 20));
	dt_set(x, path, "reg", reg, len, shown);
}

static void edit(const struct backend *be, const void *state, struct dt *x)
{
	const struct board *bd = be->data;
	const struct asset *a = state;
	int bt = bluetooth(a);

	if (a->serial[0])
		dt_set_str(x, "/", "serial-number", a->serial);
	else
		dt_note(x, "no usable serial number, serial-number left alone");
	if (bd->memory)
		memory(x, bd->memory);
	if (bd->rfkill) {
		if (bt < 0) {
			dt_note(x, "the Bluetooth fields disagree, its nodes are left alone");
		} else {
			enable(x, bd->rfkill, bt);
			enable(x, bd->bt_uart, bt);
		}
	}
	if (bd->second_bank) {
		if (a->rom_mib == 32 || a->rom_mib == 48)
			enable(x, bd->second_bank, a->rom_mib == 48);
		else
			dt_note(x, "flash size %u MiB is unknown, %s left alone",
				a->rom_mib, bd->second_bank);
	}
}

static const struct board h2200 = {
	.maker = "Hewlett-Packard Company.",
	.module = "hp iPAQ h2200",
	.dtb = "pxa250-hp-ipaq-h2200.dtb",
	.compat = "hp,ipaq-h2200",
};

static const struct board h3800 = {
	.version = "1.1",
	.maker = "Compaq Computer Corporation",
	.module = "iPAQ 3800",
	.dtb = "sa1110-hp-ipaq-h3800.dtb",
	.compat = "hp,ipaq-h3800",
	.memory = "/memory@c0000000",
	.rfkill = "/rfkill-bluetooth",
	.bt_uart = "/soc/memory-controller@a0000010/companion-chip@5,1000000/serial",
};

static const struct board h3900 = {
	.version = "1.1",
	.maker = "Compaq Computer Corporation",
	.module = "iPAQ 3900",
	.dtb = "pxa250-hp-ipaq-h3900.dtb",
	.compat = "hp,ipaq-h3900",
	.memory = "/memory@a0000000",
	.rfkill = "/rfkill-bluetooth",
	.bt_uart = "/soc/serial@40200000",
	.second_bank = "/flash@4000000",
};

static const char *const h2200_compat[] = { "hp,ipaq-h2200", NULL };
static const char *const h3800_compat[] = { "hp,ipaq-h3800", NULL };
static const char *const h3900_compat[] = { "hp,ipaq-h3900", NULL };

/* The driver's own partition table and a device tree one use different names. */
static const struct block_source h2200_sources[] = {
	{ "HTC rescue bootloader", 0x1ec00 }, { "htc-bootloader", 0x1ec00 }, { NULL, 0 }
};

static const struct block_source h3800_sources[] = { { "asset", 0x30000 }, { NULL, 0 } };

/*
 * With 48 MiB of flash the record is at the top of the second bank, which has no
 * partitions, and the partition named asset holds none.
 */
static const struct block_source h3900_sources[] = {
	{ "4000000.flash", 0xff0000 }, { "asset", 0x30000 }, { NULL, 0 }
};

#define ASSET_BACKEND(board) \
const struct backend backend_##board = { \
	.name = #board, \
	.compatible = board##_compat, \
	.sources = board##_sources, \
	.block_size = ASSET_SIZE, \
	.state_size = sizeof(struct asset), \
	.data = &board, \
	.decode = decode, \
	.print = print, \
	.edit = edit, \
}

ASSET_BACKEND(h2200);
ASSET_BACKEND(h3800);
ASSET_BACKEND(h3900);
