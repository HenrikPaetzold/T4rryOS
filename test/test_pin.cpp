#include "../t4rryos/src/logic/Pin.cpp"

#include "test_framework.h"

int main() {
  CHECK(!pinWellFormed(""));
  CHECK(!pinWellFormed("123"));
  CHECK(pinWellFormed("1234"));
  CHECK(pinWellFormed("12345678"));
  CHECK(!pinWellFormed("123456789"));
  CHECK(!pinWellFormed("12a4"));
  CHECK(!pinWellFormed(nullptr));

  // An unset PIN never matches.
  CHECK(pinMatches("0420", "0420"));
  CHECK(!pinMatches("0420", "042"));
  CHECK(!pinMatches("0420", "04201"));
  CHECK(!pinMatches("0420", "0421"));
  CHECK(!pinMatches("", ""));
  CHECK(!pinMatches("", "1234"));

  // Lockout after five misses.
  {
    PinGuard g;
    for (int i = 0; i < PIN_MAX_TRIES - 1; i++) pinRecord(g, false, 1000);
    CHECK(!pinLockedOut(g, 1000));
    pinRecord(g, false, 1000);
    CHECK(pinLockedOut(g, 1000));
    CHECK(pinLockedOut(g, 1000 + PIN_LOCKOUT_MS - 1));
    CHECK(!pinLockedOut(g, 1000 + PIN_LOCKOUT_MS));
    CHECK(g.failures == 0);
  }

  {
    PinGuard g;
    for (int i = 0; i < PIN_MAX_TRIES - 1; i++) pinRecord(g, false, 0);
    pinRecord(g, true, 0);
    pinRecord(g, false, 0);
    CHECK(!pinLockedOut(g, 0));
  }

  CHECK(pinResetAllowed(true, true, false, true, 20.0f));    // current does not matter
  CHECK(pinResetAllowed(true, true, false, false, NAN));     // nor does the shunt
  CHECK(!pinResetAllowed(true, true, true, true, 0.0f));     // ignition on
  CHECK(!pinResetAllowed(false, true, false, true, 0.0f));   // bypass off

  // Without the ignition input.
  CHECK(pinResetAllowed(true, false, true, true, 0.0f));
  CHECK(pinResetAllowed(true, false, true, true, -6.0f));    // loads running
  CHECK(!pinResetAllowed(true, false, true, true, PIN_RESET_MAX_CHARGE_A)); // charging
  CHECK(!pinResetAllowed(true, false, true, true, 20.0f));
  CHECK(!pinResetAllowed(false, false, true, true, 0.0f));   // bypass off
  CHECK(!pinResetAllowed(true, false, true, false, 0.0f));   // no shunt reading
  CHECK(!pinResetAllowed(true, false, true, true, NAN));

  TEST_MAIN_END();
}
