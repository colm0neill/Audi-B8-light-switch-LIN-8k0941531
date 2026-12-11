# Audi 8K0 941 531 light switch on LIN

To preface before you think im great this was all decoded with Claude (AI) I just wired the test set up. This is going into a project vehicle and will be controlled by an ESP-32 connected to the relays. If you find it useful dm me or something let me know how you used it or if you found it too vague to follow. 

Decoded LIN messages for the Audi A4/A5/Q5 (B8, "8K") rotary light switch, so you can use it
outside the car with your own microcontroller as the LIN master.

The switch has a four-position knob (OFF, AUTO, sidelights, dipped beam), front and rear fog buttons and
a dash brightness knob. It also has its own lamps: a yellow AUTO light, a green lights-on light in the sidelight symbol, a lamp
beside each fog button, and a red backlight behind the symbols. In the car the body computer
(J519) reads the knob and buttons and drives those lamps over LIN. This project replaces that.

Tested on part **8K0 941 531 AA**. Other suffixes probably behave the same, but haven't been checked.

## What's here

| File | What it is |
|---|---|
| [`audi_8k0941531.ldf`](audi_8k0941531.ldf) | LIN description file (LIN 2.1): both frames, every signal and the 100 ms schedule, for PLIN, Vector, USBlini, ldfparser and similar |
| [`audi_8k0941531.dbc`](audi_8k0941531.dbc) | The same signals as a DBC, for SavvyCAN, BusMaster, cantools and similar |
| [`docs/protocol.md`](docs/protocol.md) | The messages byte by byte, with everything we found out about them |
| [`docs/implementation-guide.md`](docs/implementation-guide.md) | How to write your own master: timing, decoding, which lamps to light when |
| [`docs/how-it-was-decoded.md`](docs/how-it-was-decoded.md) | The method, so you can decode similar parts |
| [`examples/esp32-arduino`](examples/esp32-arduino) | A complete, working ESP32 sketch (PlatformIO) |

**A note on names:** the third knob position is the **sidelights** (parking lights, circuit 58),
as Audi's B8 manuals label it, not daytime running lights. The green lamp in the sidelight symbol
shows that the lights are on.

## The short version

- **Bus:** LIN 2.x at 19,200 baud, enhanced checksum. Your board is the master. The switch is a
  slave that answers one message and listens to another.
- **Message `0x0B`** (the switch answers, 6 bytes): knob position, fog buttons, brightness knob.
- **Message `0x0C`** (you send, 6 bytes): AUTO and lights-on lights, fog lights, their brightness, and the
  red backlight.
- Poll `0x0B` and send `0x0C` every 100 ms. Keep sending `0x0C`: if it stops for a few seconds the
  switch lights all its symbols by itself as a fault fallback.

### `0x0B`: switch to master

| Byte | Meaning |
|---|---|
| 0 | Counter in the low nibble |
| 1 | Knob, one bit per position: `01` OFF, `02` AUTO, `04` sidelights, `08` dipped (other values between detents) |
| 2 | Buttons while held: bit 0 front fog, bit 1 rear fog (`FC` = none pressed) |
| 3 | Brightness knob: `0x80` (min) to `0xE4` (max); subtract 128 for 0–100 % |
| 4–5 | `FF FF` |

### `0x0C`: master to switch

| Byte | Meaning |
|---|---|
| 0 | Bit 0 AUTO light (yellow), bit 1 lights-on light (green, in the sidelight symbol) |
| 1 | Bit 0 front fog light, bit 1 rear fog light |
| 2 | Brightness of those four lights, `00`–`FF` (`00` hides them even when their bits are set) |
| 3 | Red backlight: bits 0–6 brightness; bit 7 set = every symbol, clear = the centre symbol only |
| 4–5 | No visible effect; send `00` |

Full details, ranges and quirks are in [`docs/protocol.md`](docs/protocol.md).

## Wiring

There's no published pinout for the connector. These are the wire colours on the harness the
switch was tested with; check yours with a meter before powering it.

| Wire | Connect to |
|---|---|
| Brown | Ground |
| Red/grey | +12 V, fused |
| Purple | LIN bus |
| Yellow/grey | Not needed (left unconnected) |

The LIN line goes to a LIN transceiver in master mode (one with the 1 kΩ master pull-up), which
connects to your microcontroller's UART. The example uses a MikroE LIN Click (TLE7259-3).

## Tools used

- **Hardware:** ESP32-S3 dev board, MikroE LIN Click (Infineon TLE7259-3 transceiver, set to
  master), 12 V bench supply, the light switch and its connector pigtail.
- **Firmware:** Arduino framework on PlatformIO. LIN is done in software on a plain UART: the break
  is a `0x00` sent at half the baud rate, then the sync, protected ID and data at 19,200.
- **Probing:** serial-console commands on the ESP32 to scan for answering IDs, request a frame,
  and keep publishing chosen frames ("hold") so the switch's reaction could be watched. See
  [`docs/how-it-was-decoded.md`](docs/how-it-was-decoded.md).
- **Reference:** Audi's own system descriptions for the B8 exterior and interior lights, which
  explain what J519 is meant to do (dimming terminals 58s/58st/58d, when the switch lights come
  on), but not the LIN messages themselves. Those manuals are Audi's copyright and aren't included.
- **Help:** the decoding was done on the bench with Claude Code (Anthropic) driving the probe over
  USB while a person watched the switch.

## Behaviour that copies the car

The example drives the lamps to match a real B8 at night:

| Knob | Day | Night |
|---|---|---|
| OFF | Dark | Centre only |
| AUTO | AUTO yellow, sidelights green | Red backlight, AUTO yellow, sidelights green |
| Sidelights | Sidelights green | Red backlight (AUTO shows red), sidelights green |
| Dipped | Sidelights green | Red backlight (AUTO shows red), sidelights green |

Each fog light shows while that fog is on. The guide explains how night is decided and how the
brightness knob is mapped.

## Not known yet

- Bytes 4–5 of `0x0C`: nothing visible happened in any test.
- Whether other suffixes (A, F, G, AS, ...) use the same messages.
- The switch's diagnostic services (`0x3C`/`0x3D`) weren't explored.

Corrections and results from other variants are welcome.

## Licence

[MIT](LICENSE): use it, change it and share it, including commercially, as long as the licence
notice comes along.

## Disclaimer

Not affiliated with or endorsed by Audi AG. This is reverse-engineered from bench behaviour and
may be incomplete. Don't use it in a road vehicle in a way that could leave you without lights.
