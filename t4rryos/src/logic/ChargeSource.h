#pragma once

#include <Arduino.h>

#include "../Config.h"

struct ChargeFeed {
  float currentA = NAN;          // positive = into the battery
  bool ignitionSensed = false;
  bool ignitionOn = false;
  bool bypassClosed = false;     // the engine's charger may run without the ignition
  bool otherCharger = false;     // charge_other on hardware2
};

// First match wins. Another charger, for example solar over VE.Direct: a field in ChargeFeed, a row
// here, its name in portal/js/texts.js (parking.source).
struct ChargeSource {
  const char* name;
  bool (*feeds)(const ChargeFeed& f);
};
bool feedsNone(const ChargeFeed& f);
bool feedsEngine(const ChargeFeed& f);
bool feedsShore(const ChargeFeed& f);
bool feedsUnknown(const ChargeFeed& f);

const ChargeSource CHARGE_SOURCES[] = {
  {"none", feedsNone},
  {"engine", feedsEngine},
  {"shore", feedsShore},
  {"unknown", feedsUnknown},
};
const ChargeSource& chargeSource(const ChargeFeed& f);

// Minutes to the goal at this current, rounded up; 0 = reached or not charging.
int chargeLeftMin(float remainingAh, float goalAh, float currentA);

struct UnplugInput {
  bool parked = false;           // no trip running
  bool trusted = false;          // otherwise a full charge is wanted
  bool ignitionOn = false;
  bool onShore = false;
  float currentA = NAN;
  float socPercent = 0.0f;
  float goalPercent = 100.0f;
};

// Nothing switches the shore charger off, so the user has to. Stays up once raised: the current of
// a full battery comes and goes.
class UnplugShore {
 public:
  void update(const UnplugInput& in, uint32_t nowMs);
  void answer() { answered_ = raised_; }
  bool standing() const { return raised_ && !answered_; }

 private:
  bool raised_ = false;
  bool answered_ = false;
  bool draining_ = false;
  uint32_t drainSince_ = 0;
};
