#pragma once

#include <Arduino.h>

#include "Config.h"

// No FreeRTOS here: compiles on the host.

inline float percentToAh(float pct) { return pct / SOC_FULL_PERCENT * BATTERY_CAPACITY_AH; }
inline float ahToPercent(float ah)  { return ah / BATTERY_CAPACITY_AH * SOC_FULL_PERCENT; }

inline float clampRange(float v, float lo, float hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

struct Features {
  bool     chimes = true;            // all but the critical alarm
  bool     acks = true;
  bool     bypassReminder = true;
  // Only PORTAL_IGNITION_OFF is off: the byte can hold garbage after an update.
  uint8_t  portalIgnition = 0x69;
  uint16_t bypassIntervalMin = BUZZER_BYPASS_SAFE_INTERVAL_MS / 60000UL;
  bool     faultReminder = true;
  // Only QUIET_ACKS_OFF is off.
  uint8_t  quietAcksOff = 0;
  uint16_t faultIntervalMin = BUZZER_FAULT_INTERVAL_MS / 60000UL;
  uint16_t criticalIntervalS = BUZZER_INTERVAL_MS / 1000UL;
  uint16_t criticalLateMin = BUZZER_INTERVAL_LATE_MS / 60000UL;
  uint8_t  criticalUrgentRepeats = BUZZER_URGENT_REPEATS;
  bool     quiet = false;
  uint8_t  quietFromHour = 21;       // local time
  uint8_t  quietToHour = 6;
  uint16_t portalTimeoutMin = PORTAL_TIMEOUT_MS / 60000UL;
};

// Any other value reads as TZ_RULE_EU.
const uint8_t TZ_RULE_EU = 0xE1;
const uint8_t TZ_RULE_NONE = 0xE0;

// Raw in /config.bin; new fields go into padding.
struct Settings {
  int   tripDays = 0;                  // 0 = parked
  uint32_t tripEndUnix = 0;            // 0 = no clock when it was set
  float reservePercent = 20.0f;
  float storageTargetPercent = 55.0f;
  float manualDailyAh = 0.0f;          // 0 = none
  float batteryProtectCutoffV = 11.8f; // display and warning only
  bool  forceFullUntilSync = false;
  char  pin[PIN_MAX_LEN + 1] = "";     // empty = not set up
  Features features;
  int8_t  tzQuarterHours = 4;          // from UTC, winter; 4 = CET
  uint8_t tzRule = TZ_RULE_EU;
};
static_assert(sizeof(Features) == 20 && sizeof(Settings) == 56,
              "Settings layout changed: firmware updates would drop the settings");

struct DriftSample {
  uint16_t hours;
  int16_t  netCah;       // 0.01 Ah
  uint16_t chargedDah;   // 0.1 Ah
};

// dayHistory in whole Ah.
struct LearnedState {
  uint32_t dayIndex = 0;               // unix day, 0 = none
  float    dayAh = 0.0f;
  uint8_t  dayHistory[DAY_HISTORY_LEN] = {};
  uint8_t  dayCount = 0;
  uint8_t  dayWrite = 0;
  DriftSample drift[DRIFT_SAMPLES] = {};
  uint8_t  driftCount = 0;
  uint8_t  driftWrite = 0;
  uint32_t lastSyncUnix = 0;
};

inline float measuredDailyAh(const LearnedState& l) {
  uint8_t peak = 0;
  for (uint8_t i = 0; i < l.dayCount; i++) {
    if (l.dayHistory[i] > peak) peak = l.dayHistory[i];
  }
  return (float)peak;
}

enum class DailySource : uint8_t { Fallback = 0, Measured = 1, Manual = 2 };

inline DailySource dailySourceOf(const Settings& s, const LearnedState& l) {
  if (measuredDailyAh(l) > 0.0f) return DailySource::Measured;
  if (s.manualDailyAh > 0.0f) return DailySource::Manual;
  return DailySource::Fallback;
}

inline float effectiveDailyAh(const Settings& s, const LearnedState& l) {
  float d;
  switch (dailySourceOf(s, l)) {
    case DailySource::Manual:   d = s.manualDailyAh; break;
    case DailySource::Measured: d = measuredDailyAh(l); break;
    default:                    d = DAILY_CONSUMPTION_FALLBACK_AH; break;
  }
  return l.dayAh > d ? l.dayAh : d;
}

const uint8_t QUIET_ACKS_OFF = 0x71;

const uint8_t PORTAL_IGNITION_ON  = 0x69;
const uint8_t PORTAL_IGNITION_OFF = 0x6F;

inline uint16_t clampU16(uint16_t v, uint16_t lo, uint16_t hi) { return v < lo ? lo : v > hi ? hi : v; }
inline void clampFeatures(Features& f) {
  f.bypassIntervalMin     = clampU16(f.bypassIntervalMin, 1, 240);
  f.faultIntervalMin      = clampU16(f.faultIntervalMin, 1, 720);
  f.criticalIntervalS     = clampU16(f.criticalIntervalS, 10, 600);
  f.criticalLateMin       = clampU16(f.criticalLateMin, 1, 60);
  f.criticalUrgentRepeats = (uint8_t)clampU16(f.criticalUrgentRepeats, 1, 100);
  f.quietFromHour         = (uint8_t)clampU16(f.quietFromHour, 0, 23);
  f.quietToHour           = (uint8_t)clampU16(f.quietToHour, 0, 23);
  if (f.quietAcksOff != QUIET_ACKS_OFF) f.quietAcksOff = 0;
  f.portalTimeoutMin      = clampU16(f.portalTimeoutMin, 1, 120);
  if (f.portalIgnition != PORTAL_IGNITION_OFF) f.portalIgnition = PORTAL_IGNITION_ON;
}

// Parsed by tools/settings_spec.py. zeroOff: 0 = none.
struct SettingSpec {
  const char* key;
  const char* alias;
  float lo, hi, step;
  uint8_t decimals;
  bool zeroOff;
  float Settings::*field;
};

inline const SettingSpec SETTING_SPECS[] = {
  {"reservePct", "reserve", 5.0f, 40.0f, 5.0f, 0, false, &Settings::reservePercent},
  {"storagePct", "storage", 40.0f, 80.0f, 5.0f, 0, false, &Settings::storageTargetPercent},
  {"manualDailyAh", "daily", 5.0f, 100.0f, 0.5f, 1, true, &Settings::manualDailyAh},
  {"bpCutoffV", "cutoff", 10.0f, 12.5f, 0.1f, 1, false, &Settings::batteryProtectCutoffV},
};
const int SETTING_COUNT = sizeof(SETTING_SPECS) / sizeof(SETTING_SPECS[0]);

inline float clampSetting(const SettingSpec& sp, float v) {
  if (sp.zeroOff && v == 0.0f) return 0.0f;
  return clampRange(v, sp.lo, sp.hi);
}

inline void clampSettings(Settings& s) {
  if (s.tripDays < 0)  s.tripDays = 0;
  if (s.tripDays > TRIP_MAX_DAYS) s.tripDays = TRIP_MAX_DAYS;
  for (const SettingSpec& sp : SETTING_SPECS) s.*sp.field = clampSetting(sp, s.*sp.field);
  s.pin[PIN_MAX_LEN] = '\0';
  clampFeatures(s.features);
  if (s.tzRule != TZ_RULE_EU && s.tzRule != TZ_RULE_NONE) {
    s.tzRule = TZ_RULE_EU;
    s.tzQuarterHours = 4;
  }
  if (s.tzQuarterHours < -48 || s.tzQuarterHours > 56) s.tzQuarterHours = 4;
}
