# SPDX-License-Identifier: GPL-2.0-only
cpp = find_program('cpp', native : true)
foreach name, t : run_tests
  dtbs = []
  foreach base : t[1]
    dts_dir = kernel_dir / 'arch/arm/boot/dts/intel' / (base.startswith('sa1110') ? 'sa1100' : 'pxa')
    if not fs.exists(dts_dir / base + '.dts')
      error('no ' + base + '.dts under ' + kernel_dir)
    endif
    pre = custom_target(base + '.pre.dts', input : dts_dir / base + '.dts',
      output : base + '.pre.dts', depfile : base + '.d',
      command : [cpp, '-nostdinc', '-undef', '-D__DTS__', '-x', 'assembler-with-cpp',
                 '-MD', '-MF', '@DEPFILE@', '-MT', '@OUTPUT@',
                 '-I', dts_dir, '-I', kernel_dir / 'scripts/dtc/include-prefixes',
                 '@INPUT@', '-o', '@OUTPUT@'])
    dtbs += custom_target(base + '.dtb', input : pre, output : base + '.dtb',
      command : [dtc, dtc_args])
  endforeach
  test(name + '-kernel', t[0], args : [dtfixup, boot_cfg, dtbs], timeout : 120)
endforeach
