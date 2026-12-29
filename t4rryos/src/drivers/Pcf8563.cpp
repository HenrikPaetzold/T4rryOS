#include "Pcf8563.h"

#include "../Config.h"
#include "../logic/CivilTime.h"
#include "../logic/Pcf8563Regs.h"

namespace {

TwoWire* wire = nullptr;

// One access for all time registers (data sheet 8.5).
bool readAll(uint8_t* r) {
  if (!wire) return false;
  wire->beginTransmission(PCF8563_ADDRESS);
  wire->write((uint8_t)0x00);
  if (wire->endTransmission() != 0) return false;
  if (wire->requestFrom((int)PCF8563_ADDRESS, (int)PCF8563_REG_COUNT) != PCF8563_REG_COUNT) return false;
  for (uint8_t i = 0; i < PCF8563_REG_COUNT; i++) r[i] = (uint8_t)wire->read();
  return true;
}

}

namespace Pcf8563 {

bool begin(TwoWire& bus) {
  wire = &bus;
  uint8_t r[PCF8563_REG_COUNT];
  if (!readAll(r)) return false;
  // Up to 0.45 uA from the cell.
  wire->beginTransmission(PCF8563_ADDRESS);
  wire->write(PCF8563_REG_CLKOUT);
  wire->write(PCF8563_CLKOUT_OFF);
  wire->endTransmission();
  return true;
}

RtcRead readTime(uint32_t& unixTime) {
  uint8_t r[PCF8563_REG_COUNT];
  if (!readAll(r)) return RtcRead::Bus;

  CivilTime t;
  if (!pcf8563Decode(r, t)) return RtcRead::Stopped;
  unixTime = civilToUnix(t);
  return RtcRead::Ok;
}

bool write(uint32_t unixTime) {
  uint8_t r[PCF8563_REG_COUNT];
  if (!wire || !pcf8563Encode(unixToCivil(unixTime), r)) return false;
  wire->beginTransmission(PCF8563_ADDRESS);
  wire->write((uint8_t)0x00);
  for (uint8_t i = 0; i < PCF8563_REG_COUNT; i++) wire->write(r[i]);
  return wire->endTransmission() == 0;
}

}
