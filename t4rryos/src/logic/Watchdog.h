#pragma once

#include <Arduino.h>

#include "EventCategory.h"


// Ports runs on hardware2 only.
enum class Beat : uint8_t { Charge = 0, Battery, Portal, Serial, FlashLog, Ports, Count };

const char* beatName(Beat b);

uint32_t beatLimitMs(Beat b);

// The other core writes lastMs: it may be newer than nowMs.
uint32_t beatAgeMs(uint32_t lastMs, uint32_t nowMs);

Beat stuckBeat(const volatile uint32_t* lastMs, uint32_t nowMs, int board);

Beat beatFromTaskName(const char* name);

enum class ResetCause : uint8_t {
  Power = 0, Restart, RunPin, Debug, Glitch, Brownout, Unknown,
  Watchdog,
  Crash,
  StackOverflow,
  OutOfMemory,
  Count
};
const char* resetCauseName(ResetCause c);

// 'WD', cause, task
const uint32_t WDT_MARK = 0x57440000;
inline uint32_t resetMark(ResetCause c, Beat b) {
  return WDT_MARK | (uint32_t)(uint8_t)c << 8 | (uint8_t)b;
}

// The chip reports a crash as Restart.
ResetCause resolveResetCause(ResetCause chip, uint32_t scratch, Beat& beat);

bool programReset(ResetCause c);

const uint32_t STREAK_MARK = 0x53540000;   // 'ST'
inline uint32_t streakMark(uint8_t n) { return STREAK_MARK | n; }
uint8_t streakFromScratch(uint32_t scratch);

bool countsForFirmwareAlarm(EventCategory c);

bool firmwareAlarmDue(uint8_t streak, uint16_t entriesSinceAck);

bool resetLogCategory(ResetCause c, Beat b, EventCategory& out);

// Without a clock: once per category.
bool resetWorthLogging(EventCategory c, bool haveNewest, EventCategory newest,
                       uint32_t newestUnix, uint32_t nowUnix, bool clockValid);

enum class SocSave : uint8_t {
  Plain = 0,      // no register reading
  Handoff = 1,    // planned restart
  Register = 2,   // CHARGE register read in the same tick
};

// After power-up; ours is about 1875 at 100 A and 750 uOhm.
const uint16_t INA228_SHUNT_CAL_POR = 0x1000;

// Our SHUNT_CAL still set: the INA228 kept counting.
bool inaKeptPower(bool readOk, uint16_t calBeforeConfig, uint16_t calAfterConfig);

bool counterContinues(SocSave saved, bool sameChain, bool inaKeptPower);
