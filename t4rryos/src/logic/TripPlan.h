#pragma once

#include <Arduino.h>

#include "../Settings.h"

struct TripPlanInput {
  bool cappingEnabled = true;
  bool socUsable = false;      // valid, synced, not stale
  int  daysSinceFullSync = 0;
  uint32_t nowUnix = 0;        // 0 = no clock
};

// Rounded up; 0 = parked.
int tripDaysRemaining(const Settings& s, uint32_t nowUnix);

// Why the target is 100 %.
enum class FullReason : uint8_t { None, Off, Unsure, Forced, Interval };
FullReason fullReason(const Settings& s, const TripPlanInput& in);
const char* fullReasonName(FullReason r);

float targetSocPercent(const Settings& s, const LearnedState& l, const TripPlanInput& in);
