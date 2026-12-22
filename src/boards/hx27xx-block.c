// SPDX-License-Identifier: GPL-2.0-only
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "hx27xx-block.h"

/* Magic of the WM2003 SE Eboot settings, which that loader can write over the block. */
#define EBOOT_SETTINGS_MAGIC 0x11232000u

static uint32_t le32(const uint8_t *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Copies zero-padded ASCII; returns -1 when anything but text and padding is there. */
static int copy_text(char *dst, const uint8_t *src, size_t n)
{
	size_t i, end;

	for (end = 0; end < n && src[end]; end++)
		if (src[end] < 0x20 || src[end] > 0x7e)
			goto bad;
	for (i = end; i < n; i++)
		if (src[i])
			goto bad;
	memcpy(dst, src, end);
	dst[end] = '\0';
	return 0;
bad:
	dst[0] = '\0';
	return -1;
}

static const struct {
	const char *token, *dtb, *compat;
	unsigned int ram_mib;
} models[] = {
	{ "hx2750", "pxa270-hp-ipaq-hx2750.dtb", "hp,ipaq-hx2750", 128 },
	{ "hx2755", "pxa270-hp-ipaq-hx2755.dtb", "hp,ipaq-hx2755", 128 },
	{ "hx2790", "pxa270-hp-ipaq-hx2790.dtb", "hp,ipaq-hx2790", 64 },
	{ "hx2790b", "pxa270-hp-ipaq-hx2790b.dtb", "hp,ipaq-hx2790b", 64 },
};

static int pick_model(struct hwconfig *c)
{
	static const char prefix[] = "HP iPAQ hx27";
	const char *t = c->model + sizeof(prefix) - 1;
	size_t i, n, m;

	if (strncasecmp(c->model, prefix, sizeof(prefix) - 1))
		return -1;
	n = strlen(t);
	if (n < 2 || n > 3 || !isdigit((unsigned char)t[0]) ||
	    !isdigit((unsigned char)t[1]) ||
	    (n == 3 && !isalpha((unsigned char)t[2])))
		return -1;
	t -= 4;
	for (i = 0; t[i]; i++)
		c->token[i] = (char)tolower((unsigned char)t[i]);
	c->token[i] = '\0';

	/* A model without a device tree borrows the hx2790 or hx2790b one. */
	m = c->token[i - 1] == 'b' ? 3 : 2;
	for (i = 0; i < sizeof(models) / sizeof(models[0]); i++)
		if (!strcmp(c->token, models[i].token)) {
			m = i;
			c->exact = 1;
		}
	c->dtb = models[m].dtb;
	c->dtb_compat = models[m].compat;
	c->ram_mib = models[m].ram_mib;
	return 0;
}

const char *hwc_decode(const uint8_t *b, size_t len, struct hwconfig *c)
{
	int zero = 1, ones = 1;
	size_t i;

	memset(c, 0, sizeof(*c));
	if (len < HWC_BLOCK_SIZE)
		return "hw-config block is truncated";
	for (i = 0; i < HWC_FIELDS_END; i++) {
		zero &= b[i] == 0x00;
		ones &= b[i] == 0xff;
	}
	if (zero || ones)
		return "hw-config block is blank";
	if (le32(b + 0x2c) == EBOOT_SETTINGS_MAGIC)
		return "hw-config block was overwritten with Eboot settings";

	c->board_rev = b[0x00];
	c->board_id = b[0x01];
	memcpy(c->product_id, b + 0x02, 2);
	memcpy(c->model_id, b + 0x04, 3);
	c->cpu_type = b[0x07];
	c->wlan = b[0x08];
	c->bt = b[0x09];
	c->doc = b[0x0a];
	c->irda = b[0x0b];
	c->bio = b[0x0c];
	c->record = b[0x0d];
	c->channel_mask = (uint16_t)(b[0x10] << 8 | b[0x11]);
	copy_text(c->part, b + 0x12, 12);
	c->panel_sel = (int8_t)b[0x1e];
	c->standby = (int8_t)b[0x20];
	c->serial_bad = copy_text(c->serial, b + 0x40, 16);
	c->country = le32(b + 0x60);
	if (len >= HWC_ASSET_REV + 5)
		copy_text(c->asset_rev, b + HWC_ASSET_REV, 5);
	c->asset_ram = len > HWC_ASSET_RAM ? b[HWC_ASSET_RAM] : -1;

	if (copy_text(c->model, b + 0x50, 16) || pick_model(c))
		return "hw-config model name is not an hx27xx";
	if (!hwc_rated_hz(c->cpu_type))
		return "hw-config CPU type is not 1, 2 or 3, so the CPU rating is unknown";
	return NULL;
}

uint32_t hwc_rated_hz(uint8_t t)
{
	return t == 1 ? 312000000 : t == 2 ? 520000000 : t == 3 ? 624000000 : 0;
}

/* What the vendor's voltage codes 0x14, 0x1b and 0x1f give on the core regulator. */
uint32_t hwc_rated_uv(uint8_t t)
{
	return t == 1 ? 1261308 : t == 2 ? 1445247 : t == 3 ? 1550355 : 0;
}

static void row(const uint8_t *b, size_t off, size_t n, const char *name)
{
	size_t i;

	printf("+0x%02zx", off);
	for (i = 0; i < n; i++)
		printf("%c%02x", i ? ' ' : '\t', b[off + i]);
	printf("\t%s: ", name);
}

static int flag(const uint8_t *b, size_t off, const char *name)
{
	row(b, off, 1, name);
	if (b[off] > 1) {
		printf("undefined value\n");
		return 1;
	}
	puts(b[off] ? "fitted" : "absent");
	return 0;
}

/* Bytes no vendor code interprets; +0x30 reads 1 in every block seen. */
static int unread(const uint8_t *b, size_t len)
{
	static const struct { size_t from, to; } r[] = {
		{ 0x0e, 0x0f }, { 0x1f, 0x1f }, { 0x21, 0x2b }, { 0x2c, 0x2f },
		{ 0x30, 0x30 }, { 0x31, 0x3f }, { 0x64, HWC_BLOCK_SIZE - 1 },
	};
	size_t i, o, odd = 0;

	for (i = 0; i < sizeof(r) / sizeof(r[0]); i++) {
		size_t to = r[i].to < len ? r[i].to : len - 1;
		size_t n = 0, first = 0;

		if (r[i].from >= len)
			break;
		for (o = r[i].from; o <= to; o++)
			if (b[o] && !n++)
				first = o;
		printf("+0x%02zx..+0x%02zx\tunread by any known code: ", r[i].from, to);
		if (r[i].from == 0x30 && b[0x30] == 1)
			puts("01, as in every block seen");
		else if (n)
			printf("%zu non-zero, first +0x%02zx = %02x\n", n, first, b[first]);
		else
			puts("all 00");
		odd += r[i].from == 0x30 ? b[0x30] != 1 : n != 0;
	}
	if (odd)
		puts("note: an unread byte differs from every block seen so far; keep this output");
	return odd != 0;
}

int hwc_print(const uint8_t *b, size_t len, const struct hwconfig *c)
{
	static const char country[][4] = {
		"ABA", "AB0", "AB1", "AB2", "AB5", "ABA", "ABB", "ABC", "ABD", "ABE",
		"ABF", "ABG", "ABJ", "ABU", "ABZ", "AB2", "AB4", "AC8", "ARE", "B16",
		"UUF", "ABA", "ABB", "ABD", "ABE", "ABF", "ABU", "ABZ", "ACB", "ACB",
	};
	int notes = 0, gpio53 = c->board_rev == 0x00 || c->board_rev == 0xff;

	row(b, 0x00, 1, "board revision");
	printf("latch strobe on GPIO%d%s\n", gpio53 ? 53 : 18,
	       gpio53 || c->board_rev == 1 ? "" : " (vendor loaders disagree for this value)");
	notes += !gpio53 && c->board_rev != 1;
	row(b, 0x01, 1, "board ID");
	puts("no known value list");
	row(b, 0x02, 2, "product ID");
	printf("%u%u\n", c->product_id[0], c->product_id[1]);
	row(b, 0x04, 3, "model ID");
	for (int i = 0; i < 3 && c->model_id[i]; i++)
		putchar(isprint(c->model_id[i]) ? c->model_id[i] : '.');
	putchar('\n');
	row(b, 0x07, 1, "CPU type");
	printf("%u MHz part\n", hwc_rated_hz(c->cpu_type) / 1000000);
	notes += flag(b, 0x08, "Wi-Fi");
	notes += flag(b, 0x09, "Bluetooth");
	notes += flag(b, 0x0a, "DiskOnChip");
	notes += flag(b, 0x0b, "IrDA");
	notes += flag(b, 0x0c, "fingerprint sensor");
	row(b, 0x0d, 1, "audio capture");
	puts(c->record ? "supported" : "not supported");

	row(b, 0x10, 2, "Wi-Fi channel mask");
	if (!c->channel_mask || c->channel_mask == 0x7fff || c->channel_mask == 0xffff) {
		puts("invalid, WinCE uses 0x1fff");
	} else {
		printf("channels");
		for (int i = 0; i < 16; i++)
			if (c->channel_mask & 1 << i)
				printf(" %d", i + 1);
		putchar('\n');
	}
	row(b, 0x12, 12, "product number");
	printf("\"%s\"\n", c->part);
	row(b, 0x1e, 1, "panel selector");
	puts(c->panel_sel == 1 ? "MQS" :
	     c->panel_sel == 2 ? "command-mode panel" :
	     c->panel_sel == 3 ? "mode 10" : "not selected here, board straps decide");
	row(b, 0x20, 1, "standby current");
	if (c->standby >= 20 && c->standby <= 40)
		printf("%d uA\n", c->standby * 100);
	else
		puts("out of range, WinCE uses 2500 uA");
	row(b, 0x40, 16, "serial number");
	printf("\"%s\"%s\n", c->serial, c->serial_bad ? " (not plain text)" : "");
	notes += c->serial_bad != 0;
	row(b, 0x50, 16, "model name");
	printf("\"%s\"\n", c->model);
	row(b, 0x60, 4, "country");
	if (c->country >= 0x0a && c->country <= 0x27)
		puts(country[c->country - 0x0a]);
	else
		puts("not in the table, WinCE uses ABA");
	notes += unread(b, len);

	printf("RAM\t\tnot in the block: %u MiB by model name\n", c->ram_mib);
	/* The image sets it, so it says nothing about the unit. */
	printf("asset +0x005e\tproduct revision of the installed image: \"%s\"\n", c->asset_rev);
	if (c->asset_ram < 0) {
		puts("asset +0x148c\tnot read");
	} else {
		printf("asset +0x148c\t%02x: %s\n", c->asset_ram,
		       c->asset_ram == 0x80 ? "128 MiB" :
		       c->asset_ram == 0x40 ? "64 MiB, also the default of every image" :
		       "undefined value");
		if (c->asset_ram == 0x80 && c->ram_mib != 128) {
			puts("note: the asset block says 128 MiB, the model rule 64 MiB; using 64");
			notes++;
		}
	}
	return notes;
}
