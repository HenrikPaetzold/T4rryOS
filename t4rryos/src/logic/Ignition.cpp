#include "Ignition.h"

#include <math.h>

#include "../Config.h"

float dividedVolts(uint32_t raw, float divider) {
  return (float)raw / (float)IGN_ADC_FULL_SCALE * IGN_ADC_VREF * divider;
}

float ignitionVolts(uint32_t raw) { return dividedVolts(raw, IGN_DIVIDER); }

bool updateIgnition(IgnitionState& state, float volts) {
  if (isnan(volts)) {
    state.on = false;
  } else if (volts >= IGN_ON_V) {
    state.on = true;
  } else if (volts < IGN_OFF_V) {
    state.on = false;
  }
  return state.on;
}
