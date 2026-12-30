#include "ChargeSource.h"

bool feedsNone(const ChargeFeed& f) { return !(f.currentA > CHARGING_A); }
bool feedsEngine(const ChargeFeed& f) { return f.ignitionSensed && f.ignitionOn; }
bool feedsShore(const ChargeFeed& f) {
  return f.ignitionSensed && !f.ignitionOn && !f.bypassClosed && !f.otherCharger;
}
bool feedsUnknown(const ChargeFeed&) { return true; }

const ChargeSource& chargeSource(const ChargeFeed& f) {
  const ChargeSource* s = CHARGE_SOURCES;
  while (!s->feeds(f)) s++;      // the last one always does
  return *s;
}

int chargeLeftMin(float remainingAh, float goalAh, float currentA) {
  if (!(currentA > CHARGING_A) || !(remainingAh < goalAh)) return 0;
  return (int)ceilf((goalAh - remainingAh) / currentA * 60.0f);
}

void UnplugShore::update(const UnplugInput& in, uint32_t nowMs) {
  bool draining = in.currentA < -CHARGING_A;
  if (draining && !draining_) drainSince_ = nowMs;
  draining_ = draining;
  bool unplugged = draining && nowMs - drainSince_ >= UNPLUGGED_AFTER_MS;

  if (!in.parked || in.ignitionOn || unplugged ||
      in.socPercent < in.goalPercent - STORAGE_HYSTERESIS_PERCENT) {
    raised_ = answered_ = false;
    return;
  }
  if (in.trusted && in.onShore && in.socPercent >= in.goalPercent) raised_ = true;
}
