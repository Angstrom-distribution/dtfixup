# dtfixup

Fits a device tree to the handheld it runs on. Units of one model can differ in processor grade, memory or fitted parts, and the factory recorded the differences in a block in flash. dtfixup reads that block, prints its fields, installs the matching DTB in the boot directory with the values edited in, and points `boot.cfg` at it.

| Backend | Boards | Block | What it sets |
|---|---|---|---|
| `hx27xx` | HP iPAQ hx2750, hx2755, hx2790, hx2790b | hw-config, see [docs/hx27xx.md](docs/hx27xx.md) | model, product number, serial number, RAM size, CPU grade and operating points, fitted parts, latch strobe, panel |
| `h3900` | HP/Compaq iPAQ h39xx | asset record, see [docs/ipaq-asset.md](docs/ipaq-asset.md) | serial number, module ID, revision, RAM size, Bluetooth, second flash bank |
| `h3800` | Compaq iPAQ h38xx | asset record | serial number, module ID, revision, RAM size, Bluetooth |
| `h2200` | HP iPAQ h22xx | asset record | serial number, module ID, revision |
| `hx4700` | HP iPAQ hx4700 | asset record | model, serial number, revision, RAM size, Wi-Fi and Bluetooth address |
| `hw6515` | HP iPAQ hw651x | asset record | model, serial number, revision, RAM size; Bluetooth address once the tree has a node for it |
| `h5000` | HP iPAQ h51xx, h54xx, h55xx | asset partition, needs `--mtd`, see [docs/h5000.md](docs/h5000.md) | model, serial number, revision, RAM size |

[docs/identity.md](docs/identity.md) lists where each board keeps its model numbers and radio addresses, the properties they go into, and what the kernel would need to use them.

The output shows the serial number and addresses of the unit. Remove them before you post it.

No record of an hx4700, hw6515 or h5000 has been read from a unit; those backends rest on the vendor's code. The program has not run on a device yet, and no device tree it edited has been booted. The pages of the backends list what else is unverified.

## Use

    dtfixup                                 # dry run: prints the fields and the edits
    dtfixup --apply --label "Linux SD"      # writes <boot-dir>/dtfixup/<dtb> and <boot-dir>/boot.cfg

A boot loader that has already chosen a device tree asks for a file instead:

    dtfixup --dtb /mnt/boot/board.dtb --output /tmp/board.dtb

This writes the edited tree to the output file and touches nothing else. Without `--dtb` the input is the tree of the running kernel, `/sys/firmware/fdt`. Use the output only when the exit status is 0; otherwise the input is still the tree to boot.

The running device tree selects the backend; `--backend` forces one. The unmodified DTBs are read from `/boot`, where the kernel package installs them, or from `/boot/dtb/<compatible>.dtb`; `--dtb-dir` names another place. The result goes to `/boot/dtfixup/`, so it never replaces its source and a kernel upgrade does not overwrite it. Run dtfixup again after an upgrade. `man dtfixup` describes all options.

The last line of the output is `DTFIXUP: OK backend=... variant=... dtb=... mode=... dtb_changed=... cfg_stanzas_changed=... notes=...`, or `DTFIXUP: FAILURE <reason>` with exit status 1. `notes` counts the values worth a look.

- All checks and edits are done in memory before the first write.
- A file that changes is first copied to `<name>.bak-<UTC time>`. A second run changes nothing.
- `--apply` changes only the entry named by `--label`, so the other entries stay as a way back.
- Flash is only read.

### boot.cfg

`boot.cfg` is read as kexecboot reads it: `LABEL` starts a stanza, the case of a key does not matter, white space around keys and values is dropped, a key without a value is ignored and the last `DTB` wins. This follows kexecboot commit 5a5e04be.

That kexecboot reads only `/boot/boot.cfg` on each partition and takes the paths in it from the root of the partition, so dtfixup always writes `DTB=/boot/dtfixup/<dtb>`. It refuses a `--boot-dir` that is not named `boot` or is a mount point. When the boot partition itself is mounted at `/boot`, use `--boot-dir /boot/boot`.

A kernel with an appended DTB and a kexecboot built with `--disable-bootcfg` ignore the `DTB` line.

## At boot

`dtfixup.service` runs `dtfixup --apply` once per boot, after the boot file system is mounted and udev has settled. It does nothing until `/etc/dtfixup.conf` exists. Check a dry run by hand, then:

    cp /usr/share/doc/dtfixup/dtfixup.conf.example /etc/dtfixup.conf    # and set LABEL
    systemctl enable dtfixup.service

These paths are for an installation with `--prefix=/usr`. With another prefix the unit reads `dtfixup.conf` below that prefix; the installed manual page shows the paths in use.

The unit runs in a sandbox that can write below `/boot` only. The manual page says what a `--boot-dir` elsewhere needs. It has no capabilities, so the boot files have to belong to root.

## Build and test

    meson setup build --prefix=/usr
    meson compile -C build
    meson test -C build
    meson install -C build

libfdt comes from the system, or from the copy in `subprojects/libfdt` when there is none. The tests need `dtc`. They use small device trees and made-up blocks from `tests/`. Each case compares the whole installed tree with its base, so an extra change fails too.

| Option | Meaning |
|---|---|
| `-Dtests=false` | build the program only, for example when cross-compiling |
| `-Dkernel_dir=DIR` | also run the tests on the device trees of this kernel tree |
| `-Dsystemd=disabled` | do not install the unit and its example configuration |
| `-Dsystemdsystemunitdir=DIR` | where the unit goes; the default comes from systemd's pkg-config file |

dtfixup also builds against klibc, for use in an initramfs. A klibc build names backups after the time in seconds.

[docs/adding-a-backend.md](docs/adding-a-backend.md) explains how to support another board.

## License

GPL-2.0-only, see [LICENSE](LICENSE). The files in `subprojects/libfdt` are GPL-2.0-or-later or BSD-2-Clause, at your choice.
