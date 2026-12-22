// SPDX-License-Identifier: GPL-2.0-only
#include "backend.h"
#include "boards/boards.h"

const struct backend *const backends[] = {
	&backend_hx27xx,
	&backend_h2200,
	&backend_h3800,
	&backend_h3900,
	&backend_h5000,
	&backend_hx4700,
	&backend_hw6515,
	NULL
};
