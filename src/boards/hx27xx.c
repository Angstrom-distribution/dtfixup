// SPDX-License-Identifier: GPL-2.0-only
/* HP iPAQ hx27xx: the hw-config block, see docs/hx27xx.md. */
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libfdt.h>
#include "boards.h"
#include "common.h"
#include "hx27xx-block.h"

#define CPU     "/cpus/cpu@0"
#define LATCH   "/soc/pinctrl@40e00054/latch-pins"
#define SSP3    "/soc/spi@41900000"
#define VCORE_MAX_UV 1705000    /* PXA270 core supply limit used by the DTS */

struct hx27xx_opts {
	int have_straps;
	uint32_t straps;        /* GPLR1 & 0xfc000000 as Eboot samples it */
	int allow_gpio53;       /* the user confirmed the GPIO53 latch strobe */
};

struct hx27xx {
	struct hwconfig c;
	struct hx27xx_opts opt;
};

static void status(struct dt *x, const char *path, uint8_t v, const char *name)
{
	if (v > 1)
		dt_note(x, "%s value 0x%02x is undefined, %s left alone", name, v, path);
	else
		dt_set_str(x, path, "status", v ? "okay" : "disabled");
}

/* The IDs that WinCE only prints, in the form it prints them. */
static void ids(struct dt *x, const struct hwconfig *c)
{
	char product[8], model[4] = "";
	size_t i;

	dt_set_u32(x, "/", "hp,board-id", c->board_id);
	snprintf(product, sizeof(product), "%u%u", c->product_id[0], c->product_id[1]);
	dt_set_str(x, "/", "hp,product-id", product);

	memcpy(model, c->model_id, 3);
	for (i = 0; model[i]; i++)
		if (model[i] < 0x20 || model[i] > 0x7e) {
			dt_note(x, "model ID is not text, hp,model-id left out");
			return;
		}
	if (model[0])
		dt_set_str(x, "/", "hp,model-id", model);
}

static void identity(struct dt *x, const struct hwconfig *c)
{
	static const char soc[] = "marvell,pxa270";
	char compat[64], shown[64];
	int n;

	dt_set_str(x, "/", "model", c->model);
	if (c->exact) {
		n = snprintf(compat, sizeof(compat), "hp,ipaq-%s", c->token) + 1;
		memcpy(compat + n, soc, sizeof(soc));
		snprintf(shown, sizeof(shown), "hp,ipaq-%s, %s", c->token, soc);
		dt_set(x, "/", "compatible", compat, n + (int)sizeof(soc), shown);
	} else {
		dt_note(x, "%s has no compatible of its own, keeping %s", c->token, c->dtb_compat);
	}
	ids(x, c);
	board_serial(x, c->serial);
	if (c->part[0])
		dt_set_str(x, "/", "hp,product-number", c->part);
}

static void memory(struct dt *x, const struct hwconfig *c)
{
	const char *path = "/memory@a0000000";
	int o = dt_node(x, path);
	uint32_t v[2];
	fdt32_t be[2];
	char shown[32];

	if (o < 0)
		return;
	if (dt_cells(x, o, "reg", v, 2) != 2 || v[0] != 0xa0000000) {
		dt_fail(x, "%s reg is not one bank at 0xa0000000", path);
		return;
	}
	be[0] = cpu_to_fdt32(v[0]);
	be[1] = cpu_to_fdt32(c->ram_mib << 20);
	snprintf(shown, sizeof(shown), "0xa0000000, %u MiB", c->ram_mib);
	dt_set(x, path, "reg", be, sizeof(be), shown);
}

static void strobe(struct dt *x, const struct hwconfig *c, const struct hx27xx_opts *opt)
{
	int gpio53 = c->board_rev == 0x00 || c->board_rev == 0xff;
	int o = dt_node(x, "/spi"), i;
	uint32_t v[3];
	fdt32_t be[3];
	char shown[32];

	if (o < 0)
		return;
	if (gpio53 && !opt->allow_gpio53) {
		dt_fail(x, "board revision 0x%02x puts the latch strobe on GPIO53; if that is "
		     "wrong the panel and card slots lose power. Confirm with "
		     "--allow-gpio53-strobe", c->board_rev);
		return;
	}
	if (dt_cells(x, o, "cs-gpios", v, 3) != 3) {
		dt_fail(x, "/spi cs-gpios is not a single GPIO");
		return;
	}
	v[1] = gpio53 ? 53 : 18;
	for (i = 0; i < 3; i++)
		be[i] = cpu_to_fdt32(v[i]);
	snprintf(shown, sizeof(shown), "GPIO%u", v[1]);
	dt_set(x, "/spi", "cs-gpios", be, sizeof(be), shown);
	if (gpio53) {
		dt_set(x, LATCH "/latch-out-pins", "groups", "P53\0P52\0P88", 12, "P53, P52, P88");
		dt_set(x, LATCH "/latch-sense-pins", "groups", "P18", 4, "P18");
	} else {
		dt_set(x, LATCH "/latch-out-pins", "groups", "P18\0P52\0P88", 12, "P18, P52, P88");
		dt_set(x, LATCH "/latch-sense-pins", "groups", "P53", 4, "P53");
	}
}

/*
 * Leaves no operating point enabled that exceeds the rating of the fitted CPU.
 * The device tree offers 416 MHz to every grade, but the vendor code never runs
 * a type 1 part above 312 MHz, so rows above the rating lose this grade's bit.
 */
static void rating(struct dt *x, uint8_t type)
{
	uint32_t max_hz = hwc_rated_hz(type), max_uv = hwc_rated_uv(type);
	uint32_t bit = UINT32_C(1) << type, v[3], supply, hw;
	int table, reg, o, enabled = 0;
	char path[128], shown[16];

	reg = dt_by_phandle(x, CPU, "cpu-supply");
	if (reg < 0)
		return;
	if (dt_cells(x, reg, "regulator-max-microvolt", &supply, 1) != 1 || supply > VCORE_MAX_UV) {
		dt_fail(x, "core regulator limit is missing or above %u uV", VCORE_MAX_UV);
		return;
	}
	table = dt_by_phandle(x, CPU, "operating-points-v2");
	if (table < 0)
		return;
	fdt_for_each_subnode(o, x->fdt, table) {
		const char *name = fdt_get_name(x->fdt, o, NULL);
		uint64_t hz;

		if (dt_cells(x, o, "opp-hz", v, 2) != 2 ||
		    dt_cells(x, o, "opp-supported-hw", &hw, 1) != 1) {
			dt_fail(x, "%s has no usable opp-hz or opp-supported-hw", name);
			return;
		}
		if (!(hw & bit))
			continue;
		hz = (uint64_t)v[0] << 32 | v[1];
		if (hz > max_hz) {
			fdt32_t be = cpu_to_fdt32(hw & ~bit);
			int rc = fdt_get_path(x->fdt, o, path, sizeof(path));

			if (rc) {
				dt_fail(x, "cannot name %s: %s", name, fdt_strerror(rc));
				return;
			}
			/* Same length, so the node offsets of this walk stay valid. */
			snprintf(shown, sizeof(shown), "0x%x", hw & ~bit);
			dt_set(x, path, "opp-supported-hw", &be, sizeof(be), shown);
			if (x->failed)
				return;
			continue;
		}
		/*
		 * Target, minimum, maximum. The kernel driver skips a row without
		 * all three and asks the regulator for minimum to maximum, so the
		 * minimum is the voltage the CPU gets.
		 */
		if (dt_cells(x, o, "opp-microvolt", v, 3) != 3 || v[1] > v[0] || v[0] > v[2]) {
			dt_fail(x, "%s has no usable opp-microvolt", name);
			return;
		}
		/* The target is the highest of the two, so this covers the minimum. */
		if (v[0] > max_uv) {
			dt_fail(x, "%s asks for %u uV, above the %u uV of a type %u CPU",
			     name, v[0], max_uv, type);
			return;
		}
		if (v[2] > supply) {
			dt_fail(x, "%s allows %u uV, above the regulator limit", name, v[2]);
			return;
		}
		enabled++;
	}
	if (!enabled)
		dt_fail(x, "no operating point is left for a type %u CPU", type);
	else
		printf("check %d operating points, none above %u MHz or %u uV\n",
		       enabled, max_hz / 1000000, max_uv);
}

static void check_straps(struct dt *x, const struct hwconfig *c, uint32_t s)
{
	static const uint8_t type[4] = { 1, 0, 2, 3 };
	unsigned int sku = s >> 26 & 3;

	/* Eboot treats an all-zero sample as a failed read. */
	if (!s || s & 0x03ffffff) {
		dt_fail(x, "0x%08x is not a strap word", s);
		return;
	}
	if (sku == 1)
		sku = s >> 30;
	if (type[sku] != c->cpu_type) {
		dt_fail(x, "the straps and hw-config disagree on the CPU type (%u and %u)",
		     type[sku], c->cpu_type);
		return;
	}
	if (c->wlan != !(s >> 29 & 1))
		dt_note(x, "the straps and hw-config disagree on Wi-Fi, using hw-config");
	if (c->bio != !(s >> 28 & 1))
		dt_note(x, "the straps and hw-config disagree on the fingerprint sensor, using hw-config");
}

static void panel(struct dt *x, const struct hwconfig *c, const struct hx27xx_opts *opt)
{
	static const struct { const char *name; uint32_t mqs, mqsr; } t[] = {
		{ "hfront-porch", 18, 6 }, { "hback-porch", 42, 21 }, { "hsync-len", 20, 8 },
		{ "vfront-porch", 4, 2 }, { "vback-porch", 3, 2 }, { "vsync-len", 4, 3 },
	};
	int mqsr, o;
	uint32_t ph;
	size_t i;

	if (opt->have_straps) {
		mqsr = (opt->straps & 0x0c000000) == 0x04000000;
	} else if (c->panel_sel == 1) {
		mqsr = 0;
	} else if (c->panel_sel == 2 || c->panel_sel == 3) {
		dt_note(x, "panel selector %d has no device tree description, panel left alone",
		     c->panel_sel);
		return;
	} else {
		dt_note(x, "hw-config does not identify the panel, keeping the one in %s "
		     "(--straps settles it)", c->dtb);
		return;
	}
	printf("panel %s\n", mqsr ? "MQSR" : "MQS");
	for (i = 0; i < sizeof(t) / sizeof(t[0]); i++)
		dt_set_u32(x, "/panel/panel-timing", t[i].name, mqsr ? t[i].mqsr : t[i].mqs);
	dt_set_u32(x, "/backlight", "post-pwm-on-delay-ms", mqsr ? 145 : 95);
	if (!mqsr) {
		dt_del(x, "/panel", "enable-gpios");
		return;
	}
	o = dt_node(x, "/spi/gpio@0");
	if (o < 0)
		return;
	ph = fdt_get_phandle(x->fdt, o);
	if (!ph || ph == UINT32_MAX) {
		dt_fail(x, "the latch has no phandle");
		return;
	}
	{
		fdt32_t be[3] = { cpu_to_fdt32(ph), cpu_to_fdt32(12), 0 };

		dt_set(x, "/panel", "enable-gpios", be, sizeof(be), "latch output 12");
	}
}

static int parse_u32(const char *s, uint32_t *v)
{
	char *end;
	unsigned long long n;

	/* klibc takes a bare "0x" for zero. */
	if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X') && !isxdigit((unsigned char)s[2]))
		return -1;
	errno = 0;
	n = strtoull(s, &end, 16);
	if (errno || end == s || *end || *s == '-' || n > UINT32_MAX)
		return -1;
	*v = (uint32_t)n;
	return 0;
}

static int set_option(void *state, const char *name, const char *value)
{
	struct hx27xx *h = state;

	if (!strcmp(name, "--allow-gpio53-strobe")) {
		h->opt.allow_gpio53 = 1;
		return 0;
	}
	h->opt.have_straps = 1;
	return parse_u32(value, &h->opt.straps);
}

static const char *decode(const struct backend *be, void *state,
			  const uint8_t *b, size_t len, struct unit *u)
{
	struct hx27xx *h = state;
	const char *err = hwc_decode(b, len, &h->c);

	(void)be;
	if (err)
		return err;
	snprintf(u->variant, sizeof(u->variant), "%s", h->c.token);
	u->dtb = h->c.dtb;
	u->dtb_compat = h->c.dtb_compat;
	return NULL;
}

static int print(const struct backend *be, const void *state,
		 const uint8_t *b, size_t len)
{
	const struct hx27xx *h = state;

	(void)be;
	return hwc_print(b, len, &h->c);
}

static void edit(const struct backend *be, const void *state, struct dt *x)
{
	const struct hx27xx *h = state;
	const struct hwconfig *c = &h->c;

	(void)be;
	if (h->opt.have_straps)
		check_straps(x, c, h->opt.straps);
	identity(x, c);
	memory(x, c);
	dt_set_u32(x, CPU, "marvell,speed-grade", c->cpu_type);
	rating(x, c->cpu_type);
	strobe(x, c, &h->opt);
	status(x, "/pcmcia/socket@1", c->wlan, "Wi-Fi");
	status(x, "/soc/serial@40200000", c->bt, "Bluetooth");
	status(x, "/flash@8000000", c->doc, "DiskOnChip");
	status(x, "/soc/irda@40800000", c->irda, "IrDA");
	if (!x->failed && !dt_has_node(x, SSP3 "/fingerprint@0"))
		dt_note(x, "this device tree has no fingerprint sensor node, %s left alone", SSP3);
	else
		status(x, SSP3, c->bio, "fingerprint");
	if (c->record)
		dt_del(x, "/sound/simple-audio-card,cpu", "playback-only");
	else
		dt_set(x, "/sound/simple-audio-card,cpu", "playback-only", "", 0, "(present)");
	panel(x, c, &h->opt);
}

static const char *const compatible[] = {
	"hp,ipaq-hx2750", "hp,ipaq-hx2755", "hp,ipaq-hx2790", "hp,ipaq-hx2790b", NULL
};

static const struct block_source sources[] = { { "hw-config", 0 }, { NULL, 0 } };

static const struct backend_option options[] = {
	{ "--straps", "WORD", "board strap word in hex" },
	{ "--allow-gpio53-strobe", NULL, "accept a latch strobe on GPIO53" },
	{ NULL, NULL, NULL }
};

const struct backend backend_hx27xx = {
	.name = "hx27xx",
	.compatible = compatible,
	.sources = sources,
	.block_size = HWC_READ_SIZE,
	.state_size = sizeof(struct hx27xx),
	.options = options,
	.set_option = set_option,
	.decode = decode,
	.print = print,
	.edit = edit,
};
