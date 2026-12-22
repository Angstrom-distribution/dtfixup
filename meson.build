# SPDX-License-Identifier: GPL-2.0-only
project('dtfixup', 'c',
  version : '0.3.0',
  license : 'GPL-2.0-only',
  license_files : 'LICENSE',
  meson_version : '>= 1.1.0',
  default_options : ['c_std=c11', 'warning_level=3', 'werror=true', 'buildtype=release'])

add_project_arguments('-D_POSIX_C_SOURCE=200809L', '-D_DEFAULT_SOURCE',
  '-D_FILE_OFFSET_BITS=64', language : 'c')

fdt_dep = dependency('libfdt', fallback : ['libfdt', 'libfdt_dep'])

core = static_library('dtfixup-core',
  'src/backend.c', 'src/backends.c', 'src/bootcfg.c', 'src/dt.c', 'src/fileio.c',
  include_directories : 'src', dependencies : fdt_dep)
core_dep = declare_dependency(link_with : core, include_directories : 'src',
  dependencies : fdt_dep)

dtfixup = executable('dtfixup', 'src/main.c',
  c_args : '-DDTFIXUP_VERSION="@0@"'.format(meson.project_version()),
  dependencies : core_dep, install : true)

if get_option('tests')
  subdir('tests')
endif
