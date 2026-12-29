#include "../t4rryos/src/logic/ChargeLogic.cpp"

#include <cmath>

#include "../t4rryos/src/Config.h"
#include "test_framework.h"

namespace {

const unsigned long kOnDelayMs = 2000;
const unsigned long kMinOffMs = 2000;

}

int main() {
  {
    ChargeLogicState s;
    ChargeDecision d = updateChargeState(s, true, 3.0f, 0, kOnDelayMs, kMinOffMs);
    CHECK(!s.chargeEnabled);
    CHECK(d.coldWarning);
    CHECK(!d.onDelayActive);
  }

  {
    ChargeLogicState s;
    ChargeDecision d = updateChargeState(s, true, 9.0f, 1000, kOnDelayMs, kMinOffMs);
    CHECK(!s.chargeEnabled);
    CHECK(d.onDelayActive);
    CHECK(d.waitRemainingMs == kOnDelayMs);

    d = updateChargeState(s, true, 9.0f, 1000 + kOnDelayMs - 1, kOnDelayMs, kMinOffMs);
    CHECK(!s.chargeEnabled);
    CHECK(d.onDelayActive);

    d = updateChargeState(s, true, 9.0f, 1000 + kOnDelayMs, kOnDelayMs, kMinOffMs);
    CHECK(s.chargeEnabled);
    CHECK(!d.onDelayActive);
  }

  {
    ChargeLogicState s;
    s.chargeEnabled = true;
    ChargeDecision d = updateChargeState(s, true, 6.0f, 10000, kOnDelayMs, kMinOffMs);
    CHECK(s.chargeEnabled);
    CHECK(!d.coldWarning);

    d = updateChargeState(s, true, 4.0f, 10100, kOnDelayMs, kMinOffMs);
    CHECK(!s.chargeEnabled);
    CHECK(s.offSince == 10100);
  }

  {
    ChargeLogicState s;
    s.chargeEnabled = true;
    updateChargeState(s, true, 4.0f, 10000, kOnDelayMs, kMinOffMs);
    CHECK(!s.chargeEnabled);

    ChargeDecision d = updateChargeState(s, true, 9.0f, 11000, kOnDelayMs, kMinOffMs);
    CHECK(!s.chargeEnabled);
    CHECK(d.minOffActive);
    CHECK(d.waitRemainingMs == kMinOffMs - 1000);

    d = updateChargeState(s, true, 9.0f, 12000, kOnDelayMs, kMinOffMs);
    CHECK(!d.minOffActive);
    CHECK(d.onDelayActive);

    d = updateChargeState(s, true, 9.0f, 12000 + kOnDelayMs, kOnDelayMs, kMinOffMs);
    CHECK(s.chargeEnabled);
  }

  {
    ChargeLogicState s;
    s.chargeEnabled = true;
    ChargeDecision d = updateChargeState(s, true, 46.0f, 0, kOnDelayMs, kMinOffMs);
    CHECK(!s.chargeEnabled);
    CHECK(s.highTempLockout);
    CHECK(d.highWarning);

    d = updateChargeState(s, true, 43.0f, 1000, kOnDelayMs, kMinOffMs);
    CHECK(s.highTempLockout);
    CHECK(d.highWarning);
    CHECK(!d.coldWarning);

    d = updateChargeState(s, true, 41.0f, 2000, kOnDelayMs, kMinOffMs);
    CHECK(!s.highTempLockout);
    CHECK(!d.highWarning);
  }

  {
    ChargeLogicState s;
    s.chargeEnabled = true;
    s.aboveOnSince = 5000;
    ChargeDecision d = updateChargeState(s, false, 0.0f, 6000, kOnDelayMs, kMinOffMs);
    CHECK(!s.chargeEnabled);
    CHECK(s.offSince == 6000);
    CHECK(s.aboveOnSince == 0);
    CHECK(!d.coldWarning);
    CHECK(!d.highWarning);
  }

  {
    OutputGuardState g;
    unsigned long wait = 0;
    CHECK(guardOutput(g, true, 1000, kMinOffMs, wait));        // first on: no hold
    CHECK(!guardOutput(g, false, 2000, kMinOffMs, wait));
    CHECK(!guardOutput(g, true, 3000, kMinOffMs, wait));
    CHECK(wait == kMinOffMs - 1000);
    CHECK(guardOutput(g, true, 2000 + kMinOffMs, kMinOffMs, wait));
    CHECK(wait == 0);
  }

  // No reading yet is no fault.
  {
    bool settled = sensorSettled(false, false, 0);
    CHECK(!settled);
    CHECK(!temperatureHarmful(settled, false, NAN, false));
    CHECK(!sensorSettled(false, false, SENSOR_SETTLE_MS));
    CHECK(sensorSettled(false, false, SENSOR_SETTLE_MS + 1));
    settled = sensorSettled(false, true, 10000);
    CHECK(settled);
    CHECK(sensorSettled(settled, false, 11000));               // lost again
    CHECK(temperatureHarmful(true, false, NAN, false));
    CHECK(temperatureHarmful(true, true, T_OFF - 0.1f, false));
    CHECK(temperatureHarmful(true, true, T_HIGH_ON, true));
    CHECK(!temperatureHarmful(true, true, T_OFF, false));
  }

  TEST_MAIN_END();
}
