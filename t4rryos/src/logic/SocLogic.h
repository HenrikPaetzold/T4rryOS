#pragma once

#include <Arduino.h>

// No Config.h: tests vary the thresholds.

struct SocParams {
  float capacityAh = 100.0f;
  float chargedVoltage = 13.9f;
  float tailCurrentA = 3.0f;
  float chargeEfficiency = 0.99f;
  float restCurrentA = 0.5f;
  unsigned long chargedDetectMs = 0;
  unsigned long restForOcvMs = 0;
  float ocvTrustLowV = 13.05f;
  float ocvTrustHighV = 13.35f;
  float ocvTolerancePercent = 20.0f;
  float saveMinDeltaPercent = 1.0f;
  unsigned long saveMinIntervalMs = 0;
};

struct SocState {
  double remainingAh = 0.0;   // float loses up to ~15 % of a 10 s idle step
  bool initialized = false;
  bool synced = false;
  bool estimateStale = true;
  // First value under load or in the flat band.
  bool unknown = false;
  bool implausible = false;
  uint32_t chargedSince = 0;
  bool syncedThisCharge = false;
  uint32_t restingSince = 0;
  bool saveNow = false;
};

struct SocSample {
  bool valid = false;
  float voltage = 0.0f;
  float current = 0.0f;        // A, positive = into the battery
  float chargeDeltaAh = 0.0f;  // INA228 CHARGE since the last call
  float unseenAh = 0.0f;       // learned loss since the last call
  uint32_t nowMs = 0;
};

struct SocResult {
  float socPercent = 0.0f;
  float remainingAh = 0.0f;
  bool synced = false;
  bool estimateStale = true;
  bool unknown = false;
  bool justSynced = false;
  bool implausible = false;
  bool ocvChecked = false;
  bool ocvReinit = false;
  float ocvPercent = 0.0f;
  float beforePercent = 0.0f;
  float clampedAh = 0.0f;       // < 0 at empty, > 0 at full
};

SocResult updateSoc(SocState& state, const SocSample& sample, const SocParams& params);

// lastSaveMs 0: nothing saved this boot
bool socSaveDue(bool storedPending, const SocState& state, float socPercent,
                float lastSavedPercent, uint32_t nowMs, uint32_t lastSaveMs,
                const SocParams& params);

float socFromRestingVoltage(float voltage);
