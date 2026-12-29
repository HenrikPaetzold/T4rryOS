#pragma once

#include "../Settings.h"

// Loss the shunt does not see.

struct DriftModel {
  float ahPerDay = 0.0f;
  float ahPerDaySpread = 0.0f;  // one standard deviation
  float chargeLoss = 0.0f;      // fraction of counted charge
};

// Only while the INA228 register runs on.
struct DriftInterval {
  double netAh = 0.0;
  double chargedAh = 0.0;
  double seconds = 0.0;
  bool open = false;
};

enum class DriftClose : uint8_t { Opened, TooShort, Stored, Unusable };

void driftTick(DriftInterval& iv, float deltaAh, uint32_t dtMs);

// Keeps counting under DRIFT_MIN_DAYS.
DriftClose driftAtSync(DriftInterval& iv, LearnedState& l, DriftSample& stored);

DriftModel driftModel(const LearnedState& l);

float ahPerDayToPercentPerMonth(float ahPerDay);
