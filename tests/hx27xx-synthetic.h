/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef HX27XX_SYNTHETIC_H
#define HX27XX_SYNTHETIC_H
#include <string.h>

/*
 * Made-up block, not read from any unit: grade 2, every part fitted, no serial
 * number. Tests change single bytes from here.
 */
static void synthetic(unsigned char *b, size_t n, const char *model)
{
	static const unsigned char head[] = {
		0x01, 0x03, 0x02, 0x07, 'M', '3', 0x00, 0x02,
		0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x07, 0xff,
	};

	memset(b, 0, n);
	memcpy(b, head, sizeof(head));
	b[0x20] = 0x19;
	b[0x30] = 0x01;
	memcpy(b + 0x50, model, strnlen(model, 16));
}
#endif
