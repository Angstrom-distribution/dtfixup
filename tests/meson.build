# SPDX-License-Identifier: GPL-2.0-only
dtc = find_program('dtc', native : true)
boot_cfg = files('fixtures/boot.cfg')

hx27xx = ['pxa270-hp-ipaq-hx2750', 'pxa270-hp-ipaq-hx2755',
          'pxa270-hp-ipaq-hx2790', 'pxa270-hp-ipaq-hx2790b']
asset = ['pxa250-hp-ipaq-h2200', 'sa1110-hp-ipaq-h3800', 'pxa250-hp-ipaq-h3900',
         'pxa270-hp-ipaq-hx4700', 'pxa270-hp-ipaq-hw6515']

test('bootcfg', executable('test_bootcfg', 'test_bootcfg.c', dependencies : core_dep),
  args : [meson.current_source_dir() / 'fixtures'])
test('backend', executable('test_backend', 'test_backend.c', dependencies : core_dep))
test('hx27xx-block',
  executable('test_hx27xx_block', 'test_hx27xx_block.c', dependencies : core_dep))

run_tests = {
  'hx27xx' : [executable('test_hx27xx', 'test_hx27xx.c', 'harness.c',
    dependencies : core_dep), hx27xx],
  'ipaq-asset' : [executable('test_ipaq_asset', 'test_ipaq_asset.c', 'harness.c',
    dependencies : core_dep), asset],
  'h5000' : [executable('test_h5000', 'test_h5000.c', 'harness.c',
    dependencies : core_dep), ['pxa250-hp-ipaq-h5000']],
}

dtc_args = ['-q', '-I', 'dts', '-O', 'dtb', '-b', '0', '-o', '@OUTPUT@', '@INPUT@']
foreach name, t : run_tests
  dtbs = []
  foreach base : t[1]
    dtbs += custom_target(base + '.dtb', input : 'dts' / base + '.dts',
      output : base + '.dtb', depend_files : 'dts/hx27xx.dtsi', command : [dtc, dtc_args])
  endforeach
  test(name, t[0], args : [dtfixup, boot_cfg, dtbs], timeout : 120)
endforeach

# The same tests on the kernel's own trees. An absolute path stays as it is.
if get_option('kernel_dir') != ''
  kernel_dir = meson.project_source_root() / get_option('kernel_dir')
  subdir('kernel')
endif
