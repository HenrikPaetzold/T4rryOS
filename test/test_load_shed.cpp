#include "../t4rryos/src/logic/LoadShed.cpp"

#include "test_framework.h"

static LoadShedInput soc(float percent) {
  LoadShedInput in;
  in.socUsable = true;
  in.socPercent = percent;
  in.reservePercent = 20.0f;
  in.volts = 13.1f;
  return in;
}

static LoadShedInput voltage(float v, bool warning = false) {
  LoadShedInput in;
  in.reservePercent = 20.0f;
  in.volts = v;
  in.bpWarning = warning;
  return in;
}

int main() {
  {
    LoadShed s;
    CHECK(s.update(soc(50.0f), 1000));
    CHECK(s.update(soc(20.0f), 2000));
    CHECK(!s.update(soc(19.9f), 3000));
    CHECK(!s.update(soc(24.9f), 4000));
    CHECK(s.update(soc(25.0f), 5000));
    CHECK(s.update(soc(21.0f), 6000));
  }
  {
    LoadShed s;
    CHECK(!s.update(soc(10.0f), 1000));
  }

  // Off until LOADS_DECIDE_MS, then by voltage
  {
    LoadShed s;
    CHECK(!s.update(voltage(13.0f), 1000));
    CHECK(!s.update(voltage(13.0f), LOADS_DECIDE_MS - 1));
    CHECK(s.update(voltage(13.0f), LOADS_DECIDE_MS));
    CHECK(!s.update(voltage(12.0f, true), 100000));
    CHECK(!s.update(voltage(12.5f), 110000));
    CHECK(!s.update(voltage(13.3f), 120000));
    CHECK(!s.update(voltage(13.0f), 130000));        // starts over
    CHECK(!s.update(voltage(13.3f), 140000));
    CHECK(!s.update(voltage(13.3f), 140000 + LOADS_ON_MS - 1));
    CHECK(s.update(voltage(13.3f), 140000 + LOADS_ON_MS));
  }

  // Across the millis() wrap.
  {
    LoadShed s;
    CHECK(!s.update(soc(10.0f), 0xFFFFF000u));
    CHECK(!s.update(voltage(13.3f), 0xFFFFF000u));
    CHECK(s.update(voltage(13.3f), 0xFFFFF000u + LOADS_ON_MS));
  }

  {
    LoadShed s;
    CHECK(s.update(voltage(NAN), LOADS_DECIDE_MS));
    CHECK(!s.update(soc(10.0f), 40000));
    CHECK(!s.update(voltage(NAN), 50000));
    CHECK(!s.update(voltage(NAN), 50000 + LOADS_ON_MS));
  }

  TEST_MAIN_END();
}
