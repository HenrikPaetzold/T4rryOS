#include "../t4rryos/src/logic/Ignition.cpp"

#include "test_framework.h"

static bool near(float a, float b) { return fabsf(a - b) < 0.05f; }

int main() {
  // 4.7k over 470R divides by 11; full scale 36.3 V
  CHECK(near(ignitionVolts(0), 0.0f));
  CHECK(near(ignitionVolts(IGN_ADC_FULL_SCALE), 36.3f));
  CHECK(near(ignitionVolts(1626), 14.4f));   // 1.31 V at the pin

  IgnitionState s;
  CHECK(!updateIgnition(s, 0.0f));
  CHECK(!updateIgnition(s, IGN_ON_V - 0.1f));
  CHECK(updateIgnition(s, 12.6f));

  CHECK(updateIgnition(s, IGN_OFF_V + 0.5f));
  CHECK(updateIgnition(s, 14.2f));

  CHECK(!updateIgnition(s, 0.3f));
  CHECK(!updateIgnition(s, IGN_OFF_V + 0.5f));

  // No reading counts as off.
  CHECK(updateIgnition(s, 13.0f));
  CHECK(!updateIgnition(s, NAN));

  TEST_MAIN_END();
}
