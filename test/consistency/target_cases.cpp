// One case per line on stdin, from run.py:
// days reserve storage manualAh measuredAh usable forceFull daysSinceSync

#include "../../t4rryos/src/logic/TripPlan.cpp"

#include <cstdio>

int main() {
  int days, measured, usable, force, since;
  float reserve, storage, manual;
  while (std::scanf("%d %f %f %f %d %d %d %d", &days, &reserve, &storage, &manual,
                    &measured, &usable, &force, &since) == 8) {
    Settings s;
    s.tripDays = days;
    s.tripEndUnix = 0;                 // tripDaysRemaining then returns tripDays
    s.reservePercent = reserve;
    s.storageTargetPercent = storage;
    s.manualDailyAh = manual;
    s.forceFullUntilSync = force != 0;

    LearnedState l;
    if (measured > 0) { l.dayHistory[0] = (uint8_t)measured; l.dayCount = 1; }

    TripPlanInput in;
    in.socUsable = usable != 0;
    in.daysSinceFullSync = since;
    in.nowUnix = 0;

    std::printf("%.4f %.4f %s\n", targetSocPercent(s, l, in), effectiveDailyAh(s, l),
                fullReasonName(fullReason(s, in)));
  }
  return 0;
}
