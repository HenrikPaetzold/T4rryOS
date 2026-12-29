#pragma once

#include <Arduino.h>

struct IgnitionState {
  bool on = false;
};

float dividedVolts(uint32_t raw, float divider);
float ignitionVolts(uint32_t raw);

// NAN counts as off.
bool updateIgnition(IgnitionState& state, float volts);
