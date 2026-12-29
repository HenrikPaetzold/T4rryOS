#pragma once

#include <Arduino.h>
#include <math.h>

#include "../Config.h"

// Latched, so that a value on the edge sounds once.
struct LowBattery {
  bool reserve = false;
  bool cutoff = false;

  // An estimate counts. volts NAN: no reading.
  void update(bool socKnown, float socPercent, float reservePercent, bool bpWarning, float volts) {
    if (!socKnown || socPercent >= reservePercent + RESERVE_CLEAR_PERCENT) reserve = false;
    else if (socPercent <= reservePercent) reserve = true;

    if (bpWarning) cutoff = true;
    else if (volts > CUTOFF_CLEAR_V) cutoff = false;
  }
};
