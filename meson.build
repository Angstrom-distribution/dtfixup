# SPDX-License-Identifier: GPL-2.0-only
project('dtfixup', 'c',
  version : '0.3.0',
  license : 'GPL-2.0-only',
  license_files : 'LICENSE',
  meson_version : '>= 1.1.0',
  default_options : ['c_std=c11', 'warning_level=3', 'werror=true', 'buildtype=release'])

fs = import('fs')
add_project_arguments('-D_POSIX_C_SOURCE=200809L', '-D_DEFAULT_SOURCE',
  '-D_FILE_OFFSET_BITS=64', language : 'c')

fdt_dep = dependency('libfdt', fallback : ['libfdt', 'libfdt_dep'])

core = static_library('dtfixup-core',
  'src/backend.c', 'src/backends.c', 'src/bootcfg.c', 'src/dt.c', 'src/fileio.c',
  'src/boards/common.c', 'src/boards/h5000.c', 'src/boards/hx27xx.c',
  'src/boards/hx27xx-block.c', 'src/boards/ipaq-asset.c',
  include_directories : 'src', dependencies : fdt_dep)
core_dep = declare_dependency(link_with : core, include_directories : 'src',
  dependencies : fdt_dep)

dtfixup = executable('dtfixup', 'src/main.c',
  c_args : '-DDTFIXUP_VERSION="@0@"'.format(meson.project_version()),
  dependencies : core_dep, install : true)

# As meson does for its own sysconfdir: /etc when the prefix is /usr.
etc = get_option('sysconfdir')
if get_option('prefix') == '/usr' and not fs.is_absolute(etc)
  etc = '/' + etc
endif
paths = configuration_data({
  'bindir' : get_option('prefix') / get_option('bindir'),
  'sysconfdir' : get_option('prefix') / etc,
  'docdir' : get_option('prefix') / get_option('datadir') / 'doc/dtfixup',
  'version' : meson.project_version(),
})

unitdir = get_option('systemdsystemunitdir')
if unitdir == ''
  systemd = dependency('systemd', required : get_option('systemd'))
  if systemd.found()
    unitdir = systemd.get_variable(pkgconfig : 'systemdsystemunitdir')
  endif
endif
if unitdir != '' and not get_option('systemd').disabled()
  configure_file(input : 'data/dtfixup.service.in', output : 'dtfixup.service',
    configuration : paths, install_dir : unitdir)
  # Not installed as the active file: its presence is what enables the unit.
  install_data('data/dtfixup.conf.example', install_dir : paths.get('docdir'))
  summary('systemd unit', unitdir)
endif

install_data('README.md', 'NEWS.md', install_dir : paths.get('docdir'))
install_data('docs/adding-a-backend.md', 'docs/h5000.md', 'docs/hx27xx.md',
  'docs/identity.md', 'docs/ipaq-asset.md',
  install_dir : paths.get('docdir') / 'docs')
configure_file(input : 'man/dtfixup.8.in', output : 'dtfixup.8',
  configuration : paths, install_dir : get_option('prefix') / get_option('mandir') / 'man8')

if get_option('tests')
  subdir('tests')
endif
