#include "Watchdog.h"

#include <cstring>

#include "../Config.h"

namespace {
const char* const kBeatNames[] = {"Charge", "Battery", "Portal", "SerialCmd", "FlashLog", "Ports"};
static_assert(sizeof(kBeatNames) / sizeof(kBeatNames[0]) == (size_t)Beat::Count, "every task needs a name");
// As in System.cpp's xTaskCreate calls.
const char* const kTaskNames[] = {"Charge", "Battery", "Portal", "SerialCmd", "FlashLog", "Ports"};
static_assert(sizeof(kTaskNames) / sizeof(kTaskNames[0]) == (size_t)Beat::Count, "every task needs a name");
const char* const kCauseNames[] = {"power", "restart", "run pin", "debug", "glitch", "brownout", "unknown",
                                   "watchdog", "crash", "stack overflow", "out of memory"};
static_assert(sizeof(kCauseNames) / sizeof(kCauseNames[0]) == (size_t)ResetCause::Count, "every cause needs a name");
}

const char* beatName(Beat b) {
  return (uint8_t)b < (uint8_t)Beat::Count ? kBeatNames[(uint8_t)b] : "";
}

uint32_t beatLimitMs(Beat b) {
  switch (b) {
    case Beat::Charge:   return WDT_BEAT_CHARGE_MS;
    case Beat::Battery:  return WDT_BEAT_BATTERY_MS;
    case Beat::Portal:   return WDT_BEAT_PORTAL_MS;
    case Beat::Serial:   return WDT_BEAT_SERIAL_MS;
    case Beat::FlashLog: return WDT_BEAT_FLASHLOG_MS;
    case Beat::Ports:    return WDT_BEAT_PORTS_MS;
    default:             return 0;
  }
}

uint32_t beatAgeMs(uint32_t lastMs, uint32_t nowMs) {
  int32_t d = (int32_t)(nowMs - lastMs);
  return d > 0 ? (uint32_t)d : 0;
}

Beat stuckBeat(const volatile uint32_t* lastMs, uint32_t nowMs, int board) {
  for (uint8_t i = 0; i < (uint8_t)Beat::Count; i++) {
    if ((Beat)i == Beat::Ports && board != 2) continue;
    if (beatAgeMs(lastMs[i], nowMs) > beatLimitMs((Beat)i)) return (Beat)i;
  }
  return Beat::Count;
}

Beat beatFromTaskName(const char* name) {
  if (!name) return Beat::Count;
  for (uint8_t i = 0; i < (uint8_t)Beat::Count; i++) {
    if (strcmp(name, kTaskNames[i]) == 0) return (Beat)i;
  }
  return Beat::Count;
}

const char* resetCauseName(ResetCause c) {
  return (uint8_t)c < (uint8_t)ResetCause::Count ? kCauseNames[(uint8_t)c] : "unknown";
}

ResetCause resolveResetCause(ResetCause chip, uint32_t scratch, Beat& beat) {
  bool ours = (scratch & 0xFFFF0000UL) == WDT_MARK;
  ResetCause noted = (ResetCause)((scratch >> 8) & 0xFF);
  uint8_t task = scratch & 0xFF;
  beat = ours && task < (uint8_t)Beat::Count ? (Beat)task : Beat::Count;

  if (chip == ResetCause::Watchdog) {
    if (!(ours && noted == ResetCause::Watchdog)) beat = Beat::Count;
    return ResetCause::Watchdog;
  }
  if (chip == ResetCause::Restart && ours &&
      (noted == ResetCause::Crash || noted == ResetCause::StackOverflow ||
       noted == ResetCause::OutOfMemory)) {
    return noted;
  }
  beat = Beat::Count;
  return chip;
}

bool resetLogCategory(ResetCause c, Beat b, EventCategory& out) {
  switch (c) {
    case ResetCause::Watchdog:
      switch (b) {
        case Beat::Charge:   out = EventCategory::WatchdogCharge; break;
        case Beat::Battery:  out = EventCategory::WatchdogBattery; break;
        case Beat::Portal:   out = EventCategory::WatchdogPortal; break;
        case Beat::Serial:   out = EventCategory::WatchdogSerial; break;
        case Beat::FlashLog: out = EventCategory::WatchdogFlashLog; break;
        case Beat::Ports:    out = EventCategory::WatchdogPorts; break;
        default:             out = EventCategory::Watchdog; break;
      }
      return true;
    case ResetCause::Crash:         out = EventCategory::Crash; return true;
    case ResetCause::StackOverflow: out = EventCategory::StackOverflow; return true;
    case ResetCause::OutOfMemory:   out = EventCategory::OutOfMemory; return true;
    case ResetCause::Brownout:      out = EventCategory::Brownout; return true;
    default:                        return false;
  }
}

bool inaKeptPower(bool readOk, uint16_t calBeforeConfig, uint16_t calAfterConfig) {
  return readOk && calBeforeConfig == calAfterConfig && calBeforeConfig != INA228_SHUNT_CAL_POR;
}

bool counterContinues(SocSave saved, bool sameChain, bool inaKeptPower) {
  return saved != SocSave::Plain && sameChain && inaKeptPower;
}

bool resetWorthLogging(EventCategory c, bool haveNewest, EventCategory newest,
                       uint32_t newestUnix, uint32_t nowUnix, bool clockValid) {
  if (!haveNewest || newest != c) return true;
  if (!clockValid || newestUnix == 0 || nowUnix < newestUnix) return false;
  return nowUnix - newestUnix >= RESET_LOG_REPEAT_S;
}

bool programReset(ResetCause c) {
  return c == ResetCause::Watchdog || c == ResetCause::Crash ||
         c == ResetCause::StackOverflow || c == ResetCause::OutOfMemory;
}

uint8_t streakFromScratch(uint32_t scratch) {
  return (scratch & 0xFFFF0000UL) == STREAK_MARK ? (uint8_t)(scratch & 0xFF) : 0;
}

bool countsForFirmwareAlarm(EventCategory c) {
  return c != EventCategory::FirmwareAlarmAck && strcmp(categoryGroup(c), "firmware") == 0;
}

bool firmwareAlarmDue(uint8_t streak, uint16_t entriesSinceAck) {
  return streak >= FW_ALARM_STREAK || entriesSinceAck >= FW_ALARM_ENTRIES;
}
