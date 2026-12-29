#include "ChargeLogic.h"

#include "../Config.h"

ChargeDecision updateChargeState(ChargeLogicState& state, bool valid, float t, uint32_t now,
                                unsigned long onDelayMs, unsigned long minOffMs) {
  ChargeDecision decision;

  if (!valid) {
    if (state.chargeEnabled) {
      state.chargeEnabled = false;
      state.offSince = now;
    }
    state.aboveOnSince = 0;
    return decision;
  }

  if (t > T_HIGH_OFF) {
    state.highTempLockout = true;
  } else if (t < T_HIGH_ON) {
    state.highTempLockout = false;
  }

  decision.highWarning = state.highTempLockout;

  if (state.chargeEnabled) {
    if (t < T_OFF || state.highTempLockout) {
      state.chargeEnabled = false;
      state.offSince = now;
      state.aboveOnSince = 0;
    }
    return decision;
  }

  decision.minOffActive = (state.offSince != 0) && (now - state.offSince < minOffMs);

  if (decision.minOffActive) {
    state.aboveOnSince = 0;
    decision.waitRemainingMs = minOffMs - (now - state.offSince);
    return decision;
  }

  if (state.highTempLockout) {
    state.aboveOnSince = 0;
    decision.highWarning = true;
    return decision;
  }

  if (t > T_ON) {
    if (state.aboveOnSince == 0) state.aboveOnSince = now;

    unsigned long elapsedAbove = now - state.aboveOnSince;

    if (elapsedAbove >= onDelayMs) {
      state.chargeEnabled = true;
      state.aboveOnSince = 0;
    } else {
      decision.onDelayActive = true;
      decision.waitRemainingMs = onDelayMs - elapsedAbove;
    }
    return decision;
  }

  state.aboveOnSince = 0;
  decision.coldWarning = true;
  return decision;
}

bool guardOutput(OutputGuardState& s, bool want, uint32_t now, unsigned long minOffMs,
                 unsigned long& waitMs) {
  waitMs = 0;
  if (!want) {
    if (s.on) {
      s.on = false;
      s.offSince = now ? now : 1;
    }
    return false;
  }
  if (!s.on && s.offSince != 0 && now - s.offSince < minOffMs) {
    waitMs = minOffMs - (now - s.offSince);
    return false;
  }
  s.on = true;
  return true;
}

bool sensorSettled(bool before, bool valid, uint32_t upMs) {
  return before || valid || upMs > SENSOR_SETTLE_MS;
}

bool temperatureHarmful(bool settled, bool valid, float t, bool highTempLockout) {
  return settled && (!valid || t < T_OFF || highTempLockout);
}
