#include "../t4rryos/src/logic/FaultAck.h"
#include "../t4rryos/src/logic/TripNotice.h"

#include "test_framework.h"

namespace {

const uint32_t T0 = 1800000000UL;

Settings trip(int days, uint32_t end) {
  Settings s;
  s.tripDays = days;
  s.tripEndUnix = end;
  return s;
}

// As BatteryMonitor.
uint8_t bits(const TripReminder& r) {
  return r.due() == TripNotice::Soon ? FAULT_TRIP_SOON : r.due() == TripNotice::Over ? FAULT_TRIP_OVER : 0;
}

}

int main() {
  {
    Settings s = trip(3, T0 + 3 * SECONDS_PER_DAY);
    CHECK(tripNotice(s, T0) == TripNotice::None);
    CHECK(tripNotice(s, s.tripEndUnix - SECONDS_PER_DAY - 1) == TripNotice::None);
    CHECK(tripNotice(s, s.tripEndUnix - SECONDS_PER_DAY) == TripNotice::Soon);
    CHECK(tripNotice(s, s.tripEndUnix - 1) == TripNotice::Soon);
    CHECK(tripNotice(s, s.tripEndUnix) == TripNotice::Over);
    CHECK(tripNotice(s, s.tripEndUnix + 200 * SECONDS_PER_DAY) == TripNotice::Over);

    // End moved away, trip ended by hand.
    uint32_t late = s.tripEndUnix - 100;
    s.tripEndUnix += SECONDS_PER_DAY;
    CHECK(tripNotice(s, late) == TripNotice::None);
    CHECK(tripNotice(trip(0, 0), late) == TripNotice::None);
  }
  {
    // Planned for one day, or confirmed within the last one.
    Settings s = trip(1, T0 + SECONDS_PER_DAY);
    CHECK(tripNotice(s, T0) == TripNotice::None);
    CHECK(tripNotice(s, s.tripEndUnix - 1) == TripNotice::None);
    CHECK(tripNotice(s, s.tripEndUnix) == TripNotice::Over);
  }
  // No clock, now or at the start.
  CHECK(tripNotice(trip(3, T0), 0) == TripNotice::None);
  CHECK(tripNotice(trip(3, 0), T0) == TripNotice::None);

  {
    TripReminder r;
    r.update(TripNotice::None);
    CHECK(r.due() == TripNotice::None);

    r.update(TripNotice::Soon);
    for (int i = 0; i < 100; i++) r.update(TripNotice::Soon);   // held back: not counted
    for (int i = 0; i < TRIP_CHIMES; i++) {
      CHECK(r.due() == TripNotice::Soon);
      r.heard();
      r.update(TripNotice::Soon);
    }
    CHECK(r.due() == TripNotice::None);
    r.heard();
    CHECK(r.due() == TripNotice::None);

    // The next notice counts anew.
    r.update(TripNotice::Over);
    CHECK(r.due() == TripNotice::Over && r.left == TRIP_CHIMES);
    r.update(TripNotice::None);
    CHECK(r.due() == TripNotice::None);
  }
  {
    // A press ends this notice, not the next one, and not the reserve.
    TripReminder r;
    FaultAck a;
    r.update(TripNotice::Soon);
    CHECK(a.joined(a.due(bits(r) | FAULT_RESERVE)));
    a.ack(bits(r) | FAULT_RESERVE);
    CHECK(a.due(bits(r) | FAULT_RESERVE) == FAULT_RESERVE);
    CHECK(!a.joined(a.due(bits(r) | FAULT_RESERVE)));
    r.update(TripNotice::Over);
    CHECK(a.joined(a.due(bits(r) | FAULT_RESERVE)));
    // Used up: the reserve goes on.
    for (int i = 0; i < TRIP_CHIMES; i++) r.heard();
    CHECK(a.due(bits(r) | FAULT_RESERVE) == FAULT_RESERVE);
  }
  CHECK(faultChimeMin(FAULT_RESERVE, 60) == 60);
  CHECK(faultChimeMin(FAULT_RESERVE | FAULT_TRIP_OVER, 60) == TRIP_INTERVAL_MIN);
  CHECK(faultChimeMin(FAULT_TRIP_SOON, 1) == 1);
  TEST_MAIN_END();
}
