# How it was decoded

No documentation for these messages was found, so everything came from the bench. The method works
for most LIN parts.

## Setup

- ESP32-S3 with a MikroE LIN Click (TLE7259-3) as master, the switch on a 12 V bench supply.
- Serial-console commands on the ESP32, so a script on a laptop could run tests while a person
  watched the switch and said what changed.

## 1. Check the wiring

Before looking for the switch, a self-test checked the transceiver: with EN on and nothing sent,
RxD should idle high; pulsing TxD low should echo on RxD; with EN off the echo should stop. This
catches swapped TX/RX, a missing 12 V, and the EN rising-edge quirk described in the guide.

## 2. Find what the switch answers

Send a header for every frame ID from `0x00` to `0x3B` and note which ones get an answer with a
valid checksum. Only `0x0B` answered, with 6 bytes.

## 3. Decode the answer

Poll `0x0B` continuously, print it, and move one control at a time:

- Turning the main knob changed byte 1, one bit per detent.
- Holding each fog button set a bit in byte 2, which cleared on release.
- Turning the brightness wheel moved byte 3 between `0x80` and `0xE4`.

## 4. Find what the switch listens to

This is the hard part: a slave doesn't answer frames it only receives, so the only clue is the
switch's lamps. The probe was a "hold" command that publishes chosen IDs, at chosen lengths, with
chosen data, on every poll.

1. **Light everything.** Publish every ID at every length (1–8) with all bytes `FF`. The lamps
   came on, so some frame was being listened to.
2. **Bisect the IDs.** Halve the set of IDs each round and watch whether the lamps stay on. This
   narrowed it to `0x0C`, 6 bytes.
3. **Bisect the bits.** With `0x0C` fixed, set one byte at a time, then one bit at a time, and
   record what lights. This gave the lamp bits in bytes 0 and 1.
4. **Find the brightness bytes.** Bytes that light nothing on their own may still scale something:
   with the lamps on, step each remaining byte from `00` to `FF` and watch for dimming. Byte 2
   dimmed the status lamps; byte 3 dimmed the red backlight.
5. **Map the edges.** Step byte 3 one value at a time with the knob in each position. This showed
   bit 7 is a "light every symbol" flag and bits 0–6 are the brightness.

## Traps

- **The fault fallback.** When the probe stopped sending `0x0C`, the switch lit its symbols by
  itself a few seconds later. With its own brightness wheel at minimum only the centre showed, so
  for a while it looked as though another frame (`0x00`) lit the centre. Always check a result
  with the suspected frame both sent and absent, and keep the real frame running while probing
  others.
- **Competing senders.** The normal firmware kept sending `0x0C` while the probe was holding it,
  so the two fought. The probe has to take the frame over.
- **"Too dim" isn't "nothing".** Low brightness values were invisible, which first suggested the
  byte didn't work. Sweep the whole range before concluding.
- **Day-only design.** The status lamps are made for daylight. Matching them to the backlight at
  night took tuning by eye, not just a straight scale.

## Reference material

Audi's B8 self-study and system description documents for exterior and interior lighting explain
what the body computer (J519) is supposed to do: terminal 58s/58st/58d dimming, when the switch
lighting is on, the 30-minute timeout after ignition off. They confirm the switch's lighting is
controlled over the bus instead of a wire, but don't give the message layout.
