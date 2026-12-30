#include "../t4rryos/src/logic/ChargeSource.cpp"

#include <string>

#include "test_framework.h"

namespace {

const uint32_t MIN = 60000UL;

std::string source(float currentA, bool sensed, bool on, bool bypass = false, bool other = false) {
  ChargeFeed f;
  f.currentA = currentA;
  f.ignitionSensed = sensed;
  f.ignitionOn = on;
  f.bypassClosed = bypass;
  f.otherCharger = other;
  return chargeSource(f).name;
}

UnplugInput shore(float soc, float currentA = 12.0f) {
  UnplugInput in;
  in.parked = in.trusted = true;
  in.onShore = currentA > CHARGING_A;
  in.currentA = currentA;
  in.socPercent = soc;
  in.goalPercent = 55.0f;
  return in;
}

}

int main() {
  CHECK(source(NAN, true, true) == "none");
  CHECK(source(-4.0f, true, true) == "none");
  CHECK(source(0.5f, true, false) == "none");
  CHECK(source(25.0f, true, true) == "engine");
  CHECK(source(15.0f, true, false) == "shore");
  // Not to tell apart.
  CHECK(source(15.0f, false, true) == "unknown");
  CHECK(source(15.0f, true, false, true) == "unknown");
  CHECK(source(15.0f, true, false, false, true) == "unknown");
  CHECK(source(25.0f, true, true, true, true) == "engine");

  CHECK(chargeLeftMin(31.0f, 55.0f, 15.0f) == 96);
  CHECK(chargeLeftMin(54.99f, 55.0f, 15.0f) == 1);
  CHECK(chargeLeftMin(55.0f, 55.0f, 15.0f) == 0);
  CHECK(chargeLeftMin(31.0f, 55.0f, -3.0f) == 0);
  CHECK(chargeLeftMin(31.0f, 55.0f, NAN) == 0);

  {
    UnplugShore u;
    u.update(shore(54.9f), 0);
    CHECK(!u.standing());
    u.answer();                               // nothing to answer yet
    u.update(shore(55.0f), MIN);
    CHECK(u.standing());
    // The current of a full battery comes and goes.
    u.update(shore(99.0f, 0.1f), 2 * MIN);
    u.update(shore(99.0f, -3.0f), 3 * MIN);
    u.update(shore(99.0f, 2.0f), 4 * MIN);
    u.update(shore(99.0f, -3.0f), 5 * MIN);
    u.update(shore(99.0f, -3.0f), 14 * MIN);
    CHECK(u.standing());
    u.answer();
    CHECK(!u.standing());
    u.update(shore(99.0f), 15 * MIN);
    CHECK(!u.standing());                     // answered for this time
    // Unplugged, then plugged in again.
    u.update(shore(98.0f, -3.0f), 16 * MIN);
    u.update(shore(98.0f, -3.0f), 26 * MIN);
    u.update(shore(97.0f), 27 * MIN);
    CHECK(u.standing());
    u.update(shore(97.0f, -3.0f), 28 * MIN);
    u.update(shore(97.0f, -3.0f), 38 * MIN);
    CHECK(!u.standing());                     // unplugged without an answer
  }
  {
    // A trip, the ignition and a low battery end it.
    for (int why = 0; why < 3; why++) {
      UnplugShore u;
      u.update(shore(60.0f), 0);
      CHECK(u.standing());
      UnplugInput in = shore(60.0f);
      if (why == 0) in.parked = false;
      if (why == 1) in.ignitionOn = true;
      if (why == 2) in.socPercent = 49.0f;
      u.update(in, MIN);
      CHECK(!u.standing());
    }
  }
  {
    // Not trusted: the full charge is wanted. From another charger: it switches off itself.
    UnplugShore u;
    UnplugInput in = shore(80.0f);
    in.trusted = false;
    u.update(in, 0);
    in = shore(80.0f);
    in.onShore = false;
    u.update(in, MIN);
    CHECK(!u.standing());
  }
  TEST_MAIN_END();
}
