# SPDX-License-Identifier: GPL-2.0-or-later OR BSD-2-Clause
project('libfdt', 'c', version : '1.7.2',
  license : 'GPL-2.0-or-later OR BSD-2-Clause',
  meson_version : '>= 0.63.0',
  default_options : ['c_std=gnu11', 'warning_level=0', 'werror=false'])

libfdt_inc = include_directories('.')
libfdt_lib = static_library('fdt',
  'fdt.c', 'fdt_addresses.c', 'fdt_ro.c', 'fdt_rw.c', 'fdt_strerror.c', 'fdt_wip.c',
  include_directories : libfdt_inc)
libfdt_dep = declare_dependency(link_with : libfdt_lib,
  include_directories : include_directories('.', is_system : true))
