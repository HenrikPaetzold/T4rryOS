#pragma once

#include <stdint.h>

// Die ID in bits 15:4. An INA226 has the same address but no CHARGE register.
inline bool ina228Identified(uint16_t manufacturer, uint16_t deviceId) {
  return manufacturer == 0x5449 && (deviceId >> 4) == 0x228;
}

// No ID register: status bits 6:4 and temperature LSB bits 5:0 read 0.
inline bool ds3231Identified(uint8_t status, uint8_t tempMsb, uint8_t tempLsb) {
  const int8_t c = (int8_t)tempMsb;
  return (status & 0x70) == 0 && (tempLsb & 0x3F) == 0 && c >= -40 && c <= 85;
}
