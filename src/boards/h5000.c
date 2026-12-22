// SPDX-License-Identifier: GPL-2.0-only
/* iPAQ h51xx, h54xx, h55xx and relatives: the asset partition, see docs/h5000.md. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "boards.h"
#include "common.h"

#define READ_SIZE 0x14a4        /* up to the end of the last field */

struct h5000 {
	char serial[21];        /* +0x0006 */
	char model[16];         /* +0x004e */
	char revision[6];       /* +0x005e */
	uint16_t bt;            /* +0x0220 */
	uint16_t ram_mib;       /* +0x148c */
	uint16_t wlan;          /* +0x148e */
	int serial_bad;
};

/* The names the vendor's boot loader knows; it mixes "HP" and "hp". */
static const char *const models[] = {
	"h5150", "h5155", "h5450", "h5455", "h5550", "h5555", "h5610", "h5615",
	"h5650", "h5655", "h5710", "h5715", "h5750", "h5755",
};

static uint16_t le16(const uint8_t *p)
{
	return (uint16_t)(p[0] | p[1] << 8);
}

/* ASCII of n bytes, ended by a zero or by the field; -1 when it is not plain. */
static int text(char *dst, const uint8_t *b, size_t n)
{
	size_t i;

	for (i = 0; i < n && b[i]; i++)
		if (b[i] < 0x20 || b[i] > 0x7e) {
			dst[0] = '\0';
			return -1;
		}
	memcpy(dst, b, i);
	while (i && dst[i - 1] == ' ')
		i--;
	dst[i] = '\0';
	return 0;
}

static const char *decode(const struct backend *be, void *state,
			  const uint8_t *b, size_t len, struct unit *u)
{
	static const char prefix[] = "hp iPAQ ";
	struct h5000 *h = state;
	size_t i, n = sizeof(models) / sizeof(models[0]);

	(void)be;
	memset(h, 0, sizeof(*h));
	if (len < READ_SIZE)
		return "asset partition is truncated";
	/* There is no checksum, and an unused bank reads as an alias of another. */
	if (text(h->model, b + 0x4e, 15) || strncasecmp(h->model, prefix, sizeof(prefix) - 1))
		return "no h5000 asset record, there is no model name at +0x004e";
	for (i = 0; i < n && strcasecmp(h->model + sizeof(prefix) - 1, models[i]); i++)
		;
	if (i == n)
		return "the asset record is of another model";
	h->serial_bad = text(h->serial, b + 0x06, 20);
	text(h->revision, b + 0x5e, 5);
	h->bt = le16(b + 0x220);
	h->ram_mib = le16(b + 0x148c);
	h->wlan = le16(b + 0x148e);

	snprintf(u->variant, sizeof(u->variant), "%s", models[i]);
	u->dtb = "pxa250-hp-ipaq-h5000.dtb";
	u->dtb_compat = "hp,ipaq-h5000";
	return NULL;
}

static int print(const struct backend *be, const void *state,
		 const uint8_t *b, size_t len)
{
	const struct h5000 *h = state;
	char s[32];

	(void)be;
	(void)len;
	printf("+0x0006\tserial number: \"%s\"%s\n", h->serial,
	       h->serial_bad ? " (not plain text)" : "");
	text(s, b + 0x1a, 30);
	printf("+0x001a\tmanufacturer: \"%s\"\n", s);
	printf("+0x0038\tproduct ID: %u\n", le16(b + 0x38));
	printf("+0x004e\tmodel name: \"%s\"\n", h->model);
	printf("+0x005e\tproduct revision: \"%s\"\n", h->revision);
	text(s, b + 0x7e, 20);
	printf("+0x007e\tdisplay ID: \"%s\"\n", s);
	printf("+0x021c\tcountry: %u\n", le16(b + 0x21c));
	printf("+0x0220\tBluetooth fitted: %u\n", h->bt);
	printf("+0x148c\tRAM size: %u MiB\n", h->ram_mib);
	printf("+0x148e\tWi-Fi fitted: %u\n", h->wlan);
	return h->serial_bad != 0;
}

static void edit(const struct backend *be, const void *state, struct dt *x)
{
	const struct h5000 *h = state;
	unsigned int mib;

	(void)be;
	board_model(x, h->model);
	if (h->revision[0])
		dt_set_str(x, "/", "hp,product-revision", h->revision);
	board_serial(x, h->serial);
	mib = board_memory(x, "/memory@a0000000");
	if (mib && mib != h->ram_mib)
		dt_note(x, "the record says %u MiB of RAM, %u MiB are in use",
			h->ram_mib, mib);
}

static const char *const compatible[] = { "hp,ipaq-h5000", NULL };

static const struct block_source sources[] = { { "asset", 0 }, { NULL, 0 } };

const struct backend backend_h5000 = {
	.name = "h5000",
	.compatible = compatible,
	.sources = sources,
	.block_size = READ_SIZE,
	.state_size = sizeof(struct h5000),
	.decode = decode,
	.print = print,
	.edit = edit,
};
