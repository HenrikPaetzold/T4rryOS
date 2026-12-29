#include "../t4rryos/src/logic/PendingSettings.h"

#include "test_framework.h"

int main() {
  Settings stored = {};
  stored.reservePercent = 20.0f;
  stored.tripDays = 0;

  PendingSettings p;
  CHECK(p.base(stored, 0).reservePercent == 20.0f);

  Settings a = p.base(stored, 0);
  a.tripDays = 3;
  uint32_t s1 = p.push(a);
  Settings b = p.base(stored, 0);
  CHECK(b.tripDays == 3);
  b.reservePercent = 25.0f;
  uint32_t s2 = p.push(b);
  CHECK(s2 == s1 + 1);

  stored = a;
  CHECK(p.base(stored, s1).reservePercent == 25.0f);

  stored = b;
  stored.forceFullUntilSync = false;
  CHECK(&p.base(stored, s2) == &stored);

  TEST_MAIN_END();
}
