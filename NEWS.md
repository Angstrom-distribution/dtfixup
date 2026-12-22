# News

## 0.3.0

First release as a project of its own. The program was called `probe-hx27xx` before and served the hx27xx only.

- The program is now `dtfixup`, its result line starts with `DTFIXUP:` and names the backend.
- Board families are backends. The running device tree selects one, `--backend` forces one.
- New backends: h2200, h3800 and h3900, which read the iPAQ asset record.
- The hx27xx backend reads the same fields, makes the same edits and refuses the same input as before.
- `--dt-dir` replaces `--model-file`. `--offset` is new.
- The systemd unit is `dtfixup.service`, runs in a sandbox and waits for the MTD devices. Its configuration file is `dtfixup.conf`.
- New manual page `dtfixup(8)`.
- The tests need no kernel tree and no flash dump.
