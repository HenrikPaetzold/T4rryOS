#pragma once

#include <Arduino.h>

#include "../Config.h"

bool pinWellFormed(const char* pin);

bool pinMatches(const char* stored, const char* given);

struct PinGuard {
  int failures = 0;
  uint32_t lockedSinceMs = 0;
  bool locked = false;
};

bool pinLockedOut(PinGuard& g, uint32_t nowMs);

// Charge current does not stand in for the ignition.
bool pinResetAllowed(bool bypassClosed, bool ignSensed, bool ignitionOn,
                     bool currentValid, float currentA);
void pinRecord(PinGuard& g, bool success, uint32_t nowMs);
