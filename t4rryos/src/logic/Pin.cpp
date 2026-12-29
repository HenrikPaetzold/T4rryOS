#include "Pin.h"

#include <math.h>

bool pinWellFormed(const char* pin) {
  if (pin == nullptr) return false;
  int n = 0;
  for (; pin[n] != '\0'; n++) {
    if (n >= PIN_MAX_LEN || pin[n] < '0' || pin[n] > '9') return false;
  }
  return n >= PIN_MIN_LEN;
}

bool pinMatches(const char* stored, const char* given) {
  if (!pinWellFormed(stored) || given == nullptr) return false;
  // Constant time.
  bool same = true;
  int i = 0;
  for (; i <= PIN_MAX_LEN; i++) {
    if (stored[i] != given[i]) same = false;
    if (stored[i] == '\0' || given[i] == '\0') break;
  }
  return same;
}

bool pinResetAllowed(bool bypassClosed, bool ignSensed, bool ignitionOn,
                     bool currentValid, float currentA) {
  if (!bypassClosed) return false;
  if (ignSensed) return !ignitionOn;
  if (!currentValid || isnan(currentA)) return false;
  return currentA < PIN_RESET_MAX_CHARGE_A;
}

bool pinLockedOut(PinGuard& g, uint32_t nowMs) {
  if (!g.locked) return false;
  if (nowMs - g.lockedSinceMs < PIN_LOCKOUT_MS) return true;
  g.locked = false;
  g.failures = 0;
  return false;
}

void pinRecord(PinGuard& g, bool success, uint32_t nowMs) {
  if (success) {
    g.failures = 0;
    return;
  }
  if (++g.failures >= PIN_MAX_TRIES) {
    g.locked = true;
    g.lockedSinceMs = nowMs;
  }
}
