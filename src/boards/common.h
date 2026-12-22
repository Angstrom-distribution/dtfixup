/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef BOARD_COMMON_H
#define BOARD_COMMON_H
#include <stdint.h>
#include "dt.h"

/* Edits that several backends make. They use the dt_ helpers and their errors. */

/* A node without a status property is enabled and stays as it is. */
void board_enable(struct dt *x, const char *path, int on);

/*
 * Copies the RAM banks in use now from the running device tree. Returns the
 * total size in MiB, or 0 after a failure.
 */
unsigned int board_memory(struct dt *x, const char *path);

/* Sets the root model, unless it only differs in case. */
void board_model(struct dt *x, const char *model);
/* Sets the root serial-number; an empty one is a note. */
void board_serial(struct dt *x, const char *serial);

#define ADDR_LEN 6
#define ADDR_TEXT 18

/* A usable unicast address: not blank, erased or multicast. Any byte order in
 * the block has to be turned into most significant byte first before. */
int board_addr_valid(const uint8_t *a);
void board_addr_text(char out[ADDR_TEXT], const uint8_t *a);

/*
 * Set local-mac-address on the node with the compatible wifi, and
 * local-bd-address on the one node named bluetooth. Both take the address with
 * the most significant byte first. An unusable address, or a tree without the
 * node, is a note and changes nothing.
 */
void board_wifi_addr(struct dt *x, const char *wifi, const uint8_t *a);
void board_bt_addr(struct dt *x, const uint8_t *a);
#endif
