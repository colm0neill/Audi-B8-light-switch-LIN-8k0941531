#pragma once
// A minimal LIN 2.x master on a hardware UART, for a transceiver such as the TLE7259-3 (MikroE
// LIN Click). No library needed: the break is sent as a 0x00 byte at half the baud rate.

#include <Arduino.h>

class LinMaster {
 public:
  // enPin: the transceiver's enable (high = on), or -1 if it's tied high.
  LinMaster(HardwareSerial &uart, int rxPin, int txPin, int enPin, uint32_t baud = 19200);

  void begin();

  // Sends a header for `id` and reads the slave's answer into `data` (up to 8 bytes).
  // Returns the number of data bytes, or 0 if nothing answered or the checksum was wrong.
  int request(uint8_t id, uint8_t *data, int expectedLen);

  // Sends a whole frame as master: header, data, enhanced checksum.
  void publish(uint8_t id, const uint8_t *data, int len);

  static uint8_t protectedId(uint8_t id);
  static uint8_t checksum(uint8_t pid, const uint8_t *data, int len);  // enhanced

 private:
  void sendHeader(uint8_t pid);

  HardwareSerial &uart_;
  int rx_, tx_, en_;
  uint32_t baud_;
};
