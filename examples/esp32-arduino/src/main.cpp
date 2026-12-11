// Audi 8K0 941 531 light switch, driven from an ESP32 as LIN master.
//
// Reads the knob, fog buttons and brightness wheel (frame 0x0B) and lights the switch's own lamps
// (frame 0x0C) the way a B8 does. Day or night comes from NIGHT_PIN (pulled to ground = night)
// and/or from typing "day" / "night" on the serial monitor: whichever changed last wins. See docs/implementation-guide.md.

#include <Arduino.h>
#include "Lin.h"

// ---- Wiring: change these to suit your board -------------------------------------------------
constexpr int LIN_RX_PIN = 7;   // ESP receives  <- transceiver RxD (LIN Click "TX")
constexpr int LIN_TX_PIN = 15;  // ESP transmits -> transceiver TxD (LIN Click "RX")
constexpr int LIN_EN_PIN = 16;  // transceiver enable; -1 if tied high
constexpr int NIGHT_PIN = -1;   // optional: a switch or light sensor output, LOW = night

// true: the fogs only work with the lights on, and OFF cancels them (like a B8).
// false: the fogs work in every knob position, OFF included.
constexpr bool FOGS_NEED_LIGHTS = true;

constexpr uint8_t ID_STATUS = 0x0B;  // switch -> master
constexpr uint8_t ID_LAMPS = 0x0C;   // master -> switch
constexpr uint32_t POLL_MS = 100;

LinMaster lin(Serial1, LIN_RX_PIN, LIN_TX_PIN, LIN_EN_PIN);

enum Knob : uint8_t { KNOB_OFF = 0x01, KNOB_AUTO = 0x02, KNOB_SIDELIGHTS = 0x04, KNOB_DIPPED = 0x08 };

struct State {
  Knob knob = KNOB_OFF;
  uint8_t dimmer = 0xE4;  // brightness wheel, 0x80 (min) to 0xE4 (max)
  bool fogFront = false, fogRear = false;
  bool night = false;
  bool switchPresent = false;
} st;

// ---- Reading the switch ----------------------------------------------------------------------

void readSwitch(const uint8_t *d) {
  // Byte 1: the knob. Ignore anything that isn't a single detent (it's between positions).
  if (d[1] == KNOB_OFF || d[1] == KNOB_AUTO || d[1] == KNOB_SIDELIGHTS || d[1] == KNOB_DIPPED) {
    if (d[1] != st.knob) Serial.printf("knob %s\n", d[1] == KNOB_OFF ? "OFF" : d[1] == KNOB_AUTO ? "AUTO" : d[1] == KNOB_SIDELIGHTS ? "SIDELIGHTS" : "DIPPED");
    st.knob = (Knob)d[1];
  }

  // Byte 2: the fog buttons are only reported while held, so toggle on each press.
  static uint8_t lastButtons = 0;
  uint8_t buttons = d[2] & 0x03, pressed = buttons & ~lastButtons;
  lastButtons = buttons;
  bool fogAllowed = !FOGS_NEED_LIGHTS || st.knob != KNOB_OFF;
  if (pressed & 0x01) st.fogFront = !st.fogFront && fogAllowed;
  if (pressed & 0x02) st.fogRear = !st.fogRear && fogAllowed;
  if (!fogAllowed) st.fogFront = st.fogRear = false;  // OFF cancels both
  if (pressed) Serial.printf("fog front %d rear %d\n", st.fogFront, st.fogRear);

  // Byte 3: the brightness wheel.
  st.dimmer = d[3];
}

// ---- Driving the switch's lamps --------------------------------------------------------------
//
//   Knob     Day                      Night
//   OFF      dark                     centre symbol only
//   AUTO     AUTO yellow, green       red backlight, AUTO yellow, green
//   SIDE     green                    red backlight (AUTO red), green
//   DIPPED   green                    red backlight (AUTO red), green
//   "Green" is the lamp in the sidelight symbol: the lights are on.
//   Each fog lamp shows while that fog is on.

void buildLamps(uint8_t *d) {
  memset(d, 0, 6);

  // Brightness wheel as 0-100 %.
  int pct = constrain((int)st.dimmer - 0x80, 0, 100);

  // Red backlight, byte 3: bit 7 = every symbol, bits 0-6 = brightness.
  //   every symbol: 0x90 (dim) to 0xFF (full)        centre only: 0x30 to 0x7F
  uint8_t allLevel = 0x90 + pct * (0xFF - 0x90) / 100;
  uint8_t centreLevel = 0x30 + pct * (0x7F - 0x30) / 100;

  // Yellow and green, byte 2. By day: full. At night they'd outshine the red at full, so they hold
  // at 230 while the red comes down from full to 230, then dim with it on a curve that keeps them
  // looking as bright as the red through the middle of the wheel. (Tuned by eye on the bench.)
  float share = constrain((allLevel - 0x80) / (230.0f - 0x80), 0.0f, 1.0f);
  uint8_t nightStatus = (uint8_t)(230 * powf(share, 0.6f));

  if (st.knob == KNOB_AUTO) d[0] |= 0x01;  // AUTO yellow
  if (st.knob != KNOB_OFF) d[0] |= 0x02;   // green lights-on lamp
  if (st.fogFront) d[1] |= 0x01;
  if (st.fogRear) d[1] |= 0x02;
  // Byte 2 also sets the fog lamps' brightness, so it isn't zeroed at OFF: the AUTO and green bits
  // are already clear there, so only a fog lamp that's on can light.
  d[2] = st.night ? nightStatus : 0xFF;
  d[3] = !st.night ? 0 : st.knob == KNOB_OFF ? centreLevel : allLevel;
}

// ---- Day / night -----------------------------------------------------------------------------

// The pin only counts when it changes, so a typed "day" / "night" holds until the pin next flips
// (if you use both). Serial is read a character at a time, so a line without a newline can't stall
// the LIN schedule.
void readNight() {
  static int lastPin = -1;
  if (NIGHT_PIN >= 0) {
    int pin = digitalRead(NIGHT_PIN);
    if (pin != lastPin) {
      st.night = pin == LOW;
      lastPin = pin;
      Serial.printf("pin: %s\n", st.night ? "night" : "day");
    }
  }

  static char line[16];
  static uint8_t len = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') {
      if (len < sizeof line - 1) line[len++] = c;
      continue;
    }
    line[len] = 0;
    if (!strcmp(line, "day")) st.night = false;
    if (!strcmp(line, "night")) st.night = true;
    if (len) Serial.printf("%s\n", st.night ? "night" : "day");
    len = 0;
  }
}

// ---- Main loop -------------------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  if (NIGHT_PIN >= 0) pinMode(NIGHT_PIN, INPUT_PULLUP);
  lin.begin();
  Serial.println("Audi light switch master. Type \"day\" or \"night\".");
}

void loop() {
  static uint32_t lastPoll = 0, lastHeard = 0;
  readNight();
  if (millis() - lastPoll < POLL_MS) return;
  lastPoll = millis();

  uint8_t d[8];
  if (lin.request(ID_STATUS, d, 6) == 6) {
    if (!st.switchPresent) Serial.println("switch answering");
    st.switchPresent = true;
    lastHeard = millis();
    readSwitch(d);
  } else if (millis() - lastHeard > 1000) {
    if (st.switchPresent) Serial.println("switch silent");
    st.switchPresent = false;
    lastHeard = millis();
    lin.begin();  // re-arm the transceiver in case the 12 V came up after the ESP
  }

  // Always send the lamps, even with nothing changed: if 0x0C stops for a few seconds the switch
  // falls back to lighting every symbol by itself.
  uint8_t lamps[6];
  buildLamps(lamps);
  lin.publish(ID_LAMPS, lamps, sizeof lamps);
}
