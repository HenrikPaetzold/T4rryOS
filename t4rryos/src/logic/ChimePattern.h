#pragma once

#include <Arduino.h>

enum class Chime : uint8_t {
  PortalUp = 0,      // .
  Accepted,          // . .
  Failed,            // -
  PortalDown,        // - -
  PinReset,          // . . .
  ApFailed,          // - . -
  BypassSafe,        // . . -
  BypassCritical,    // - - -
  FaultStanding,     // - .
  Hello,             // . - .
  FirmwareAlarm,     // - . . -
  Count
};

const int CHIME_MAX_PULSES = 4;

struct ChimePulses {
  uint8_t count = 0;
  bool isLong[CHIME_MAX_PULSES] = {false, false, false, false};
};

ChimePulses chimePattern(Chime c);

// 1 is the highest.
uint8_t chimePriority(Chime c);

// Add, never rename.
const char* chimeName(Chime c);
bool chimeFromName(const char* name, Chime& out);
