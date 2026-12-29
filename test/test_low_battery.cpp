#include "../t4rryos/src/logic/LowBattery.h"

#include "test_framework.h"

int main() {
  {
    LowBattery b;
    b.update(true, 20.1f, 20.0f, false, 13.0f);
    CHECK(!b.reserve);
    b.update(true, 20.0f, 20.0f, false, 13.0f);
    CHECK(b.reserve && !b.cutoff);
    b.update(true, 21.9f, 20.0f, false, 13.0f);
    CHECK(b.reserve);
    b.update(true, 22.0f, 20.0f, false, 13.0f);
    CHECK(!b.reserve);
  }
  {
    // Unknown charge: only the voltage counts.
    LowBattery b;
    b.update(false, 10.0f, 20.0f, true, 12.0f);
    CHECK(!b.reserve && b.cutoff);
    // A load above the current limit ends bpWarning, not the fault.
    b.update(false, 10.0f, 20.0f, false, 11.9f);
    CHECK(b.cutoff);
    b.update(false, 10.0f, 20.0f, false, NAN);
    CHECK(b.cutoff);
    b.update(false, 10.0f, 20.0f, false, 13.3f);
    CHECK(!b.cutoff);
  }
  TEST_MAIN_END();
}
