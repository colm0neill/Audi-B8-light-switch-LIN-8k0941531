# Protocol

Everything here was measured on one switch, part **8K0 941 531 AA**, with an ESP32-S3 as the LIN
master. The same signals are in [`../audi_8k0941531.ldf`](../audi_8k0941531.ldf) and
[`../audi_8k0941531.dbc`](../audi_8k0941531.dbc).

## Bus

| | |
|---|---|
| Physical | LIN, single wire, 12 V |
| Speed | 19,200 baud |
| Checksum | Enhanced (LIN 2.x: data bytes plus the protected ID) |
| Master | You (in the car: the body computer, J519) |
| Slave | The switch. It answers `0x0B` and listens to `0x0C` |

A full scan of frame IDs 0x00–0x3B found the switch answering only `0x0B`. Every other ID was also
published to it, at every length from 1 to 8 bytes, and only `0x0C` had a visible effect.

| Frame ID | Protected ID | Direction | Length |
|---|---|---|---|
| `0x0B` | `0x8B` | switch → master | 6 |
| `0x0C` | `0x4C` | master → switch | 6 |

## `0x0B`: switch status

Example: `C7 02 FC E4 FF FF` = knob at AUTO, no button held, brightness at maximum.

| Byte | Bits | Signal | Values |
|---|---|---|---|
| 0 | 0–3 | Counter | Steps with each answer. The high nibble varies too; nothing depends on it |
| 1 | 0–7 | Knob | `01` OFF, `02` AUTO, `04` sidelights, `08` dipped beam. Other values (such as `00`) show up while the knob is between detents; ignore them |
| 2 | 0 | Front fog button | 1 while held |
| 2 | 1 | Rear fog button | 1 while held |
| 2 | 2–7 | | Read 1 (`FC` with no button held) |
| 3 | 0–7 | Brightness wheel | `0x80` at minimum to `0xE4` at maximum. Subtract 128 for 0–100 % |
| 4–5 | | | `FF FF` |

The fog bits are momentary: the switch only reports the button while it's held. Latching the fog on
and off is the master's job.

## `0x0C`: switch lamps

Example: `03 00 E6 FF 00 00` = AUTO yellow and the green lights-on lamp at 230, full red backlight on every symbol.

| Byte | Bits | Signal | Values |
|---|---|---|---|
| 0 | 0 | AUTO lamp | Yellow light in the AUTO symbol |
| 0 | 1 | Lights-on lamp | Green light in the sidelight symbol, lit when the lights are on |
| 0 | 2–7 | | No effect |
| 1 | 0 | Front fog lamp | Light beside the front fog button |
| 1 | 1 | Rear fog lamp | Light beside the rear fog button (orange) |
| 1 | 2–7 | | No effect |
| 2 | 0–7 | Status lamp brightness | Brightness of the four lamps above. `00` hides them even with their bits set; `FF` is full |
| 3 | 0–6 | Backlight brightness | Red symbol backlight, see below |
| 3 | 7 | Backlight scope | 1 = every symbol; 0 = the centre symbol only |
| 4–5 | | | No visible effect. Send `00 00` |

### The red backlight (byte 3)

The backlight sits behind the symbols: OFF, AUTO, dipped beam, both fog icons, the centre of the
knob and the brightness wheel. The sidelight symbol has no red LED; it only has the green lamp.

Bit 7 chooses which symbols light, and bits 0–6 set how bright they are:

| Byte 3 | Result |
|---|---|
| `00` | Backlight off |
| `30`–`7F` | Centre symbol only, dim to bright (below about `30` it's too dim to see) |
| `80`, `81` | Every symbol, but too dim to see |
| `90` | Every symbol, dim |
| `FF` | Every symbol, full brightness. Nothing in any byte made it brighter |

When the AUTO lamp bit is clear and the backlight is on, the AUTO symbol shows red. With the bit
set it shows yellow.

### What the switch does by itself

- **It holds its lamps.** The switch keeps showing the last `0x0C` it received.
- **It has a fault fallback.** A few seconds after `0x0C` stops arriving, the switch lights every
  symbol by itself, at the level of its own brightness wheel. The green lights-on lamp also comes on unless the
  knob is at OFF. With the wheel at minimum only the centre is visible, which is easy to mistake for
  a separate centre lamp. To keep control of the lamps, send `0x0C` continuously (every 100 ms
  works).
- **It reacts at once.** A new `0x0C` shows on the next frame; any lag you see comes from how often
  your master polls.

### Brightness: yellow and green against the red

The status lamps are built to be seen in daylight, so at `FF` they look much brighter than the red
backlight at night. They also dim along a different curve. The guide shows the mapping that made
them look even on the bench.

## Not explored

- Diagnostic frames `0x3C`/`0x3D` (node address, part number, configuration).
- Whether the switch needs a wake-up or sleep command in the car. On the bench it answered as soon
  as the transceiver was enabled.
