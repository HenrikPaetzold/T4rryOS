#pragma once

#include <Arduino.h>

#include "../IpcTypes.h"

// Logs a condition held for sustainMs. value: temperature or NAN. closeLeftOpen: entry left by a restart.
void closeLeftOpen(bool known, bool active, float value, bool& checked,
                   EventCategory category);

void trackSustainedEvent(bool active, float value, unsigned long sustainMs,
                         uint32_t now, uint32_t& activeSince, bool& loggedAsStarted,
                         EventCategory category);
