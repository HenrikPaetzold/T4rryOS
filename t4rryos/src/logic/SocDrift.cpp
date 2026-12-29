#include "SocDrift.h"

#include <math.h>

void driftTick(DriftInterval& iv, float deltaAh, uint32_t dtMs) {
  if (!iv.open) return;
  iv.netAh += deltaAh;
  if (deltaAh > 0.0f) iv.chargedAh += deltaAh;
  iv.seconds += dtMs / 1000.0;
}

DriftClose driftAtSync(DriftInterval& iv, LearnedState& l, DriftSample& stored) {
  if (!iv.open) {
    iv = DriftInterval();
    iv.open = true;
    return DriftClose::Opened;
  }
  if (iv.seconds < DRIFT_MIN_DAYS * 86400.0) return DriftClose::TooShort;

  double hours = iv.seconds / 3600.0;
  double netCah = iv.netAh * 100.0;
  double chargedDah = iv.chargedAh * 10.0;
  iv = DriftInterval();
  iv.open = true;
  if (hours > 65535.0 || fabs(netCah) > 32767.0 || chargedDah > 65535.0) {
    return DriftClose::Unusable;
  }

  stored.hours = (uint16_t)lround(hours);
  stored.netCah = (int16_t)lround(netCah);
  stored.chargedDah = (uint16_t)lround(chargedDah);
  uint8_t write = l.driftWrite < DRIFT_SAMPLES ? l.driftWrite : 0;
  l.drift[write] = stored;
  l.driftWrite = (uint8_t)((write + 1) % DRIFT_SAMPLES);
  if (l.driftCount < DRIFT_SAMPLES) l.driftCount++;
  return DriftClose::Stored;
}

float ahPerDayToPercentPerMonth(float ahPerDay) {
  return ahPerDay * 30.0f / BATTERY_CAPACITY_AH * 100.0f;
}

static double percentPerMonthToAhPerDay(double pct) {
  return pct / 100.0 * BATTERY_CAPACITY_AH / 30.0;
}

// net = r * days + k * charged, with priors
DriftModel driftModel(const LearnedState& l) {
  const double r0 = percentPerMonthToAhPerDay(DRIFT_PRIOR_PERCENT_PER_MONTH);
  const double sr = percentPerMonthToAhPerDay(DRIFT_PRIOR_SPREAD_PERCENT_PER_MONTH);
  const double k0 = 1.0 - CHARGE_EFFICIENCY;
  const double sk = CHARGE_LOSS_PRIOR_SPREAD;
  const double w = 1.0 / (DRIFT_SYNC_NOISE_AH * DRIFT_SYNC_NOISE_AH);

  double a11 = 1.0 / (sr * sr), a12 = 0.0, a22 = 1.0 / (sk * sk);
  double b1 = r0 * a11, b2 = k0 * a22;
  int count = l.driftCount <= DRIFT_SAMPLES ? l.driftCount : DRIFT_SAMPLES;
  for (int i = 0; i < count; i++) {
    double d = l.drift[i].hours / 24.0;
    double c = l.drift[i].chargedDah / 10.0;
    double y = l.drift[i].netCah / 100.0;
    a11 += w * d * d;
    a12 += w * d * c;
    a22 += w * c * c;
    b1 += w * d * y;
    b2 += w * c * y;
  }
  double det = a11 * a22 - a12 * a12;   // > 0, by the priors

  DriftModel m;
  double r = (b1 * a22 - b2 * a12) / det;
  double k = (a11 * b2 - a12 * b1) / det;
  double rMax = percentPerMonthToAhPerDay(DRIFT_MAX_PERCENT_PER_MONTH);
  m.ahPerDay = (float)(r < 0.0 ? 0.0 : r > rMax ? rMax : r);
  m.chargeLoss = (float)(k < 0.0 ? 0.0 : k > CHARGE_LOSS_MAX ? CHARGE_LOSS_MAX : k);
  m.ahPerDaySpread = (float)sqrt(a22 / det);
  return m;
}
