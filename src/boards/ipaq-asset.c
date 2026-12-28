// SPDX-License-Identifier: GPL-2.0-only
/*
 * iPAQ h2200, h3800, h3900, hx4700 and hw6515: the asset record, see
 * docs/ipaq-asset.md.
 */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <libfdt.h>
#include "boards.h"
#include "common.h"

#define ASSET_SIZE 0x13f0       /* what the vendor's readers fetch */

struct board {
	/* Text that marks a record; version may be NULL. */
	const char *version, *maker, *module;
	/*
	 * The later layout: module is the start of a model name, the record
	 * names no maker, and it has the radio addresses.
	 */
	int later;
	const char *dtb, *compat;
	/* Nodes the record decides about, NULL where it does not. */
	const char *memory, *rfkill, *bt_uart, *second_bank;
	const char *wifi;       /* compatible of the Wi-Fi node, NULL without Wi-Fi */
};

struct asset {
	char version[6];        /* +0x000 */
	char serial[21];        /* +0x00a */
	char maker[30];         /* +0x032, not in the later layout */
	char module[16];        /* +0x098 */
	char revision[6];       /* +0x0b6 */
	char cpu[16];           /* +0x0c0 */
	uint16_t mhz;           /* +0x0de */
	uint16_t country;       /* +0x3d4 */
	uint16_t bt_flag;       /* +0x3d8, 'Y' or 'N' */
	char bt_type[11];       /* +0x404 */
	uint16_t rom_mib;       /* +0x5ea */
	uint8_t wifi_addr[ADDR_LEN];    /* +0x460, most significant byte first */
	uint8_t bt_addr[ADDR_LEN];      /* +0x49c, the same */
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

/* As text(), for a field that may be full. dst holds n + 1 bytes. */
static int field(char *dst, const uint8_t *b, size_t off, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++) {
		uint16_t c = le16(b + off + 2 * i);

		if (!c)
			break;
		if (c < 0x20 || c > 0x7e) {
			dst[0] = '\0';
			return -1;
		}
		dst[i] = (char)c;
	}
	dst[i] = '\0';
	return 0;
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
	/* A name of 15 characters fills the field and has no zero at the end. */
	if (field(a->module, b, 0x098, 15) ||
	    (bd->later ? strncasecmp(a->module, bd->module, strlen(bd->module)) :
			 strcasecmp(a->module, bd->module)))
		return "no asset record of this board, the text at +0x098 differs";
	if (!bd->later &&
	    (text(a->version, b, 0x000, 5) || text(a->maker, b, 0x032, 28) ||
	     strcmp(a->maker, bd->maker) ||
	     (bd->version && strcmp(a->version, bd->version))))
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
	memcpy(a->wifi_addr, b + 0x460, ADDR_LEN);
	memcpy(a->bt_addr, b + 0x49c, ADDR_LEN);

	if (bd->later)
		snprintf(u->variant, sizeof(u->variant), "%s", a->module + strlen("hp iPAQ "));
	else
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

/* A field of n characters; one that fills it has no zero at the end. */
static void print_text(const uint8_t *b, size_t off, size_t n, const char *name)
{
	size_t i;

	printf("+0x%03zx\t%s: \"", off, name);
	for (i = 0; i < n; i++) {
		uint16_t c = le16(b + off + 2 * i);

		if (!c)
			break;
		putchar(c < 0x7f && isprint(c) ? c : '.');
	}
	puts("\"");
}

static void print_addr(const uint8_t *a, size_t off, const char *name)
{
	char s[ADDR_TEXT];

	board_addr_text(s, a);
	printf("+0x%03zx\t%s: %s%s\n", off, name, s, board_addr_valid(a) ? "" : " (unusable)");
}

/* The fields the vendor library of the hx4700 and hw6515 reads. */
static void print_later(const struct board *bd, const struct asset *a, const uint8_t *b)
{
	printf("+0x00a\tserial number: \"%s\"%s\n", a->serial,
	       a->serial_bad ? " (not plain text)" : "");
	printf("+0x098\tmodel name: \"%s\"\n", a->module);
	printf("+0x0b6\tproduct revision: \"%s\"\n", a->revision);
	print_text(b, 0x0ec, 19, "display manufacturer");
	printf("+0x3d4\tcountry: 0x%x\n", a->country);
	print_text(b, 0x418, 1, "display ID");
	if (bd->wifi) {
		print_text(b, 0x42c, 8, "Wi-Fi firmware version");
		print_text(b, 0x43c, 10, "Wi-Fi manufacturer");
		print_text(b, 0x450, 8, "Wi-Fi module release date");
		print_addr(a->wifi_addr, 0x460, "Wi-Fi address");
	}
	print_text(b, 0x468, 8, "Bluetooth firmware version");
	print_text(b, 0x478, 10, "Bluetooth stack manufacturer");
	print_text(b, 0x48c, 8, "Bluetooth module release date");
	print_addr(a->bt_addr, 0x49c, "Bluetooth address");
	print_text(b, 0x500, 32, "no known meaning");
}

static int print(const struct backend *be, const void *state,
		 const uint8_t *b, size_t len)
{
	const struct board *bd = be->data;
	const struct asset *a = state;

	(void)len;
	if (bd->later) {
		print_later(bd, a, b);
		return a->serial_bad != 0;
	}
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

static void edit(const struct backend *be, const void *state, struct dt *x)
{
	const struct board *bd = be->data;
	const struct asset *a = state;
	int bt = bluetooth(a);

	/* The older records name the family only, which the tree already does. */
	if (bd->later)
		board_model(x, a->module);
	else
		dt_set_str(x, "/", "hp,module-id", a->module);
	if (a->revision[0])
		dt_set_str(x, "/", "hp,product-revision", a->revision);
	board_serial(x, a->serial);
	if (bd->memory)
		board_memory(x, bd->memory);
	if (bd->wifi)
		board_wifi_addr(x, bd->wifi, a->wifi_addr);
	if (bd->later)
		board_bt_addr(x, a->bt_addr);
	if (bd->rfkill) {
		if (bt < 0) {
			dt_note(x, "the Bluetooth fields disagree, its nodes are left alone");
		} else {
			board_enable(x, bd->rfkill, bt);
			board_enable(x, bd->bt_uart, bt);
		}
	}
	if (bd->second_bank) {
		if (a->rom_mib == 32 || a->rom_mib == 48)
			board_enable(x, bd->second_bank, a->rom_mib == 48);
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

static const struct board hx4700 = {
	.module = "hp iPAQ hx47",
	.later = 1,
	.dtb = "pxa270-hp-ipaq-hx4700.dtb",
	.compat = "hp,ipaq-hx4700",
	.memory = "/memory@a0000000",
	.wifi = "ti,acx100",
};

/* Also the hw6510; the vendor kernel compares the same 12 characters. */
static const struct board hw6515 = {
	.module = "hp iPAQ hw65",
	.later = 1,
	.dtb = "pxa270-hp-ipaq-hw6515.dtb",
	.compat = "hp,ipaq-hw6515",
	.memory = "/memory@a0000000",
};

static const char *const h2200_compat[] = { "hp,ipaq-h2200", NULL };
static const char *const h3800_compat[] = { "hp,ipaq-h3800", NULL };
static const char *const h3900_compat[] = { "hp,ipaq-h3900", NULL };
static const char *const hx4700_compat[] = { "hp,ipaq-hx4700", NULL };
static const char *const hw6515_compat[] = { "hp,ipaq-hw6515", NULL };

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

/* These partitions start with the record. */
static const struct block_source hx4700_sources[] = { { "asset", 0 }, { NULL, 0 } };
static const struct block_source hw6515_sources[] = { { "asset", 0 }, { NULL, 0 } };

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
ASSET_BACKEND(hx4700);
ASSET_BACKEND(hw6515);
