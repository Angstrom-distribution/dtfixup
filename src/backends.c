// SPDX-License-Identifier: GPL-2.0-only
#include "backend.h"
#include "boards/boards.h"

const struct backend *const backends[] = {
	&backend_hx27xx,
	NULL
};
