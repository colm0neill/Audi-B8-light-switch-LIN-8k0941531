# Implementation guide

How to write your own master for the switch. The finished version is
[`examples/esp32-arduino`](../examples/esp32-arduino); this explains each part so you can port it to
another microcontroller or fold it into a bigger project.

## 1. Hardware

| From | To |
|---|---|
| ESP32 GPIO 15 (UART TX) | Transceiver TxD (LIN Click pin "RX") |
| ESP32 GPIO 7 (UART RX) | Transceiver RxD (LIN Click pin "TX") |
| ESP32 GPIO 16 | Transceiver EN |
| ESP32 GND | Transceiver GND and the 12 V supply's ground |
| +12 V, fused | Transceiver VS and the switch's red/grey wire |
| Transceiver LIN | The switch's purple wire |
| 12 V ground | The switch's brown wire |

- Use a LIN transceiver set up as **master** (with the 1 kΩ pull-up on the bus). On the MikroE LIN
  Click that's the MODE jumper; set VCC SEL to 3.3 V for an ESP32.
- The Click's pins are labelled from the Click's side: its "RX" is what you transmit into.
- Share ground between the 12 V supply and the microcontroller.
- The yellow/grey wire isn't needed: the switch's lighting is controlled entirely over LIN.

**Gotcha:** the TLE7259-3 only switches to normal mode on a rising edge of EN. If the 12 V supply
comes up after your board has already set EN high, the transceiver stays asleep and nothing answers.
The example cycles EN whenever the switch has been silent for a second.

## 2. Being a LIN master on a plain UART

Each frame starts with a header from the master:

1. **Break:** at least 13 bits of dominant (low). The trick used here is to drop the UART to half
   speed (9,600) and send `0x00`: start bit plus eight zero bits is 9 bits at 9,600, which is
   937 µs, longer than 13 bits at 19,200 (677 µs). The stop bit becomes the break delimiter.
2. **Sync:** `0x55` at 19,200.
3. **Protected ID:** the 6-bit frame ID plus two parity bits:
   ```c
   p0 =  (id0 ^ id1 ^ id2 ^ id4)
   p1 = !(id1 ^ id3 ^ id4 ^ id5)
   pid = id | p0 << 6 | p1 << 7        // 0x0B -> 0x8B, 0x0C -> 0x4C
   ```

Then either the slave answers (for `0x0B`) or the master carries on sending the data (for `0x0C`).
Both end with the **enhanced checksum**: add the protected ID and every data byte, adding each carry
back in (subtract 255 whenever the sum passes 255), then invert.

The transceiver echoes the bus back on RxD, so after a header you'll read back your own sync and PID
first. Find `0x55, PID` in what you received and the slave's answer starts right after it.

See [`Lin.cpp`](../examples/esp32-arduino/src/Lin.cpp): about 80 lines with no library.

## 3. The schedule

Every 100 ms:

1. Request `0x0B` and read 6 bytes plus the checksum (allow about 15 ms).
2. Publish `0x0C` with 6 bytes.

Send `0x0C` every time, even when nothing has changed. If it stops for a few seconds the switch
lights every symbol by itself (its "body computer missing" fallback) and your lamps are lost until
the next frame.

100 ms feels instant: the switch updates its lamps on the next frame it gets.

## 4. Reading the switch (`0x0B`)

```c
switch (d[1]) {               // knob
  case 0x01: knob = OFF;    break;
  case 0x02: knob = AUTO;   break;
  case 0x04: knob = SIDELIGHTS; break;
  case 0x08: knob = DIPPED; break;
  default:   /* between detents: keep the last position */;
}
```

The fog buttons (byte 2, bit 0 front and bit 1 rear) are 1 only while held. To make them behave
like the car, toggle on the rising edge:

```c
uint8_t buttons = d[2] & 0x03;
uint8_t pressed = buttons & ~lastButtons;
lastButtons = buttons;
bool fogAllowed = knob != OFF;  // like a B8; use `true` to allow fogs at OFF
if (pressed & 0x01) fogFront = !fogFront && fogAllowed;
if (pressed & 0x02) fogRear  = !fogRear  && fogAllowed;
if (!fogAllowed) fogFront = fogRear = false;
```

By default the example lets each fog work on its own as long as the lights are on, like the car.
Set `FOGS_NEED_LIGHTS` to `false` to let them work at OFF too. Some markets only allow rear fog with
the front fogs or dipped beam on; add that rule if you need it.

The brightness wheel is byte 3: `0x80` to `0xE4`, so `d[3] - 0x80` gives 0–100.

## 5. Lighting the switch (`0x0C`)

### Which lamps

This copies a real B8 with the ignition on:

| Knob | Byte 0 | Day | Night |
|---|---|---|---|
| OFF | `00` | Everything off | Centre symbol only |
| AUTO | `03` (yellow + green) | AUTO yellow, sidelights green | Same, plus the red backlight |
| Sidelights | `02` (green) | Sidelights green | Same, plus the red backlight; AUTO shows red |
| Dipped | `02` (green) | Sidelights green | Same, plus the red backlight; AUTO shows red |

Byte 1 bit 0 is the front fog lamp and bit 1 the rear: set each while that fog is on.

"Night" is whatever tells you it's dark: a light sensor, the headlight state, a clock, or a switch.
The example uses a pin, a serial command, or both (whichever changed last wins).

### How bright

**By day:** status lamps (byte 2) at `FF`, backlight (byte 3) at `00`.

**At night**, everything follows the brightness wheel (`pct` = 0–100):

```c
uint8_t allLevel    = 0x90 + pct * (0xFF - 0x90) / 100;  // every symbol (bit 7 set)
uint8_t centreLevel = 0x30 + pct * (0x7F - 0x30) / 100;  // centre only (bit 7 clear)

byte3 = (knob == OFF) ? centreLevel : allLevel;
```

The ranges come from the bench: with bit 7 set, `0x81` can't be seen and `0x90` is just visible;
with bit 7 clear, the centre is visible from about `0x30`. Mapping the wheel across the whole visible
range is what makes it feel like it does something along its full travel.

The yellow and green lamps (byte 2) need different treatment. They're bright enough for daylight,
so at `FF` they overpower the red at night, and at the same setting in the middle of the range they
look dimmer than the red. What looked even on the bench:

```c
// Hold at 230 while the red comes down from full to 230, then dim with it on a curve.
float share = constrain((allLevel - 0x80) / (230.0f - 0x80), 0.0f, 1.0f);
byte2 = (uint8_t)(230 * powf(share, 0.6f));
```

| Wheel | Red (byte 3) | Yellow and green (byte 2) |
|---|---|---|
| Max | 255 | 230 |
| About 77 % | 230 | 230 |
| Halfway | about 199 | about 185 |
| Min | about 144 | about 75 |

These are taste: change the 230 and the 0.6 to suit your eyes and your switch.

Don't zero byte 2 at OFF to hide the AUTO and green lamps: byte 2 is the fog lamps' brightness
too, so a fog that's on would go dark. Clearing their bits in byte 0 is enough.

## 6. Things to add for a car

- **Ignition.** In the car, with the ignition off, only the centre is lit (when unlocked, at night).
  The example treats "powered" as ignition on.
- **Timeout.** Audi switches the button lighting off 30 minutes after the ignition goes off.
- **The actual lights.** The switch only reports; the master decides what the headlights, sidelights and
  fogs do and switches them through relays or drivers.
- **Bus sleep.** In the car the bus sleeps with the ignition off. On the bench the switch answered
  as soon as it was powered, and no wake-up or sleep command was needed.
