// SPDX-License-Identifier: GPL-2.0-only
#include "check.h"
#include "hx27xx-synthetic.h"
#include "boards/hx27xx-block.h"

static unsigned char b[HWC_READ_SIZE];
static struct hwconfig c;

static const char *dec(void) { return hwc_decode(b, sizeof(b), &c); }

int main(void)
{
	static const char *const bad[] = {
		"HP iPAQ hx2490", "HP iPAQ hx2190b", "HP iPAQ hx27", "HP iPAQ hx279",
		"HP iPAQ hx27900", "HP iPAQ hx2790bb", "HP iPAQ hx27x0", "",
	};
	size_t i;

	/* every field of a block with the texts a real one has */
	synthetic(b, sizeof(b), "HP iPAQ hx2790b");
	b[0x07] = 3;
	b[0x10] = 0x1f;
	memcpy(b + 0x12, "XX000X#ABU", 10);
	memcpy(b + 0x40, "SYNTHETIC1", 10);
	b[0x60] = 0x24;
	b[HWC_ASSET_RAM] = 0x40;
	CHECK(!dec());
	CHECK(c.board_rev == 1 && c.board_id == 3 && c.product_id[0] == 2 && c.product_id[1] == 7);
	CHECK(!memcmp(c.model_id, "M3", 3) && c.cpu_type == 3);
	CHECK(c.wlan == 1 && c.bt == 1 && c.doc == 1 && c.irda == 1 && c.bio == 1 && c.record == 1);
	CHECK(c.channel_mask == 0x1fff && !strcmp(c.part, "XX000X#ABU"));
	CHECK(c.panel_sel == 0 && c.standby == 0x19 && c.country == 0x24);
	CHECK(!strcmp(c.serial, "SYNTHETIC1") && !c.serial_bad);
	CHECK(!strcmp(c.model, "HP iPAQ hx2790b") && !strcmp(c.token, "hx2790b"));
	CHECK(c.exact && c.ram_mib == 64 && c.asset_ram == 0x40);
	CHECK(hwc_print(b, sizeof(b), &c) == 0);

	synthetic(b, sizeof(b), "hp ipaq HX2755");
	CHECK(!dec() && c.exact && c.ram_mib == 128 && !strcmp(c.token, "hx2755"));
	CHECK(!strcmp(c.dtb, "pxa270-hp-ipaq-hx2755.dtb"));
	synthetic(b, sizeof(b), "HP iPAQ hx2795");
	CHECK(!dec() && !c.exact && c.ram_mib == 64 && !strcmp(c.dtb, "pxa270-hp-ipaq-hx2790.dtb"));
	synthetic(b, sizeof(b), "HP iPAQ hx2795b");
	CHECK(!dec() && !c.exact && !strcmp(c.dtb, "pxa270-hp-ipaq-hx2790b.dtb"));
	b[HWC_ASSET_RAM] = 0x80;
	b[0x200] = 0x55;
	b[0x0a] = 9;
	CHECK(!dec() && c.ram_mib == 64 && hwc_print(b, sizeof(b), &c) == 3);
	CHECK(!hwc_decode(b, HWC_BLOCK_SIZE, &c) && c.asset_ram == -1);
	CHECK(hwc_decode(b, HWC_BLOCK_SIZE - 1, &c) != NULL);
	CHECK(hwc_decode(b, HWC_FIELDS_END, &c) != NULL);
	CHECK(hwc_decode(b, 0, &c) != NULL);
	for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		synthetic(b, sizeof(b), bad[i]);
		CHECK(dec() != NULL);
	}
	for (i = 0; i < 256; i++) {
		synthetic(b, sizeof(b), "HP iPAQ hx2750");
		b[7] = (unsigned char)i;
		CHECK((dec() == NULL) == (i >= 1 && i <= 3));
	}
	synthetic(b, sizeof(b), "HP iPAQ hx2750");
	memcpy(b + 0x2c, "\x00\x20\x23\x11", 4);
	CHECK(dec() != NULL);
	synthetic(b, sizeof(b), "HP iPAQ hx2750");
	b[0x40] = 0x07;
	CHECK(!dec() && c.serial_bad && !c.serial[0]);
	memset(b, 0xff, sizeof(b));
	CHECK(dec() != NULL);
	memset(b, 0, sizeof(b));
	CHECK(dec() != NULL);
	return finish("test_hx27xx_block");
}
