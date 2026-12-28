# h2200, h3800, h3900, hx4700 and hw6515 backends

These boards carry an asset record of 0x13f0 bytes. Text is UTF-16LE and ends with a zero; numbers are 16-bit little-endian. The hx4700 and hw6515 use a later layout with some fields at the same offsets, described at the end.

## Where the record is

| Board | MTD device | Offset | Evidence |
|---|---|---|---|
| h3900 with 48 MiB of flash | `4000000.flash`, the second bank | 0xff0000 | one unit read |
| h3900 with 32 MiB of flash | `asset` | 0x30000 | WinCE kernel; one unit read |
| h3800 | `asset` | 0x30000 | WinCE kernel; one unit read |
| h2200 | `HTC rescue bootloader` or `htc-bootloader` | 0x1ec00 | WinCE kernel; two units read |
| hx4700, hw6515 | `asset` | 0 | WinCE kernel and library; no unit read |

On a 48 MiB h3900 the partition named `asset` does not hold the record, so the second bank is tried first. The MTD names come from the kernel sources and have not been checked with this program on a device.

The record has no checksum. A block is accepted only when these texts match:

| Board | +0x000 | +0x032 | +0x098 |
|---|---|---|---|
| h3800 | `1.1` | `Compaq Computer Corporation` | `iPAQ 3800` |
| h3900 | `1.1` | `Compaq Computer Corporation` | `iPAQ 3900` |
| h2200 | not checked, empty on the known units | `Hewlett-Packard Company.` | `hp iPAQ h2200` |
| hx4700 | not checked | not checked | starts with `hp iPAQ hx47`, in any case |
| hw6515 | not checked | not checked | starts with `hp iPAQ hw65`, in any case |

A unit with other texts is refused. Its output is needed to extend the table.

## Fields of the h2200, h3800 and h3900

"hh.org" is the asset driver of the handhelds.org 2.4 kernel, "AssetView" the program in the vendor's ROM.

| Offset | Field | Evidence | Device tree effect |
|---|---|---|---|
| +0x000 | HM version | hh.org | none |
| +0x00a | serial number | hh.org, AssetView | root `serial-number` |
| +0x032 | manufacturer | text in all records | none |
| +0x098 | module ID, the family only | hh.org | root `hp,module-id` |
| +0x0b6 | product revision | hh.org, AssetView | root `hp,product-revision` |
| +0x0c0 | processor | text in all records | none |
| +0x0de | processor clock in MHz | inferred: the rated clock on all units | none |
| +0x3d4 | country | hh.org, AssetView | none |
| +0x3d8 | Bluetooth fitted, `Y` or `N` | inferred: matches the three h3800 and h3900 units | see below |
| +0x404 | Bluetooth module type, empty without one | AssetView | see below |
| +0x5ea | flash size in MiB | hh.org | h3900: `/flash@4000000` status, 32 disables it and 48 enables it |

**Bluetooth (h3800, h3900).** `Y` with a module type means fitted, `N` without one means absent. The backend then enables or disables `/rfkill-bluetooth` and the UART of the radio: `/soc/serial@40200000` on the h3900, the `serial` child of ASIC2 on the h3800. When the two fields disagree it leaves the nodes alone and adds a note.

The h2200 backend leaves the Bluetooth nodes alone. No h2200 without Bluetooth is known, so the field cannot be trusted to switch it off.

**RAM size (all but the h2200).** It is not in the record, and the size in the kernel's tree is a placeholder. The boot loaders pass the size in ATAGs, which the kernel merges into an appended DTB only. A DTB that kexecboot loads from a file would keep the placeholder, which is wrong for a unit with 32 MiB. The backend therefore copies `reg` of the memory node from the running device tree, and refuses to go on when it cannot read it.

## Not in the record

- The panel. On the h3800 two pin straps tell the Sony panel from the Sanyo one.
- The exact model within a family, and whether consumer infrared is fitted.
- Touch and panel calibration.
- A network or Bluetooth address, see [identity.md](identity.md).

## Unverified

- Nothing here has run on a device, and no edited DTB has been booted.
- No h3800 without Bluetooth has been seen.
- h3800 or h3900 units that carry HP's name instead of Compaq's in the record are unknown and would be refused.
- On an h2200 whose vendor loader has remapped the NAND block with the record, the offset is wrong. The text check then refuses the block.

## Fields of the hx4700 and hw6515

"Library" is iPAQUtil.dll of the board's ROM, whose functions name the fields.

| Offset | Field | Evidence | Device tree effect |
|---|---|---|---|
| +0x00a | serial number | library | root `serial-number` |
| +0x098 | model name | hw6515: kernel and boot loader. hx4700: inferred from the hw6515, its boot loader copies the field too | root `model` |
| +0x0b6 | product revision | library | root `hp,product-revision` |
| +0x0ec | display manufacturer | library | none |
| +0x3d4 | country | library | none |
| +0x418 | display ID, `A` or `B` | library; what they stand for is unknown | none |
| +0x42c, +0x43c, +0x450 | Wi-Fi firmware version, maker, module date | hx4700 library | none |
| +0x460 | Wi-Fi address, most significant byte first | hx4700 library | `local-mac-address` of the `ti,acx100` node |
| +0x468, +0x478, +0x48c | Bluetooth firmware version, stack maker, module date | library | none |
| +0x49c | Bluetooth address, most significant byte first | library; on the hw6515 also the program that sets up the chip | `local-bd-address` of the `bluetooth` node |
| +0x500 | unknown text or data, 64 bytes | copied by both boot loaders | none |

`model` is left alone when it differs in case only. An hw6510 gets its own `model` and keeps the `compatible` of the hw6515.

The vendor's hw6515 library does not read the Wi-Fi fields, so the backend does not print them there. No field says which parts are fitted.

The model name field holds 15 characters. A name of that length has no zero at the end, and the product revision follows it directly: an hw6515 unit reads `hp iPAQ hw6515c`, then `1.0` at +0x0b6. No hx4700 record has been read from a unit. If one has another text at +0x098, the backend refuses it.
