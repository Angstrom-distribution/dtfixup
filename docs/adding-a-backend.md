# Adding a backend

A backend is one `struct backend` (`src/backend.h`). The core finds the block, opens the base DTB, installs the result and edits `boot.cfg`. The backend decodes the block and says which properties follow from it.

## When a board qualifies

1. The place and layout of the block are known from code that reads it or from dumps of real units. State which in the documentation, field by field.
2. A wrong or blank block can be told from a valid one. If the block has no checksum, compare fixed texts.
3. At least one field decides a property that the kernel uses. A block that holds only calibration values the kernel reads by itself, for example through nvmem, needs no backend.
4. The board boots with a DTB that `boot.cfg` names.

Do not add a board on a guess. A wrong property can keep a unit from booting.

## Steps

1. Add `src/boards/<name>.c` with the `struct backend`, declare it in `src/boards/boards.h`, and list it in `src/backends.c` and `meson.build`. A board whose block has the layout of an existing backend goes into that file as another table entry.
2. `compatible` lists the root compatibles that select the backend. A board may belong to one backend only; the `backend` test checks it.
3. `sources` lists the MTD names and offsets where the block can be, the most specific first. The first source with a block that `decode` accepts is used.
4. `decode` rejects everything that is not certain to be a block of this board. It names the base DTB and the compatible that DTB must carry.
5. `edit` uses the `dt_` helpers of `src/dt.h`. They print each decision, skip properties that are already right and stop after the first failure.
6. `src/boards/common.h` has the edits that several boards share: model, serial number, RAM size in use, radio addresses. Pass an address with the most significant byte first; the helper checks it, finds the node and puts the bytes in the order of the binding.
7. Document the fields in `docs/`, and the model numbers and addresses in `docs/identity.md`.

## Rules for edits

- Use `dt_fail()` when going on could damage the unit or keep it from booting: an unknown processor rating, a pin that switches power, an unknown RAM size.
- Use `dt_note()` when a value is unclear and leaving the node alone is safe.
- Never raise a limit because a field is missing.

## Tests

Add a small tree to `tests/dts/` with only the nodes the backend touches, at the paths of the kernel's own tree, and a test program that uses `tests/harness.h`. `-Dkernel_dir` then runs the same program on the kernel's tree. Blocks in tests are made up. Never commit a dump, a serial number or an address of a real unit; use locally administered addresses, which start with 02.
