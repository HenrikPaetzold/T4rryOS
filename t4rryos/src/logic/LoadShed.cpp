#include "LoadShed.h"

#include "../Config.h"

bool LoadShed::update(const LoadShedInput& in, uint32_t now) {
  if (!decided_) {
    if (!in.socUsable && now < LOADS_DECIDE_MS) return false;
    decided_ = true;
    on_ = true;
  }

  bool above = in.volts > LOADS_ON_V;
  if (above && !above_) aboveSince_ = now;
  above_ = above;

  if (in.socUsable) {
    if (in.socPercent < in.reservePercent) on_ = false;
    else if (in.socPercent >= in.reservePercent + LOADS_HYSTERESIS_PERCENT) on_ = true;
  } else if (in.bpWarning) {
    on_ = false;
  } else if (above && now - aboveSince_ >= LOADS_ON_MS) {
    on_ = true;
  }
  return on_;
}
