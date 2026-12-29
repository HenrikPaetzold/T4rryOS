#include "../t4rryos/src/logic/CivilTime.cpp"
#include "../t4rryos/src/drivers/Pcf8563.cpp"

#include <cstring>

#include "test_framework.h"

namespace {

CivilTime make(int y, uint8_t mo, uint8_t d, uint8_t h, uint8_t mi, uint8_t s) {
  CivilTime t;
  t.year = y; t.month = mo; t.day = d; t.hour = h; t.minute = mi; t.second = s;
  return t;
}

}

int main() {
  uint8_t r[PCF8563_REG_COUNT];
  CivilTime t;

  {
    const uint8_t want[] = {0x00, 0x00, 0x56, 0x34, 0x12, 0x27, 0x00, 0x11, 0x26};
    CHECK(pcf8563Encode(make(2026, 11, 27, 12, 34, 56), r));
    CHECK(std::memcmp(r, want, sizeof(want)) == 0);
  }

  {
    const CivilTime cases[] = {
      make(2000, 1, 1, 0, 0, 0),     make(2000, 2, 29, 12, 0, 0),
      make(2026, 9, 30, 23, 59, 59), make(2026, 10, 1, 0, 0, 0),
      make(2028, 2, 29, 19, 9, 10),  make(2099, 12, 31, 23, 59, 59),
    };
    for (const CivilTime& c : cases) {
      CHECK(pcf8563Encode(c, r));
      CHECK(pcf8563Decode(r, t));
      CHECK(civilToUnix(t) == civilToUnix(c));
    }
  }

  // VL, STOP or TEST1: no time. TESTC does not matter.
  pcf8563Encode(make(2026, 12, 27, 8, 0, 59), r);
  r[2] |= 0x80;
  CHECK(!pcf8563Decode(r, t));
  r[2] &= 0x7F;
  r[0] = 0x20;
  CHECK(!pcf8563Decode(r, t));
  r[0] = 0x80;
  CHECK(!pcf8563Decode(r, t));
  r[0] = 0x5F;
  r[1] = 0xFF;
  CHECK(pcf8563Decode(r, t));
  std::memset(r, 0xFF, sizeof(r));
  CHECK(pcf8563Encode(make(2026, 12, 27, 8, 0, 59), r) && pcf8563Decode(r, t));

  r[3] |= 0x80;
  r[4] |= 0xC0;
  r[5] |= 0xC0;
  r[6] = 0xFF;
  r[7] |= 0x60;
  CHECK(pcf8563Decode(r, t));
  CHECK(civilToUnix(t) == civilToUnix(make(2026, 12, 27, 8, 0, 59)));

  // Century bit: clear for 20xx.
  CHECK(pcf8563Encode(make(2099, 12, 1, 0, 0, 0), r) && r[7] == 0x12 && r[8] == 0x99);
  r[7] = 0x81;
  r[8] = 0x00;
  CHECK(pcf8563Decode(r, t) && t.year == 2100 && t.month == 1);

  CHECK(!pcf8563Encode(make(1999, 12, 31, 23, 59, 59), r));
  CHECK(!pcf8563Encode(make(2100, 1, 1, 0, 0, 0), r));

  // Clock output off, time untouched
  {
    TwoWire bus;
    CHECK(!Pcf8563::begin(bus));
    bus.address = PCF8563_ADDRESS;
    bus.regs[PCF8563_REG_CLKOUT] = 0x80;
    pcf8563Encode(make(2026, 12, 27, 8, 0, 59), bus.regs);
    CHECK(Pcf8563::begin(bus) && bus.regs[PCF8563_REG_CLKOUT] == 0x00);
    uint32_t unix;
    CHECK(Pcf8563::readTime(unix) == RtcRead::Ok && unix == civilToUnix(make(2026, 12, 27, 8, 0, 59)));
    CHECK(Pcf8563::write(unix + 1) && bus.regs[2] == 0x00 && bus.regs[3] == 0x01);
  }

  TEST_MAIN_END();
}
