#include "Ds3231.h"

#include "../Config.h"
#include "../logic/Bcd.h"
#include "../logic/CivilTime.h"

namespace {

TwoWire* wire = nullptr;

const uint8_t REG_TIME   = 0x00;
const uint8_t REG_STATUS = 0x0F;
const uint8_t STATUS_OSF = 0x80;

bool readRegs(uint8_t reg, uint8_t* buf, uint8_t len) {
  if (!wire) return false;
  wire->beginTransmission(DS3231_ADDRESS);
  wire->write(reg);
  if (wire->endTransmission() != 0) return false;
  if (wire->requestFrom((int)DS3231_ADDRESS, (int)len) != len) return false;
  for (uint8_t i = 0; i < len; i++) buf[i] = (uint8_t)wire->read();
  return true;
}

bool writeRegs(uint8_t reg, const uint8_t* buf, uint8_t len) {
  if (!wire) return false;
  wire->beginTransmission(DS3231_ADDRESS);
  wire->write(reg);
  for (uint8_t i = 0; i < len; i++) wire->write(buf[i]);
  return wire->endTransmission() == 0;
}

}

namespace Ds3231 {

bool begin(TwoWire& bus) {
  wire = &bus;
  uint8_t status;
  return readRegs(REG_STATUS, &status, 1);
}

bool readIdentity(uint8_t& status, uint8_t& tempMsb, uint8_t& tempLsb) {
  uint8_t r[4];   // 0x0F..0x12
  if (!readRegs(REG_STATUS, r, 4)) return false;
  status = r[0];
  tempMsb = r[2];
  tempLsb = r[3];
  return true;
}

bool read(uint32_t& unixTime) { return readTime(unixTime) == RtcRead::Ok; }

RtcRead readTime(uint32_t& unixTime) {
  uint8_t status;
  if (!readRegs(REG_STATUS, &status, 1)) return RtcRead::Bus;
  if (status & STATUS_OSF) return RtcRead::Stopped;

  uint8_t r[7];
  if (!readRegs(REG_TIME, r, 7)) return RtcRead::Bus;

  CivilTime t;
  t.second = fromBcd(r[0] & 0x7F);
  t.minute = fromBcd(r[1] & 0x7F);
  t.hour   = fromBcd(r[2] & 0x3F);         // 24-hour mode
  t.day    = fromBcd(r[4] & 0x3F);
  t.month  = fromBcd(r[5] & 0x1F);
  t.year   = 2000 + fromBcd(r[6]);

  unixTime = civilToUnix(t);
  return RtcRead::Ok;
}

bool write(uint32_t unixTime) {
  CivilTime t = unixToCivil(unixTime);
  if (t.year < 2000 || t.year > 2099) return false;

  uint8_t r[7];
  r[0] = toBcd(t.second);
  r[1] = toBcd(t.minute);
  r[2] = toBcd(t.hour);
  r[3] = 1;
  r[4] = toBcd(t.day);
  r[5] = toBcd(t.month);
  r[6] = toBcd((uint8_t)(t.year - 2000));
  if (!writeRegs(REG_TIME, r, 7)) return false;

  uint8_t status;
  if (!readRegs(REG_STATUS, &status, 1)) return false;
  status &= (uint8_t)~STATUS_OSF;
  return writeRegs(REG_STATUS, &status, 1);
}

}
