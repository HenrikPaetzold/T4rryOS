#pragma once

#include <Arduino.h>

#include "../Settings.h"

enum class TripNotice : uint8_t { None, Soon, Over };

// tripDays 1 gets no Soon: planned for one day, or confirmed on the page within the last.
inline TripNotice tripNotice(const Settings& s, uint32_t nowUnix) {
  if (s.tripDays <= 0 || s.tripEndUnix == 0 || nowUnix == 0) return TripNotice::None;
  if (nowUnix >= s.tripEndUnix) return TripNotice::Over;
  if (s.tripDays > 1 && s.tripEndUnix - nowUnix <= SECONDS_PER_DAY) return TripNotice::Soon;
  return TripNotice::None;
}

inline const char* tripNoticeName(TripNotice n) {
  switch (n) {
    case TripNotice::Soon: return "soon";
    case TripNotice::Over: return "over";
    default:               return "none";
  }
}

// Each notice sounds TRIP_CHIMES times. RAM only: a restart starts over.
struct TripReminder {
  TripNotice notice = TripNotice::None;
  uint8_t left = 0;

  void update(TripNotice n) {
    if (n == notice) return;
    notice = n;
    left = TRIP_CHIMES;
  }
  // Not for a chime held back.
  void heard() { if (left > 0) left--; }
  TripNotice due() const { return left > 0 ? notice : TripNotice::None; }
};
