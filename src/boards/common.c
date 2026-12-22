// SPDX-License-Identifier: GPL-2.0-only
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <libfdt.h>
#include "common.h"

#define MAX_BANKS 8

void board_enable(struct dt *x, const char *path, int on)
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
unsigned int board_memory(struct dt *x, const char *path)
{
	fdt32_t reg[2 * MAX_BANKS];
	uint32_t base[2];
	char shown[32];
	uint64_t total = 0;
	int o = dt_node(x, path), len, i;

	if (o < 0)
		return 0;
	if (dt_cells(x, o, "reg", base, 2) != 2) {
		dt_fail(x, "%s reg is not a single bank", path);
		return 0;
	}
	len = dt_running(x, path, "reg", reg, sizeof(reg));
	if (len < 8 || len % 8 || fdt32_ld(reg) != base[0]) {
		dt_fail(x, "the running device tree has no usable %s reg, "
			"so the RAM size is unknown", path);
		return 0;
	}
	for (i = 0; i < len / 8; i++) {
		uint32_t size = fdt32_ld(reg + 2 * i + 1);

		if (!size || size & 0xfffff) {
			dt_fail(x, "%s of the running device tree has a bank of 0x%x bytes",
				path, size);
			return 0;
		}
		total += size;
	}
	snprintf(shown, sizeof(shown), "%u MiB, as running", (unsigned int)(total >> 20));
	dt_set(x, path, "reg", reg, len, shown);
	return x->failed ? 0 : (unsigned int)(total >> 20);
}

void board_model(struct dt *x, const char *model)
{
	int o = dt_node(x, "/"), len;
	const char *old;

	if (o < 0)
		return;
	old = fdt_getprop(x->fdt, o, "model", &len);
	if (old && len > 0 && !old[len - 1] && !strcasecmp(old, model))
		printf("keep  / model = %s\n", old);
	else
		dt_set_str(x, "/", "model", model);
}

void board_serial(struct dt *x, const char *serial)
{
	if (serial[0])
		dt_set_str(x, "/", "serial-number", serial);
	else
		dt_note(x, "no usable serial number, serial-number left alone");
}

int board_addr_valid(const uint8_t *a)
{
	static const uint8_t zero[ADDR_LEN];

	/* The multicast bit is also set in an address of all ones. */
	return !(a[0] & 1) && memcmp(a, zero, ADDR_LEN);
}

void board_addr_text(char out[ADDR_TEXT], const uint8_t *a)
{
	snprintf(out, ADDR_TEXT, "%02x:%02x:%02x:%02x:%02x:%02x",
		 a[0], a[1], a[2], a[3], a[4], a[5]);
}

/* The binding of Bluetooth controllers fixes the node name, not its place. */
static int is_bluetooth(const void *fdt, int o)
{
	const char *name = fdt_get_name(fdt, o, NULL);

	return name && !strncmp(name, "bluetooth", 9) && (!name[9] || name[9] == '@');
}

/* Path of the only node that matches; compat NULL looks for a Bluetooth node. */
static int find_only(struct dt *x, const char *compat, char *path, int n)
{
	int o, found = -1;

	for (o = 0; o >= 0; o = fdt_next_node(x->fdt, o, NULL)) {
		if (compat ? fdt_node_check_compatible(x->fdt, o, compat) != 0 :
			     !is_bluetooth(x->fdt, o))
			continue;
		if (found >= 0)
			return -1;
		found = o;
	}
	return found < 0 || fdt_get_path(x->fdt, found, path, n) ? -1 : 0;
}

static void set_addr(struct dt *x, const char *what, const char *compat,
		     const char *prop, const uint8_t *a, const uint8_t *val)
{
	char path[256], shown[ADDR_TEXT];

	if (x->failed)
		return;
	if (!board_addr_valid(a)) {
		dt_note(x, "no usable %s address, %s left out", what, prop);
		return;
	}
	if (find_only(x, compat, path, sizeof(path))) {
		dt_note(x, "the device tree has no single %s node, %s left out", what, prop);
		return;
	}
	board_addr_text(shown, a);
	dt_set(x, path, prop, val, ADDR_LEN, shown);
}

void board_wifi_addr(struct dt *x, const char *wifi, const uint8_t *a)
{
	set_addr(x, "Wi-Fi", wifi, "local-mac-address", a, a);
}

void board_bt_addr(struct dt *x, const uint8_t *a)
{
	uint8_t lsb[ADDR_LEN];
	int i;

	for (i = 0; i < ADDR_LEN; i++)
		lsb[i] = a[ADDR_LEN - 1 - i];
	set_addr(x, "Bluetooth", NULL, "local-bd-address", a, lsb);
}
