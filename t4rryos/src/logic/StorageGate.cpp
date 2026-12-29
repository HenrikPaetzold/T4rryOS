#include "StorageGate.h"

#include "../Config.h"

bool storageAllowsCharge(StorageGateState& state, float socPercent,
                         float targetPercent, bool socUsable, float bandPercent) {
  if (!socUsable) {
    state.allow = true;
    return true;
  }

  // At 100 % the charger must finish: absorption, balancing, sync.
  if (targetPercent >= SOC_FULL_PERCENT) {
    state.allow = true;
    return true;
  }

  if (socPercent >= targetPercent) {
    state.allow = false;
  } else if (socPercent <= targetPercent - bandPercent) {
    state.allow = true;
  }
  return state.allow;
}
