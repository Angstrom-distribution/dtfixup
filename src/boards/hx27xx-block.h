/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef HX27XX_BLOCK_H
#define HX27XX_BLOCK_H
#include <stddef.h>
#include <stdint.h>

/* The hw-config partition starts at flash 0x30000: the block, then the asset block. */
#define HWC_FIELDS_END 0x64
#define HWC_BLOCK_SIZE 0x10000
#define HWC_ASSET_REV  0x1005e
#define HWC_ASSET_RAM  0x1148c
#define HWC_READ_SIZE  (HWC_ASSET_RAM + 1)

struct hwconfig {
	uint8_t board_rev;      /* +0x00 */
	uint8_t board_id;       /* +0x01 */
	uint8_t product_id[2];  /* +0x02 */
	uint8_t model_id[3];    /* +0x04 */
	uint8_t cpu_type;       /* +0x07 */
	uint8_t wlan;           /* +0x08 */
	uint8_t bt;             /* +0x09 */
	uint8_t doc;            /* +0x0a */
	uint8_t irda;           /* +0x0b */
	uint8_t bio;            /* +0x0c */
	uint8_t record;         /* +0x0d */
	uint16_t channel_mask;  /* +0x10, big-endian */
	char part[13];          /* +0x12..+0x1d */
	int8_t panel_sel;       /* +0x1e */
	int8_t standby;         /* +0x20 */
	char serial[17];        /* +0x40..+0x4f, empty if not plain text */
	int serial_bad;
	char model[17];         /* +0x50..+0x5f, as stored */
	uint32_t country;       /* +0x60, little-endian */
	char asset_rev[6];      /* asset +0x005e, empty when not read */
	int asset_ram;          /* asset +0x148c, -1 when not read */

	char token[8];          /* lower-case model token, e.g. "hx2790b" */
	const char *dtb;        /* base device tree */
	const char *dtb_compat; /* compatible the base must carry */
	int exact;              /* the model has a compatible of its own */
	unsigned int ram_mib;   /* from the model name; the block has no RAM size */
};

/* Returns NULL on success, else the reason the block is rejected. */
const char *hwc_decode(const uint8_t *b, size_t len, struct hwconfig *c);

/* Prints every field with its raw bytes; returns the number of notes. */
int hwc_print(const uint8_t *b, size_t len, const struct hwconfig *c);

/* Rated CPU clock in Hz and core voltage in uV of CPU type 1..3, 0 otherwise. */
uint32_t hwc_rated_hz(uint8_t cpu_type);
uint32_t hwc_rated_uv(uint8_t cpu_type);

#endif
