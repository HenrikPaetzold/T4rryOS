#include "../t4rryos/src/logic/SoftClock.h"

#include "test_framework.h"

int main() {
  SoftClock c;
  CHECK(!c.valid());

  c.set(1800000000UL, 5000);
  CHECK(c.valid());
  CHECK(c.now(5999) == 1800000000UL);
  CHECK(c.now(6000) == 1800000001UL);
  CHECK(c.now(65500) == 1800000060UL);    // fractions carried

  // Across the millis() wrap.
  SoftClock w;
  w.set(1000, 0xFFFFFFFFUL - 1800000UL);
  CHECK(w.now((uint32_t)(0xFFFFFFFFUL - 1800000UL + 7200000UL)) == 1000 + 7200);

  c.clear();
  CHECK(!c.valid());

  TEST_MAIN_END();
}
