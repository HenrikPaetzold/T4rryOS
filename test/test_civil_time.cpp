#include "../t4rryos/src/logic/CivilTime.cpp"

#include "test_framework.h"

namespace {

CivilTime make(int y, uint8_t mo, uint8_t d, uint8_t h, uint8_t mi, uint8_t s) {
  CivilTime t;
  t.year = y; t.month = mo; t.day = d; t.hour = h; t.minute = mi; t.second = s;
  return t;
}

bool sameCivil(const CivilTime& a, const CivilTime& b) {
  return a.year == b.year && a.month == b.month && a.day == b.day &&
         a.hour == b.hour && a.minute == b.minute && a.second == b.second;
}

}

int main() {
  CHECK(civilToUnix(make(1970, 1, 1, 0, 0, 0)) == 0UL);
  CHECK(civilToUnix(make(2000, 1, 1, 0, 0, 0)) == 946684800UL);
  CHECK(civilToUnix(make(2038, 1, 19, 3, 14, 7)) == 2147483647UL);

  {
    const CivilTime cases[] = {
      make(1970, 1, 1, 0, 0, 0),
      make(2000, 2, 29, 12, 0, 0),    // divisible by 400
      make(2024, 2, 29, 23, 59, 59),
      make(2026, 9, 28, 14, 35, 2),
      make(2026, 12, 31, 23, 59, 59),
      make(2027, 1, 1, 0, 0, 0),
      make(2100, 3, 1, 0, 0, 0),      // 2100 is not a leap year
    };
    for (const CivilTime& c : cases) {
      CHECK(sameCivil(unixToCivil(civilToUnix(c)), c));
    }
  }

  {
    uint32_t feb28 = civilToUnix(make(2100, 2, 28, 0, 0, 0));
    CivilTime next = unixToCivil(feb28 + 86400UL);
    CHECK(next.month == 3 && next.day == 1);
  }

  {
    uint32_t t = civilToUnix(make(2026, 6, 15, 23, 59, 59));
    CivilTime n = unixToCivil(t + 1);
    CHECK(n.day == 16 && n.hour == 0 && n.minute == 0 && n.second == 0);
  }

  // 2026: 29 March, 25 October.
  {
    uint32_t start = civilToUnix(make(2026, 3, 29, 1, 0, 0));
    uint32_t end = civilToUnix(make(2026, 10, 25, 1, 0, 0));
    CHECK(!euSummerTime(start - 1) && euSummerTime(start));
    CHECK(euSummerTime(end - 1) && !euSummerTime(end));
    CHECK(euSummerTime(civilToUnix(make(2027, 3, 28, 1, 0, 0))));    // 2027: 28 March
    CHECK(!euSummerTime(civilToUnix(make(2027, 3, 28, 0, 59, 59))));
    // 21:00 local: 20:00 UTC in winter, 19:00 in summer
    CHECK(unixToCivil(toLocal(civilToUnix(make(2026, 1, 10, 20, 0, 0)), 4, true)).hour == 21);
    CHECK(unixToCivil(toLocal(civilToUnix(make(2026, 7, 10, 19, 0, 0)), 4, true)).hour == 21);
    CHECK(unixToCivil(toLocal(civilToUnix(make(2026, 7, 10, 19, 0, 0)), 4, false)).hour == 20);
    CHECK(unixToCivil(toLocal(civilToUnix(make(2026, 7, 10, 3, 0, 0)), -20, false)).hour == 22);
  }

  TEST_MAIN_END();
}
