#include "SocLogic.h"

#include <math.h>

namespace {

float clampf(float v, float lo, float hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

double clampd(double v, double lo, double hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

float percentOf(float remainingAh, float capacityAh) {
  if (capacityAh <= 0.0f) return 0.0f;
  return clampf(remainingAh / capacityAh * 100.0f, 0.0f, 100.0f);
}

SocResult publish(const SocState& state, const SocParams& params, bool justSynced) {
  SocResult result;
  result.remainingAh = (float)state.remainingAh;
  result.socPercent = percentOf((float)state.remainingAh, params.capacityAh);
  result.synced = state.synced;
  result.estimateStale = state.estimateStale;
  result.unknown = state.unknown;
  result.justSynced = justSynced;
  result.implausible = state.implausible;
  return result;
}

}

// 12 V LFP; flat between 20 and 90 % (13.0-13.3 V).
float socFromRestingVoltage(float voltage) {
  static const float kVolts[]   = {10.0f, 12.8f, 13.0f, 13.1f, 13.2f, 13.3f, 13.4f, 13.6f};
  static const float kPercent[] = { 0.0f, 10.0f, 20.0f, 40.0f, 70.0f, 90.0f, 99.0f, 100.0f};
  const int count = sizeof(kVolts) / sizeof(kVolts[0]);

  if (voltage <= kVolts[0]) return kPercent[0];
  if (voltage >= kVolts[count - 1]) return kPercent[count - 1];

  for (int i = 1; i < count; i++) {
    if (voltage <= kVolts[i]) {
      float frac = (voltage - kVolts[i - 1]) / (kVolts[i] - kVolts[i - 1]);
      return kPercent[i - 1] + frac * (kPercent[i] - kPercent[i - 1]);
    }
  }

  return kPercent[count - 1];
}

SocResult updateSoc(SocState& state, const SocSample& sample, const SocParams& params) {
  if (!sample.valid) {
    state.estimateStale = true;
    state.chargedSince = 0;
    state.restingSince = 0;
    return publish(state, params, false);
  }

  float clampedAh = 0.0f;
  bool ocvChecked = false, ocvReinit = false;
  float ocvPercentSeen = 0.0f, beforePercent = 0.0f;

  if (!state.initialized) {
    state.remainingAh = clampf(socFromRestingVoltage(sample.voltage) / 100.0f * params.capacityAh,
                                0.0f, params.capacityAh);
    state.initialized = true;
    state.estimateStale = true;
    state.unknown = true;
  } else {
    double delta = sample.chargeDeltaAh;
    if (delta > 0.0) delta *= params.chargeEfficiency;
    double raw = state.remainingAh + delta - sample.unseenAh;
    state.remainingAh = clampd(raw, 0.0, params.capacityAh);
    clampedAh = (float)(raw - state.remainingAh);
  }

  bool justSynced = false;

  bool chargedNow = sample.voltage >= params.chargedVoltage &&
                    sample.current > 0.0f &&
                    sample.current < params.tailCurrentA;

  if (chargedNow) {
    if (state.chargedSince == 0) state.chargedSince = sample.nowMs;

    // Once per charge session: it writes to flash.
    if (!state.syncedThisCharge &&
        sample.nowMs - state.chargedSince >= params.chargedDetectMs) {
      state.remainingAh = params.capacityAh;
      state.synced = true;
      state.estimateStale = false;
      state.unknown = false;
      state.implausible = false;
      state.syncedThisCharge = true;
      state.saveNow = true;
      justSynced = true;
    }
  } else {
    state.chargedSince = 0;
    state.syncedThisCharge = false;
  }

  // At rest, outside the flat band. A mismatch stops capping.
  bool restingNow = fabsf(sample.current) < params.restCurrentA;

  if (restingNow) {
    if (state.restingSince == 0) state.restingSince = sample.nowMs;

    if (sample.nowMs - state.restingSince >= params.restForOcvMs) {
      bool outsideFlatBand = sample.voltage < params.ocvTrustLowV ||
                             sample.voltage > params.ocvTrustHighV;
      if (outsideFlatBand) {
        float ocvPct = socFromRestingVoltage(sample.voltage);
        ocvPercentSeen = ocvPct;
        beforePercent = percentOf((float)state.remainingAh, params.capacityAh);
        if (!state.synced || state.estimateStale) {
          ocvReinit = true;
          state.remainingAh = clampf(ocvPct / 100.0f * params.capacityAh,
                                      0.0f, params.capacityAh);
          state.estimateStale = true;
          state.unknown = false;
        } else {
          ocvChecked = true;
          if (fabsf(beforePercent - ocvPct) > params.ocvTolerancePercent) {
            state.estimateStale = true;
            state.implausible = true;
          }
        }
      }
      state.restingSince = sample.nowMs;
    }
  } else {
    state.restingSince = 0;
  }

  SocResult r = publish(state, params, justSynced);
  r.ocvChecked = ocvChecked;
  r.ocvReinit = ocvReinit;
  r.ocvPercent = ocvPercentSeen;
  r.beforePercent = beforePercent;
  r.clampedAh = clampedAh;
  return r;
}

bool socSaveDue(bool storedPending, const SocState& state, float socPercent,
                float lastSavedPercent, uint32_t nowMs, uint32_t lastSaveMs,
                const SocParams& params) {
  if (storedPending || !state.initialized) return false;
  if (state.saveNow) return true;
  if (fabsf(socPercent - lastSavedPercent) < params.saveMinDeltaPercent) return false;
  return lastSaveMs == 0 || nowMs - lastSaveMs >= params.saveMinIntervalMs;
}
