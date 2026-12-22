# Model numbers and radio addresses

Which model numbers and addresses each board stores, what dtfixup writes, and what is missing. What it says about the kernel applies to the handheld port that has these device trees, as of December 2026.

## Properties

| Property | Node | Content |
|---|---|---|
| `model` | root | full model name, where the block has one |
| `serial-number` | root | serial number |
| `hp,module-id` | root | name of the family, where the block has no model name |
| `hp,product-revision` | root | product revision |
| `hp,product-number` | root | HP product number (SKU) |
| `hp,board-id`, `hp,product-id`, `hp,model-id` | root | short codes of the hx27xx block |
| `local-mac-address` | Wi-Fi | 6 bytes, most significant first, as in `net/network-class.yaml` |
| `local-bd-address` | Bluetooth | 6 bytes, least significant first, as in `net/bluetooth/bluetooth-controller.yaml` |

The `hp,` properties have no binding and no kernel driver reads them. They are visible in `/proc/device-tree`.

An address is written only if it is not all zeros or all ones and is a unicast address. The Wi-Fi node is found by its compatible. The Bluetooth node is found by the name its binding prescribes, `bluetooth` with or without a unit address, so it may be anywhere in the tree, but there has to be exactly one. A property is never put on a node that does not exist: dtfixup adds a note instead.

## Boards

| Board | Model numbers written | Addresses in flash | Addresses written |
|---|---|---|---|
| hx27xx | `model`, product number, board, product and model ID | none found | none |
| h2200 | module ID, product revision | none found | none |
| h3800, h3900 | module ID, product revision | none found | none |
| h5000 | `model`, product revision | none; the vendor asks the Wi-Fi driver | none |
| hx4700 | `model`, product revision | Wi-Fi +0x460, Bluetooth +0x49c | both |
| hw6515 | `model`, product revision | Bluetooth +0x49c | none, the tree has no node for the controller |

Only the hx27xx has a known field for the product number.

**hx27xx.** The hardware block and the asset block behind it, flash 0x30000 to 0x7ffff, hold no address. The address that Linux reports for the Wi-Fi card of an hx2790b does not occur in flash 0 to 0x11ffff of that unit, in either byte order or as text. The vendor's driver reads it from the card. The Bluetooth address belongs to the controller; no vendor code that reads one from flash was found.

**h2200.** The Bluetooth address one unit reports does not occur in the flash area with the record of that unit.

**h3800, h3900.** The 16 bytes at +0x41c end in a constant that looks like a network address. They are a unit ID, not an address, and are ignored.

**Sharp Zaurus** has no backend. The SL-5500 has a model code in the ROM header at flash 0xff4016, but that header comes with the installed ROM. The model block of the PXA models is behind Sharp's flash translation layer and its layout is unknown. No address field was found in either.

## What the kernel does with the addresses

On both nodes of the hx4700 the present drivers ignore the property. These changes would make them count:

- **hx4700 Wi-Fi.** The out-of-tree acx driver takes the address from the chip. It has to call `of_get_mac_address()` or `device_get_mac_address()` before it registers, and the `ti,acx100` binding has to allow `local-mac-address`.
- **hx4700 Bluetooth.** The `hp,ipaq-hx4700-bt` node describes a power switch, and the controller is attached from user space. It has to become a `ti,brf6150` child of the BTUART. The `hci_ll` driver then takes an address from an nvmem cell named `bd-address`, but does not read `local-bd-address`; for that it has to set `HCI_QUIRK_USE_BDADDR_PROPERTY`, and the binding has to allow the property. Until then dtfixup puts `local-bd-address` on the power switch node, whose binding does not list it, so `dtbs_check` reports the edited tree. The kernel ignores it.
- **hx4700 without dtfixup.** Both addresses are at fixed offsets with the most significant byte first, which is what nvmem cells named `mac-address` and `bd-address` hold. A `fixed-layout` in the `asset` partition would serve both drivers with no edit at boot. That partition should also be `read-only`; it is not today, and it holds the only copy.
- **hw6515 Bluetooth.** The controller is on USB. It needs a node below the USB host controller, for example `bluetooth@1`. The vendor sets the address with a CSR persistent-store command, and `btusb` does not do that from a property.
- **h5000.** The record is above the 32 MiB of flash that the device tree describes, see [h5000.md](h5000.md).

The other boards need no change for this.
