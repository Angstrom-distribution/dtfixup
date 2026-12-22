# hx27xx backend

Reads the hardware configuration block of an HP iPAQ hx27xx at flash 0x30000, the start of the MTD partition `hw-config`. All text in the block is ASCII, padded with zeros.

## Fields

"Evidence" is the vendor code that reads the byte: 2003 = Windows Mobile 2003 SE, WM5 = Windows Mobile 5, Eboot = the second-stage loader.

| Offset | Field | Evidence | Device tree effect |
|---|---|---|---|
| +0x00 | board revision: 0x00 and 0xff strobe the latch on GPIO53, others on GPIO18 | 2003 kernel, Eboot and drivers | `/spi` cs-gpios; `latch-out-pins` and `latch-sense-pins` groups |
| +0x01 | board ID | WM5 Eboot prints it | root `hp,board-id` |
| +0x02 | product ID, two digits | WM5 Eboot prints it | root `hp,product-id` |
| +0x04 | model ID, three characters | WM5 Eboot prints it | root `hp,model-id` |
| +0x07 | CPU type: 1, 2, 3 = 312, 520, 624 MHz | 2003 kernel sets clock and voltage from it; WM5 Eboot checks it against the straps | `/cpus/cpu@0` marvell,speed-grade; `opp-supported-hw` of points above the rating |
| +0x08 | Wi-Fi fitted | WM5 Eboot, pcmcia.dll, ipaqutil.dll | `/pcmcia/socket@1` status |
| +0x09 | Bluetooth fitted | WM5 Eboot, ipaqutil.dll | `/soc/serial@40200000` status |
| +0x0a | DiskOnChip fitted | WM5 Eboot | `/flash@8000000` status |
| +0x0b | IrDA fitted | the loaders print it | `/soc/irda@40800000` status |
| +0x0c | fingerprint sensor fitted | WM5 Eboot, ipaqutil.dll | `/soc/spi@41900000` status, if that node has a `fingerprint@0` child |
| +0x0d | audio capture supported | 2003 wavedev.dll tests it before recording | `playback-only` on the sound cpu node when 0 |
| +0x10 | Wi-Fi channel mask, big-endian, bit n = channel n+1 | swld23n.dll | none |
| +0x12 | HP product number | no reader; the text is an HP product number | root `hp,product-number` |
| +0x1e | panel selector | 2003 kernel and Eboot; WM5 ignores it | 1 selects the MQS panel, see below |
| +0x20 | standby current, 20 to 40 in units of 100 uA | battdrvr.dll | none |
| +0x40 | serial number | WM5 Eboot, ipaqutil.dll | root `serial-number` |
| +0x50 | model name | WM5 Eboot, ipaqutil.dll, HP's updaters | choice of DTB; root `model` and `compatible`; `/memory@a0000000` size |
| +0x60 | country, little-endian | WM5 Eboot, ipaqutil.dll | none |

No code that reads +0x0e, +0x0f, +0x1f, +0x21 to +0x2f, +0x30 to +0x3f and +0x64 to +0xffff was found. The exception is the value 0x11232000 at +0x2c, which marks a block that Eboot overwrote with its own settings. These bytes are 0 in the known blocks, except +0x30, which is 1. The tool prints them and adds a note for any other value.

Searched for readers of those bytes and of +0x12 to +0x1d, by constant address:

- every ARM program file of the 2003 ROMs SP29853 and SP29802, and of the WM5 ROMs SP32408, SP33205, SP33003 and SP33752;
- the pre-boot, Eboot and IPL loaders in those ROMs, the update tools and the Update Loader partition;
- the HP updates SP33653, SP34881 and SP36810.

An address computed from data at run time would be missed. The HP update SP32878 is mostly binary deltas that were not rebuilt, so its new battdrvr, swld23n, nk and ipaqutil were not searched. No factory or service tool was available.

A flag other than 0 or 1 leaves its node alone and adds a note.

### Not in the block

- **RAM size.** hx2750 and hx2755 get 128 MiB, all others 64 MiB. The byte at partition offset 0x1148c holds a size too, but every update image sets it to 64 MiB, so it is only printed.
- **Panel**, when +0x1e is not 1. The strap word decides it: bits 27:26 = 01 is the MQSR panel, anything else MQS. Without `--straps` the panel of the model's DTB stays. The tool does not sample the straps itself, because that takes the LCD data pins away from a running display.

- **Product revision.** The text at partition offset 0x1005e, in the asset block at flash 0x40000, is `1.0` in every HP image and on the one unit read. The update sets it, so it is only printed.
- **Wi-Fi and Bluetooth address.** Neither block has them, see [identity.md](identity.md).

The panel choice sets six `/panel/panel-timing` values, `/panel` enable-gpios and `/backlight` post-pwm-on-delay-ms.

## What it refuses

It writes nothing when:

- the block is shorter than 64 KiB, blank or overwritten, or the model is not an hx27xx;
- the CPU type is not 1, 2 or 3. Without a grade the kernel would still allow 416 MHz, which is more than a type 1 part is rated for;
- the straps name another CPU type than the block;
- an operating point left enabled lacks one of its target, minimum and maximum voltage, asks for more than the vendor's core voltage for that CPU type (1261308, 1445247 or 1550355 uV), or allows more than the regulator limit;
- the regulator limit is above 1705000 uV, or the operating points, their grade masks or the supply are missing;
- the block selects the GPIO53 strobe and `--allow-gpio53-strobe` is not given. A wrong strobe pin takes power control away from the panel and the card slots;
- the DTB is damaged, belongs to another model or lacks a node that has to be edited.

The kernel's table offers 416 MHz to every grade. The vendor code never runs a type 1 part above 312 MHz, so for type 1 the tool removes that grade from the 416 MHz point.

## Unverified

- Only an hx2790b block has been read from a unit. The other models rest on HP's model names and on made-up blocks.
- The 128 MiB of the hx275x has not been read from a unit.
- hx2795 and hx2795b have no device tree. They get the hx2790 or hx2790b one and keep its `compatible`.
- An hx2790b has booted entries of a `boot.cfg` through kexecboot, but not with a DTB this program wrote. Other models are unchecked.
- Whether a unit with the GPIO53 strobe exists.
- `playback-only` is read by the simple-card driver but is not in its binding.

The hx21xx and hx24xx use the same block. They have no backend because the kernel has no device tree for them.
