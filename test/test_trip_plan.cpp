#include "../t4rryos/src/logic/TripPlan.cpp"

#include "test_framework.h"

namespace {

bool nearly(float a, float b) {
  float d = a - b;
  if (d < 0.0f) d = -d;
  return d < 0.01f;
}

TripPlanInput usable(int daysSinceSync = 0) {
  TripPlanInput in;
  in.socUsable = true;
  in.daysSinceFullSync = daysSinceSync;
  return in;
}

}

int main() {
  const LearnedState fresh;   // fallback of 20 Ah/day

  // An untrusted reading never caps.
  {
    Settings s;
    TripPlanInput in;
    in.socUsable = false;
    in.daysSinceFullSync = 0;
    CHECK(nearly(targetSocPercent(s, fresh, in), 100.0f));
  }

  {
    Settings s;
    s.tripDays = 0;
    s.forceFullUntilSync = true;
    CHECK(nearly(targetSocPercent(s, fresh, usable()), 100.0f));
  }

  {
    Settings s;
    s.tripDays = 1;
    CHECK(nearly(targetSocPercent(s, fresh, usable(13)), 55.0f));
    // In the last days the full charge waits.
    CHECK(nearly(targetSocPercent(s, fresh, usable(16)), 55.0f));
    CHECK(nearly(targetSocPercent(s, fresh, usable(17)), 100.0f));
    s.tripDays = 3;
    CHECK(fullReason(s, usable(14)) == FullReason::None);
    s.tripDays = 4;
    CHECK(fullReason(s, usable(13)) == FullReason::None);
    CHECK(fullReason(s, usable(14)) == FullReason::Interval);
    s.tripDays = 0;
    CHECK(nearly(targetSocPercent(s, fresh, usable(365)), 55.0f));   // parked
  }

  {
    Settings s;
    s.tripDays = 0; CHECK(nearly(targetSocPercent(s, fresh, usable()), 55.0f));
    s.tripDays = 1; CHECK(nearly(targetSocPercent(s, fresh, usable()), 55.0f));  // clamped up
    s.tripDays = 2; CHECK(nearly(targetSocPercent(s, fresh, usable()), 60.0f));
    s.tripDays = 3; CHECK(nearly(targetSocPercent(s, fresh, usable()), 80.0f));
    s.tripDays = 4; CHECK(nearly(targetSocPercent(s, fresh, usable()), 100.0f));
    s.tripDays = 7; CHECK(nearly(targetSocPercent(s, fresh, usable()), 100.0f));
  }

  {
    Settings s;
    s.tripDays = 5;
    LearnedState measured;
    measured.dayHistory[0] = 9;
    measured.dayHistory[1] = 14;
    measured.dayHistory[2] = 11;
    measured.dayCount = 3;
    CHECK(nearly(targetSocPercent(s, measured, usable()), 90.0f));
    CHECK(nearly(targetSocPercent(s, fresh, usable()), 100.0f));   // fallback
  }

  {
    Settings s;
    s.tripDays = 5;
    s.manualDailyAh = 10.0f;
    LearnedState none;
    CHECK(nearly(targetSocPercent(s, none, usable()), 70.0f));
    LearnedState measured;
    measured.dayHistory[0] = 9;
    measured.dayHistory[1] = 14;
    measured.dayHistory[2] = 11;
    measured.dayCount = 3;
    CHECK(nearly(targetSocPercent(s, measured, usable()), 90.0f));
  }

  {
    Settings s;
    s.tripDays = 2;
    s.reservePercent = 30.0f;
    CHECK(nearly(targetSocPercent(s, fresh, usable()), 70.0f));

    s.tripDays = 0;
    s.storageTargetPercent = 65.0f;
    CHECK(nearly(targetSocPercent(s, fresh, usable()), 65.0f));
  }

  // Rounded up to whole days.
  {
    const uint32_t t0 = 1800000000UL;
    Settings s;
    s.tripDays = 3;
    s.tripEndUnix = t0 + 3 * SECONDS_PER_DAY;
    CHECK(tripDaysRemaining(s, t0) == 3);
    CHECK(tripDaysRemaining(s, t0 + 1) == 3);
    CHECK(tripDaysRemaining(s, t0 + SECONDS_PER_DAY) == 2);
    CHECK(tripDaysRemaining(s, s.tripEndUnix - 1) == 1);
    CHECK(tripDaysRemaining(s, s.tripEndUnix) == 0);       // over: parked
    CHECK(tripDaysRemaining(s, s.tripEndUnix + 999) == 0);

    TripPlanInput in = usable();
    in.nowUnix = t0;
    CHECK(nearly(targetSocPercent(s, fresh, in), 80.0f));
    in.nowUnix = t0 + 2 * SECONDS_PER_DAY;
    CHECK(nearly(targetSocPercent(s, fresh, in), 55.0f));
  }

  {
    Settings s;
    s.tripDays = 3;
    CHECK(tripDaysRemaining(s, 1800000000UL) == 3);        // set without a clock
    s.tripEndUnix = 1800000000UL;
    CHECK(tripDaysRemaining(s, 0) == 3);                   // clock lost since
    s.tripDays = 0;
    CHECK(tripDaysRemaining(s, 0) == 0);
  }

  TEST_MAIN_END();
}
