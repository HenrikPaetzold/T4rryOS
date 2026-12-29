#pragma once

#include <Arduino.h>
#include <math.h>

struct LoadShedInput {
  bool socUsable = false;    // valid, synced, not stale or implausible
  float socPercent = 0.0f;
  float reservePercent = 0.0f;
  bool bpWarning = false;    // close to the BatteryProtect cutoff
  float volts = NAN;         // NAN: no reading
};

class LoadShed {
 public:
  // False until the first decision.
  bool update(const LoadShedInput& in, uint32_t now);

 private:
  bool decided_ = false;
  bool on_ = false;
  bool above_ = false;
  uint32_t aboveSince_ = 0;
};
