# h2200, h3800 and h3900 backends

These boards carry the same asset record, 0x13f0 bytes. Text is UTF-16LE and ends with a zero; numbers are 16-bit little-endian.

## Where the record is

| Board | MTD device | Offset | Evidence |
|---|---|---|---|
| h3900 with 48 MiB of flash | `4000000.flash`, the second bank | 0xff0000 | one unit read |
| h3900 with 32 MiB of flash | `asset` | 0x30000 | WinCE kernel; one unit read |
| h3800 | `asset` | 0x30000 | WinCE kernel; one unit read |
| h2200 | `HTC rescue bootloader` or `htc-bootloader` | 0x1ec00 | WinCE kernel; two units read |

On a 48 MiB h3900 the partition named `asset` does not hold the record, so the second bank is tried first. The MTD names come from the kernel sources and have not been checked with this program on a device.

The record has no checksum. A block is accepted only when these texts match:

| Board | +0x000 | +0x032 | +0x098 |
|---|---|---|---|
| h3800 | `1.1` | `Compaq Computer Corporation` | `iPAQ 3800` |
| h3900 | `1.1` | `Compaq Computer Corporation` | `iPAQ 3900` |
| h2200 | not checked, empty on the known units | `Hewlett-Packard Company.` | `hp iPAQ h2200` |

A unit with other texts is refused. Its output is needed to extend the table.

## Fields

"hh.org" is the asset driver of the handhelds.org 2.4 kernel, "AssetView" the program in the vendor's ROM.

| Offset | Field | Evidence | Device tree effect |
|---|---|---|---|
| +0x000 | HM version | hh.org | none |
| +0x00a | serial number | hh.org, AssetView | root `serial-number` |
| +0x032 | manufacturer | text in all records | none |
| +0x098 | module ID, the family only | hh.org | none |
| +0x0b6 | product revision | hh.org, AssetView | none |
| +0x0c0 | processor | text in all records | none |
| +0x0de | processor clock in MHz | inferred: the rated clock on all units | none |
| +0x3d4 | country | hh.org, AssetView | none |
| +0x3d8 | Bluetooth fitted, `Y` or `N` | inferred: matches the three h3800 and h3900 units | see below |
| +0x404 | Bluetooth module type, empty without one | AssetView | see below |
| +0x5ea | flash size in MiB | hh.org | h3900: `/flash@4000000` status, 32 disables it and 48 enables it |

**Bluetooth (h3800, h3900).** `Y` with a module type means fitted, `N` without one means absent. The backend then enables or disables `/rfkill-bluetooth` and the UART of the radio: `/soc/serial@40200000` on the h3900, the `serial` child of ASIC2 on the h3800. When the two fields disagree it leaves the nodes alone and adds a note.

The h2200 backend sets only the serial number. No h2200 without Bluetooth is known, so the field cannot be trusted to switch it off.

**RAM size (h3800, h3900).** It is not in the record, and the size in the kernel's tree is a placeholder. The boot loaders pass the size in ATAGs, which the kernel merges into an appended DTB only. A DTB that kexecboot loads from a file would keep the placeholder, which is wrong for a unit with 32 MiB. The backend therefore copies `reg` of the memory node from the running device tree, and refuses to go on when it cannot read it.

## Not in the record

- The panel. On the h3800 two pin straps tell the Sony panel from the Sanyo one.
- The exact model within a family, and whether consumer infrared is fitted.
- Touch and panel calibration.
- A confirmed network or Bluetooth address.

## Unverified

- Nothing here has run on a device, and no edited DTB has been booted.
- No h3800 without Bluetooth has been seen.
- h3800 or h3900 units that carry HP's name instead of Compaq's in the record are unknown and would be refused.
- On an h2200 whose vendor loader has remapped the NAND block with the record, the offset is wrong. The text check then refuses the block.

## Related boards

- hx4700 and hw6515 have a record with some of the same offsets, but none has been read from a unit.
- The h5000 series has a different record in ASCII, in a flash bank that Linux does not map.
