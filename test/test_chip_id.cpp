#include "../t4rryos/src/logic/ChipId.h"

#include "test_framework.h"

int main() {
  // 0x226 is the INA226.
  CHECK(ina228Identified(0x5449, 0x2281));
  CHECK(ina228Identified(0x5449, 0x2280));
  CHECK(!ina228Identified(0x5449, 0x2260));
  CHECK(!ina228Identified(0x0000, 0x2281));
  CHECK(!ina228Identified(0xFFFF, 0xFFFF));

  // 25.25 C, -40 C, 85 C
  CHECK(ds3231Identified(0x00, 25, 0x40));
  CHECK(ds3231Identified(0x8F, (uint8_t)-40, 0xC0));
  CHECK(ds3231Identified(0x00, 85, 0x00));

  // Unused bits set, out of range, all ones
  CHECK(!ds3231Identified(0x10, 25, 0x00));
  CHECK(!ds3231Identified(0x00, 25, 0x01));
  CHECK(!ds3231Identified(0x00, 86, 0x00));
  CHECK(!ds3231Identified(0x00, (uint8_t)-41, 0x00));
  CHECK(!ds3231Identified(0xFF, 0xFF, 0xFF));

  TEST_MAIN_END();
}
