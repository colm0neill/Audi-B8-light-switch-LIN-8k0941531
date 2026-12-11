# ESP32 example

A complete LIN master for the switch: reads the knob, fog buttons and brightness wheel, and lights
the switch's lamps the way the car does (see the [guide](../../docs/implementation-guide.md)).

## Build and flash

With [PlatformIO](https://platformio.org):

```bash
pio run -e esp32s3 -t upload
pio device monitor
```

Use `-e esp32dev` for a classic ESP32. Pins are set at the top of `src/main.cpp`.

## Use

- The serial monitor prints the knob position and fog state as they change.
- Type `night` or `day` and press Enter to switch the lamp behaviour. Or set `NIGHT_PIN` to a pin
  that goes low when it's dark (a switch, or a light sensor's output).
- You can use both: whichever changed last wins. A typed `day` or `night` holds until the pin next
  changes state. Serial input is read without blocking, so it never delays the LIN schedule.
- With the knob at OFF and `night`, only the centre symbol is lit; turn the brightness wheel to dim
  everything together.
