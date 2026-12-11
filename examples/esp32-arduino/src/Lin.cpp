#include "Lin.h"

LinMaster::LinMaster(HardwareSerial &uart, int rxPin, int txPin, int enPin, uint32_t baud)
    : uart_(uart), rx_(rxPin), tx_(txPin), en_(enPin), baud_(baud) {}

void LinMaster::begin() {
  if (en_ >= 0) {
    // The TLE7259-3 only enters normal mode on a rising edge of EN. If the 12 V supply comes up
    // after the board, cycle EN again (see the guide).
    pinMode(en_, OUTPUT);
    digitalWrite(en_, LOW);
    delay(2);
    digitalWrite(en_, HIGH);
    delay(2);
  }
  uart_.begin(baud_, SERIAL_8N1, rx_, tx_);
  delay(5);
  while (uart_.available()) uart_.read();
}

uint8_t LinMaster::protectedId(uint8_t id) {
  id &= 0x3F;
  uint8_t p0 = ((id >> 0) ^ (id >> 1) ^ (id >> 2) ^ (id >> 4)) & 1;
  uint8_t p1 = ~((id >> 1) ^ (id >> 3) ^ (id >> 4) ^ (id >> 5)) & 1;
  return id | (p0 << 6) | (p1 << 7);
}

uint8_t LinMaster::checksum(uint8_t pid, const uint8_t *data, int len) {
  uint16_t sum = pid;
  for (int i = 0; i < len; i++) {
    sum += data[i];
    if (sum > 0xFF) sum -= 0xFF;  // add the carry back in
  }
  return ~sum & 0xFF;
}

void LinMaster::sendHeader(uint8_t pid) {
  while (uart_.available()) uart_.read();
  // Break: 0x00 at half speed holds the bus dominant for 9 bits at 9600 = 937 us, longer than
  // the 13 bits at 19200 (677 us) LIN asks for. Its stop bit is the break delimiter.
  uart_.updateBaudRate(baud_ / 2);
  uart_.write((uint8_t)0x00);
  uart_.flush();
  uart_.updateBaudRate(baud_);
  uart_.write((uint8_t)0x55);  // sync
  uart_.write(pid);
  uart_.flush();
}

int LinMaster::request(uint8_t id, uint8_t *data, int expectedLen) {
  uint8_t pid = protectedId(id);
  sendHeader(pid);

  // The transceiver echoes everything on the bus, our own header included. Read for up to 15 ms,
  // then find the answer after our 0x55, PID.
  uint8_t buf[24];
  int n = 0, start = -1;
  for (uint32_t t = millis(); millis() - t < 15 && n < (int)sizeof buf;) {
    while (uart_.available() && n < (int)sizeof buf) buf[n++] = uart_.read();
    if (start < 0)
      for (int i = 0; i + 1 < n; i++)
        if (buf[i] == 0x55 && buf[i + 1] == pid) {
          start = i + 2;
          break;
        }
    if (start >= 0 && n - start >= expectedLen + 1) break;  // data and checksum are in
    delayMicroseconds(200);
  }
  if (start < 0 || n - start < expectedLen + 1) return 0;
  const uint8_t *d = buf + start;
  if (d[expectedLen] != checksum(pid, d, expectedLen)) return 0;
  memcpy(data, d, expectedLen);
  return expectedLen;
}

void LinMaster::publish(uint8_t id, const uint8_t *data, int len) {
  uint8_t pid = protectedId(id);
  sendHeader(pid);
  uart_.write(data, len);
  uart_.write(checksum(pid, data, len));
  uart_.flush();
  delay(1);
  while (uart_.available()) uart_.read();  // our own echo
}
