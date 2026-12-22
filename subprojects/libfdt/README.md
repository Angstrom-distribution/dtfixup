# libfdt

Part of libfdt from the device tree compiler, https://git.kernel.org/pub/scm/utils/dtc/dtc.git, version v1.7.2-69-g53373d135579, as carried in `scripts/dtc/libfdt` of the Linux kernel. The source files are unmodified; only `meson.build` and this file were added. The parts dtfixup does not use were left out.

The files are licensed under GPL-2.0-or-later or BSD-2-Clause, at your choice. The first text is in `LICENSE` at the top of this repository, the second in `BSD-2-Clause.txt`.

dtfixup uses the system's libfdt when there is one and this copy otherwise.
