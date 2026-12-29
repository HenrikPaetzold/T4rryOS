#pragma once

#include <Arduino.h>

// Only blocks, never allows.

struct StorageGateState {
  bool allow = true;
};

bool storageAllowsCharge(StorageGateState& state, float socPercent,
                         float targetPercent, bool socUsable, float bandPercent);
