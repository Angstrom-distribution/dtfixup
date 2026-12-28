# News

## Unreleased

- hw6515: accepts a model name that fills its 15 character field, as `hp iPAQ hw6515c` does. Such a unit was refused.
- `--output` writes the edited tree to a file and leaves `boot.cfg` alone; `--dtb` names its input, by default `/sys/firmware/fdt`. A boot loader can run it between choosing a tree and starting a kernel.
- Builds against klibc.
- `--apply` no longer needs `--label`: it adds a fitted copy of the default entry, and writes `boot.cfg` when there is none. `dtfixup.service` needs no configuration file; `dtfixup.conf` is gone.
- The unmodified DTB is also found as `/boot/dtb/<compatible>.dtb`.

## 0.3.0

First release as a project of its own. The program was called `probe-hx27xx` before and served the hx27xx only.

- The program is now `dtfixup`, its result line starts with `DTFIXUP:` and names the backend.
- Board families are backends. The running device tree selects one, `--backend` forces one.
- New backends: h2200, h3800, h3900, hx4700 and hw6515, which read the iPAQ asset record, and h5000, which reads the asset partition of the h5xxx.
- Model numbers go into the root node, and the radio addresses of the hx4700 into the Wi-Fi and Bluetooth nodes. `docs/identity.md` has the list.
- The hx27xx backend reads the same fields, makes the same edits and refuses the same input as before.
- `--dt-dir` replaces `--model-file`. `--offset` is new.
- The systemd unit is `dtfixup.service`, runs in a sandbox and waits for the MTD devices. Its configuration file is `dtfixup.conf`.
- New manual page `dtfixup(8)`.
- The unmodified DTB is read from `/boot` and the result is written to `/boot/dtfixup/`. `/boot/dtb-src` is no longer used.
- The tests need no kernel tree and no flash dump.
