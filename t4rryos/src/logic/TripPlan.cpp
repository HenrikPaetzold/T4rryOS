#include "TripPlan.h"

int tripDaysRemaining(const Settings& s, uint32_t nowUnix) {
  if (s.tripDays <= 0) return 0;
  if (s.tripEndUnix == 0 || nowUnix == 0) return s.tripDays;
  if (nowUnix >= s.tripEndUnix) return 0;
  uint32_t left = s.tripEndUnix - nowUnix;
  int days = (int)((left + SECONDS_PER_DAY - 1) / SECONDS_PER_DAY);
  return days > TRIP_MAX_DAYS ? TRIP_MAX_DAYS : days;
}

FullReason fullReason(const Settings& s, const TripPlanInput& in) {
  if (!in.cappingEnabled) return FullReason::Off;
  if (!in.socUsable) return FullReason::Unsure;
  if (s.forceFullUntilSync) return FullReason::Forced;
  // Parked, the battery would stand full for weeks.
  int left = tripDaysRemaining(s, in.nowUnix);
  int due = FULL_CHARGE_INTERVAL_DAYS + (left <= FULL_CHARGE_GRACE_DAYS ? FULL_CHARGE_GRACE_DAYS : 0);
  if (left > 0 && in.daysSinceFullSync >= due) return FullReason::Interval;
  return FullReason::None;
}

const char* fullReasonName(FullReason r) {
  switch (r) {
    case FullReason::Off:      return "off";
    case FullReason::Unsure:   return "unsure";
    case FullReason::Forced:   return "forced";
    case FullReason::Interval: return "interval";
    default:                   return "none";
  }
}

float targetSocPercent(const Settings& s, const LearnedState& l, const TripPlanInput& in) {
  if (fullReason(s, in) != FullReason::None) return SOC_FULL_PERCENT;

  int days = tripDaysRemaining(s, in.nowUnix);
  if (days == 0) return s.storageTargetPercent;

  float needAh = days * effectiveDailyAh(s, l);
  float target = ahToPercent(needAh + percentToAh(s.reservePercent));

  return clampRange(target, s.storageTargetPercent, SOC_FULL_PERCENT);
}
