#include "../t4rryos/src/Settings.h"

#include "test_framework.h"

int main() {
  // 0 stays "none" where allowed.
  Settings s;
  s.reservePercent = 99.0f;
  s.storageTargetPercent = 1.0f;
  s.manualDailyAh = 0.0f;
  s.batteryProtectCutoffV = 13.0f;
  clampSettings(s);
  CHECK(s.reservePercent == 40.0f);
  CHECK(s.storageTargetPercent == 40.0f);
  CHECK(s.manualDailyAh == 0.0f);
  CHECK(s.batteryProtectCutoffV == 12.5f);
  s.manualDailyAh = 1.0f;
  clampSettings(s);
  CHECK(s.manualDailyAh == 5.0f);

  for (int i = 0; i < SETTING_COUNT; i++)
    for (int j = i + 1; j < SETTING_COUNT; j++) CHECK(SETTING_SPECS[i].field != SETTING_SPECS[j].field);

  TEST_MAIN_END();
}
