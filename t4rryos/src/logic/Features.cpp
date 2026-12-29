#include "Features.h"

#include <cctype>
#include <cmath>

namespace {

const char* const kFeatureNames[] = {"chimes", "acks", "bypass", "faults", "critical", "firmware", "quiet", "portal"};
static_assert(sizeof(kFeatureNames) / sizeof(kFeatureNames[0]) == (size_t)Feature::Count, "every feature needs a name");

bool sameName(const char* a, const char* b) {
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    a++;
    b++;
  }
  return *a == *b;
}

bool mutable_(Feature g) { return (uint8_t)g < FEATURE_MUTABLE_COUNT; }

const char* whole(float v, float lo, float hi, long& out) {
  if (std::isnan(v) || v != floorf(v)) return "whole numbers only";
  if (v < lo || v > hi) return "out of range";
  out = (long)v;
  return nullptr;
}

}

const char* featureName(Feature f) {
  return (uint8_t)f < (uint8_t)Feature::Count ? kFeatureNames[(uint8_t)f] : "";
}

bool featureFromName(const char* name, Feature& out) {
  for (uint8_t i = 0; i < (uint8_t)Feature::Count; i++) {
    if (sameName(name, kFeatureNames[i])) {
      out = (Feature)i;
      return true;
    }
  }
  return false;
}

Feature featureOfChime(Chime c) {
  switch (c) {
    case Chime::BypassSafe:     return Feature::Bypass;
    case Chime::FaultStanding:  return Feature::Faults;
    case Chime::BypassCritical: return Feature::Critical;
    case Chime::FirmwareAlarm:  return Feature::Firmware;
    default:                    return Feature::Acks;
  }
}

bool muteActive(const MuteEntry& m, uint32_t nowMs) {
  if (!m.active) return false;
  if (m.untilBoot) return true;
  return nowMs - m.startMs < m.durationMs;
}

uint32_t muteRemainingS(const MuteEntry& m, uint32_t nowMs) {
  if (!muteActive(m, nowMs) || m.untilBoot) return 0;
  return (m.durationMs - (nowMs - m.startMs) + 999UL) / 1000UL;
}

void muteSet(MuteState& s, Feature f, bool untilBoot, uint32_t minutes, uint32_t nowMs) {
  if (!mutable_(f)) return;
  MuteEntry& e = s.entry[(uint8_t)f];
  e.active = untilBoot || minutes > 0;
  e.untilBoot = untilBoot;
  e.startMs = nowMs;
  e.durationMs = (minutes > MUTE_MAX_MIN ? MUTE_MAX_MIN : minutes) * 60000UL;
}

void muteClear(MuteState& s, Feature f) {
  for (uint8_t i = 0; i < FEATURE_MUTABLE_COUNT; i++) {
    if (f == Feature::Count || (uint8_t)f == i) s.entry[i] = MuteEntry();
  }
}

bool inQuietHours(int hour, uint8_t fromHour, uint8_t toHour) {
  if (hour < 0 || fromHour == toHour) return false;
  if (fromHour < toHour) return hour >= fromHour && hour < toHour;
  return hour >= fromHour || hour < toHour;   // across midnight
}

bool chimeAllowed(Chime c, const Features& f, const MuteState& m, uint32_t nowMs, int hour,
                  bool atDevice) {
  Feature g = featureOfChime(c);
  if (muteActive(m.entry[(uint8_t)Feature::Chimes], nowMs)) return false;
  if (muteActive(m.entry[(uint8_t)g], nowMs)) return false;
  if (g == Feature::Critical) return true;
  if (!f.chimes) return false;
  bool on;
  switch (g) {
    case Feature::Acks:   on = f.acks; break;
    case Feature::Bypass: on = f.bypassReminder; break;
    case Feature::Faults: on = f.faultReminder; break;
    default:              on = true; break;
  }
  if (!on) return false;
  if (chimePriority(c) > 1 && f.quiet && inQuietHours(hour, f.quietFromHour, f.quietToHour)) {
    bool pressed = atDevice || (g == Feature::Acks && c != Chime::Hello);
    return pressed && f.quietAcksOff != QUIET_ACKS_OFF;
  }
  return true;
}

const char* featureSwitch(Features& f, Feature g, bool on) {
  switch (g) {
    case Feature::Chimes: f.chimes = on; return nullptr;
    case Feature::Acks:   f.acks = on; return nullptr;
    case Feature::Bypass: f.bypassReminder = on; return nullptr;
    case Feature::Faults: f.faultReminder = on; return nullptr;
    case Feature::Quiet:  f.quiet = on; return nullptr;
    case Feature::Critical:
      if (on) return nullptr;
      return "the critical alarm can only be muted, not switched off";
    case Feature::Firmware:
      if (on) return nullptr;
      return "the firmware alarm can only be muted, not switched off";
    case Feature::Portal: f.portalIgnition = on ? PORTAL_IGNITION_ON : PORTAL_IGNITION_OFF; return nullptr;
    default:              return "unknown feature";
  }
}

const char* featureValue(Features& f, Feature g, const char* key, float value) {
  long v = 0;
  const char* err = nullptr;
  if (g == Feature::Bypass && sameName(key, "intervalMin")) {
    if (!(err = whole(value, 1, 240, v))) f.bypassIntervalMin = (uint16_t)v;
  } else if (g == Feature::Faults && sameName(key, "intervalMin")) {
    if (!(err = whole(value, 1, 720, v))) f.faultIntervalMin = (uint16_t)v;
  } else if (g == Feature::Critical && sameName(key, "intervalS")) {
    if (!(err = whole(value, 10, 600, v))) f.criticalIntervalS = (uint16_t)v;
  } else if (g == Feature::Critical && sameName(key, "lateIntervalMin")) {
    if (!(err = whole(value, 1, 60, v))) f.criticalLateMin = (uint16_t)v;
  } else if (g == Feature::Critical && sameName(key, "urgentRepeats")) {
    if (!(err = whole(value, 1, 100, v))) f.criticalUrgentRepeats = (uint8_t)v;
  } else if (g == Feature::Quiet && sameName(key, "fromHour")) {
    if (!(err = whole(value, 0, 23, v))) f.quietFromHour = (uint8_t)v;
  } else if (g == Feature::Quiet && sameName(key, "toHour")) {
    if (!(err = whole(value, 0, 23, v))) f.quietToHour = (uint8_t)v;
  } else if (g == Feature::Quiet && sameName(key, "acks")) {
    if (!(err = whole(value, 0, 1, v))) f.quietAcksOff = v ? 0 : QUIET_ACKS_OFF;
  } else if (g == Feature::Portal && sameName(key, "timeoutMin")) {
    if (!(err = whole(value, 1, 120, v))) f.portalTimeoutMin = (uint16_t)v;
  } else {
    return "unknown key";
  }
  return err;
}

void writeFeature(FieldWriter& w, Feature g, const Features& f, const MuteState& m, uint32_t nowMs) {
  w.text("feature", featureName(g));
  switch (g) {
    case Feature::Chimes:   w.boolean("enabled", f.chimes); break;
    case Feature::Acks:     w.boolean("enabled", f.acks); break;
    case Feature::Bypass:   w.boolean("enabled", f.bypassReminder); break;
    case Feature::Faults:   w.boolean("enabled", f.faultReminder); break;
    case Feature::Critical: w.boolean("enabled", true); break;
    case Feature::Firmware: w.boolean("enabled", true); break;
    case Feature::Quiet:    w.boolean("enabled", f.quiet); break;
    case Feature::Portal:   w.boolean("enabled", f.portalIgnition != PORTAL_IGNITION_OFF); break;
    default:                w.null("enabled"); break;
  }
  if (mutable_(g)) {
    const MuteEntry& e = m.entry[(uint8_t)g];
    bool active = muteActive(e, nowMs);
    w.boolean("muted", active);
    if (active && e.untilBoot) w.text("mutedUntil", "boot");
    else if (active) w.uinteger("mutedForS", muteRemainingS(e, nowMs));
  }
  switch (g) {
    case Feature::Bypass:
      w.uinteger("intervalMin", f.bypassIntervalMin);
      break;
    case Feature::Faults:
      w.uinteger("intervalMin", f.faultIntervalMin);
      break;
    case Feature::Critical:
      w.uinteger("intervalS", f.criticalIntervalS);
      w.uinteger("lateIntervalMin", f.criticalLateMin);
      w.uinteger("urgentRepeats", f.criticalUrgentRepeats);
      break;
    case Feature::Quiet:
      w.uinteger("fromHour", f.quietFromHour);
      w.uinteger("toHour", f.quietToHour);
      w.uinteger("acks", f.quietAcksOff == QUIET_ACKS_OFF ? 0 : 1);
      break;
    case Feature::Portal:
      w.boolean("ignitionSense", IGN_SENSE_INSTALLED);
      w.uinteger("timeoutMin", f.portalTimeoutMin);
      break;
    default:
      break;
  }
}
