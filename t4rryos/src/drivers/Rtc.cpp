#include "Rtc.h"

#include "Ds3231.h"
#include "Pcf8563.h"
#include "../logic/ChipId.h"

namespace {

enum class Chip : uint8_t { None, Ds3231, Pcf8563 };
Chip chip = Chip::None;

}

namespace Rtc {

bool begin(TwoWire& bus) {
  if (Ds3231::begin(bus)) chip = Chip::Ds3231;
  else if (Pcf8563::begin(bus)) chip = Chip::Pcf8563;
  else chip = Chip::None;
  return chip != Chip::None;
}

bool identified(int32_t& a, int32_t& b) {
  if (chip != Chip::Ds3231) return true;
  uint8_t status, tempMsb, tempLsb;
  if (!Ds3231::readIdentity(status, tempMsb, tempLsb)) return true;
  a = status;
  b = (tempMsb << 8) | tempLsb;
  return ds3231Identified(status, tempMsb, tempLsb);
}

RtcRead readTime(uint32_t& unixTime) {
  if (chip == Chip::Ds3231) return Ds3231::readTime(unixTime);
  if (chip == Chip::Pcf8563) return Pcf8563::readTime(unixTime);
  return RtcRead::Bus;
}

bool write(uint32_t unixTime) {
  if (chip == Chip::Ds3231) return Ds3231::write(unixTime);
  if (chip == Chip::Pcf8563) return Pcf8563::write(unixTime);
  return false;
}

}
