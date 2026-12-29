#include "DiagCode.h"

#undef F  // Arduino's flash-string macro
#define I DiagSeverity::Info
#define W DiagSeverity::Warn
#define F DiagSeverity::Fault

const DiagCodeInfo DIAG_CODES[] = {
  {DiagCode::InaRead,        "INA_READ",        W, "failed reads: 1 V + 2 I + 4 charge", "failures in a row"},
  {DiagCode::InaLost,        "INA_LOST",        F, "failures in a row", "-"},
  {DiagCode::InaConfig,      "INA_CONFIG",      F, "1 boot / 2 retry", "-"},
  {DiagCode::CounterStart,   "COUNTER_START",   I, "0 no file / 1 register / 2 stored minus unseen loss", "register unused: 1 not saved + 2 other boot + 4 INA lost power + 8 INA out"},
  {DiagCode::StepRejected,   "STEP_REJECTED",   F, "step mAh", "limit mAh"},
  {DiagCode::SocFile,        "SOC_FILE",        W, "1 missing / 2 unreadable", "-"},
  {DiagCode::DriftSample,    "DRIFT_SAMPLE",    I, "counted in minus out mAh between full syncs", "hours"},
  {DiagCode::DriftCharged,   "DRIFT_CHARGED",   I, "counted in 0.1 Ah", "samples stored"},
  {DiagCode::DriftFit,       "DRIFT_FIT",       I, "unseen loss mAh per day", "charge loss ppm"},
  {DiagCode::FullSync,       "FULL_SYNC",       I, "counter before 0.1 %", "hours since last sync (0 unknown)"},
  {DiagCode::OcvCheck,       "OCV_CHECK",       I, "counter 0.1 %", "resting voltage 0.1 %"},
  {DiagCode::OcvReinit,      "OCV_REINIT",      I, "before 0.1 %", "after 0.1 %"},
  {DiagCode::SocImplausible, "SOC_IMPLAUSIBLE", F, "-", "-"},
  {DiagCode::SocSet,         "SOC_SET",         I, "set to 0.1 %", "1 marked synced"},
  {DiagCode::BatteryLow,     "BATTERY_LOW",     W, "-", "-"},
  {DiagCode::SocUnsynced,    "SOC_UNSYNCED",    W, "-", "-"},
  {DiagCode::SocClamped,     "SOC_CLAMPED",     I, "cut uAh", "0 empty / 1 full"},
  {DiagCode::BpWarning,      "BP_WARNING",      W, "voltage mV", "cutoff mV"},
  {DiagCode::CurrentHigh,    "CURRENT_HIGH",    W, "current cA", "-"},
  {DiagCode::InaChip,        "INA_CHIP",        F, "manufacturer ID", "device ID"},

  {DiagCode::TempRead,       "TEMP_READ",       W, "reading 0.01 C", "failures in a row"},
  {DiagCode::SensorError,    "SENSOR_ERROR",    F, "-", "-"},
  {DiagCode::HighTemp,       "HIGH_TEMP",       W, "temperature 0.01 C", "-"},
  {DiagCode::ColdBlock,      "COLD_BLOCK",      I, "temperature 0.01 C", "-"},
  {DiagCode::ChargeWhileBlocked, "CHARGE_WHILE_BLOCKED", F, "temperature 0.01 C", "-"},
  {DiagCode::BypassClosed,   "BYPASS_CLOSED",   W, "-", "-"},
  {DiagCode::ChargeOutput,   "CHARGE_OUTPUT",   I, "1 on / 0 off", "block reason"},
  {DiagCode::Brownout,       "BROWNOUT",        F, "-", "-"},

  {DiagCode::FsWrite,        "FS_WRITE",        F, "file", "bytes written (-1 not opened)"},
  {DiagCode::FsRead,         "FS_READ",         W, "file", "bytes read (-1 not opened)"},
  {DiagCode::FsMount,        "FS_MOUNT",        F, "-", "-"},
  {DiagCode::FsFull,         "FS_FULL",         W, "used KB", "total KB"},

  {DiagCode::RtcRead,        "RTC_READ",        W, "1 bus / 2 time lost", "-"},
  {DiagCode::RtcMissing,     "RTC_MISSING",     F, "-", "-"},
  {DiagCode::RtcWrite,       "RTC_WRITE",       F, "-", "-"},
  {DiagCode::ClockJump,      "CLOCK_JUMP",      W, "RTC minus expected s", "-"},
  {DiagCode::RtcChip,        "RTC_CHIP",        F, "status register", "temperature registers"},

  {DiagCode::Watchdog,       "WATCHDOG",        F, "task", "-"},
  {DiagCode::Crash,          "CRASH",           F, "faulting address", "task"},
  {DiagCode::StackLow,       "STACK_LOW",       W, "task", "free bytes"},
  {DiagCode::HeapLow,        "HEAP_LOW",        W, "free bytes", "-"},
  {DiagCode::QueueFull,      "QUEUE_FULL",      W, "queue", "dropped"},
  {DiagCode::SlowLoop,       "SLOW_LOOP",       W, "task", "gap ms"},
  {DiagCode::StackOverflow,  "STACK_OVERFLOW",  F, "task", "-"},
  {DiagCode::OutOfMemory,    "OUT_OF_MEMORY",   F, "task", "-"},
  {DiagCode::FirmwareAlarm,  "FIRMWARE_ALARM",  F, "resets in a row", "-"},

  {DiagCode::ApFailed,       "AP_FAILED",       F, "-", "-"},
  {DiagCode::MdnsFailed,     "MDNS_FAILED",     W, "-", "-"},
  {DiagCode::DumpTimeout,    "DUMP_TIMEOUT",    W, "1 console log / 2 portal log / 3 diag", "-"},
  {DiagCode::PinWrong,       "PIN_WRONG",       I, "-", "-"},
  {DiagCode::HandoffFailed,  "HANDOFF_FAILED",  F, "1 timeout / 2 not saved", "-"},

  {DiagCode::CanChip,        "CAN_CHIP",        W, "status register", "-"},
  {DiagCode::IoOutput,       "IO_OUTPUT",       I, "terminal", "1 on / 0 off"},
  {DiagCode::IoOverload,     "IO_OVERLOAD",     W, "terminal", "-"},
  {DiagCode::IoNoLoad,       "IO_NO_LOAD",      I, "terminal", "-"},
  {DiagCode::AdaptersOff,    "ADAPTERS_OFF",    W, "resets in a row", "-"},

  {DiagCode::Boot,           "BOOT",            I, "reset cause", "task"},
  {DiagCode::LogCleared,     "LOG_CLEARED",     I, "-", "-"},
  {DiagCode::ClockSet,       "CLOCK_SET",       I, "new minus old s", "-"},
  {DiagCode::Health,         "HEALTH",          I, "lowest free heap bytes", "lowest free stack bytes"},
  {DiagCode::RestartPlanned, "RESTART_PLANNED", I, "1 bootloader", "-"},
  {DiagCode::FactoryReset,   "FACTORY_RESET",   I, "-", "-"},
  {DiagCode::FirmwareAlarmAck, "FIRMWARE_ALARM_ACK", I, "-", "-"},
  {DiagCode::LearnedForgotten, "LEARNED_FORGOTTEN", I, "-", "-"},
  {DiagCode::DiagTableFull,  "DIAG_TABLE_FULL", W, "code", "-"},
};

#undef I
#undef W
#undef F

const int DIAG_CODE_COUNT = sizeof(DIAG_CODES) / sizeof(DIAG_CODES[0]);

const DiagCodeInfo* diagInfo(uint16_t code) {
  for (int i = 0; i < DIAG_CODE_COUNT; i++) {
    if ((uint16_t)DIAG_CODES[i].code == code) return &DIAG_CODES[i];
  }
  return nullptr;
}

const char* diagSeverityName(DiagSeverity s) {
  switch (s) {
    case DiagSeverity::Warn:  return "warn";
    case DiagSeverity::Fault: return "fault";
    default:                  return "info";
  }
}

DiagCode diagCodeFor(EventCategory c) {
  switch (c) {
    case EventCategory::SensorError:        return DiagCode::SensorError;
    case EventCategory::HighTemp:           return DiagCode::HighTemp;
    case EventCategory::ColdBlock:          return DiagCode::ColdBlock;
    case EventCategory::BatteryLow:         return DiagCode::BatteryLow;
    case EventCategory::SocUnsynced:        return DiagCode::SocUnsynced;
    case EventCategory::ChargeWhileBlocked: return DiagCode::ChargeWhileBlocked;
    case EventCategory::SocImplausible:     return DiagCode::SocImplausible;
    case EventCategory::Crash:              return DiagCode::Crash;
    case EventCategory::StackOverflow:      return DiagCode::StackOverflow;
    case EventCategory::OutOfMemory:        return DiagCode::OutOfMemory;
    case EventCategory::Brownout:           return DiagCode::Brownout;
    case EventCategory::FirmwareAlarmAck:   return DiagCode::FirmwareAlarmAck;
    default:                                return DiagCode::Watchdog;
  }
}
