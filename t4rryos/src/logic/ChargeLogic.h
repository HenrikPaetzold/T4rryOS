#pragma once

#include <Arduino.h>

struct ChargeLogicState {
  bool chargeEnabled = false;
  bool highTempLockout = false;
  uint32_t aboveOnSince = 0;
  uint32_t offSince = 0;
};

struct ChargeDecision {
  bool minOffActive = false;
  bool onDelayActive = false;
  bool coldWarning = false;
  bool highWarning = false;
  unsigned long waitRemainingMs = 0;
};

// On again minOffMs after the last off.
struct OutputGuardState {
  bool on = false;
  uint32_t offSince = 0;   // 0 = never switched off
};

bool guardOutput(OutputGuardState& s, bool want, uint32_t now, unsigned long minOffMs,
                 unsigned long& waitMs);

ChargeDecision updateChargeState(ChargeLogicState& state, bool valid, float t, uint32_t now,
                                 unsigned long onDelayMs, unsigned long minOffMs);

bool sensorSettled(bool before, bool valid, uint32_t upMs);

// Also when the sensor has failed.
bool temperatureHarmful(bool settled, bool valid, float t, bool highTempLockout);
