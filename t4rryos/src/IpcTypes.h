#pragma once

#include <Arduino.h>
#include <FreeRTOS.h>
#include <queue.h>
#include <semphr.h>

#include "Settings.h"
#include "logic/ChargeSource.h"
#include "logic/ChimePattern.h"
#include "logic/ClearGate.h"
#include "logic/EventCategory.h"
#include "logic/Features.h"
#include "logic/IoRoles.h"
#include "logic/Notices.h"

enum class BlockReason : uint8_t {
  None = 0, Cold, Hot, Sensor, Delay, MinOff, Storage, Ignition,
};

struct SharedControlState {
  float temp;
  bool valid;
  bool sensorSettled;     // before this, !valid is no fault
  bool chargeEnabled;
  bool tempAllows;
  bool ignitionOn;        // true without the ignition input
  float starterV;         // NAN while off
  BlockReason blockReason;
  bool minOffActive;
  bool onDelayActive;
  bool coldWarning;
  bool highWarning;
  bool highTempLockout;
  unsigned long waitRemainingMs;
  float targetPercent;
  uint8_t fullReason;   // FullReason
};

struct BatteryState {
  float busVoltage;
  float current;          // A, positive = into the battery
  float socPercent;
  float remainingAh;
  bool  valid;
  bool  synced;
  bool  estimateStale;
  bool  socUnknown;
  bool  bypassClosed;
  bool  chargeWhileCritical;
  bool  bpWarning;
  bool  implausible;          // disagrees with the resting voltage
  int   daysSinceFullSync;    // 0 without a clock
  float todayAh;
  float driftDays;            // < 0 = none open
  const char* chargeSource;   // a name in CHARGE_SOURCES
};

inline LearnedState withToday(LearnedState l, const BatteryState& b) {
  l.dayAh = b.todayAh;
  return l;
}

struct IoState { IoPortState port[IO_COUNT]; };

struct ReadingsState { float value[SERIAL_PORTS][READINGS_MAX]; };

struct ClockState {
  uint32_t unixTime;
  bool valid;
};

struct SettingsState {
  Settings settings;
  LearnedState learned;
  bool loaded;
  // "" = default
  char wifiPass[WIFI_PASS_MAX_LEN + 1];
  uint32_t appliedSeq = 0;   // last SettingsUpdate.seq stored
};

struct SettingsUpdate { Settings settings; uint32_t seq = 0; };
struct WifiUpdate { char pass[WIFI_PASS_MAX_LEN + 1]; };  // "" = default
struct LearnedUpdate  { LearnedState learned; bool justSynced = false; };
struct ClockSet       { uint32_t unixTime; };

struct SocPersistRequest {
  float    remainingAh;
  bool     synced;
  bool     valid;
  uint32_t unixTime;
  float    elapsedDays;  // set on load
  // INA228 CHARGE register at remainingAh; handoff is a SocSave.
  uint8_t  handoff;
  double   chargeC;
  bool     stale;
  bool     unknown;
  bool     sameChain;    // saved by the previous boot
  bool     elapsedKnown; // set on load, from the RTC
  uint32_t elapsedS;
  bool     driftOpen;
  double   driftNetAh;
  double   driftChargedAh;
  double   driftSeconds;
};

struct SocOverride {
  float socPercent;
  bool  markSynced;
};


enum class LogAction : uint8_t { Start = 1, Resolve = 2 };

struct PendingLogEvent {
  LogAction action;
  EventCategory category;
  float temp;
};

// The magic carries the format version.
#pragma pack(push, 1)
struct LogRecord {
  uint32_t magic;
  uint32_t id;
  uint16_t bootId;
  uint8_t  category;
  uint8_t  resolved;
  uint32_t startTimestampMs;
  uint32_t resolvedTimestampMs;
  uint32_t startUnix;
  int16_t  tempAtStartCentiC;
  int16_t  tempAtResolvedCentiC;
};
#pragma pack(pop)

const uint32_t LOG_RECORD_MAGIC = 0x4C4F4735;   // 'LOG5'
const int16_t LOG_TEMP_INVALID = 0x7FFF;
const uint8_t LOG_RESOLVED_NO_DURATION = 2;   // closed after a restart, no clock

inline bool logDurationS(const LogRecord& r, uint32_t& s) {
  if (r.resolved != 1) return false;
  s = (r.resolvedTimestampMs - r.startTimestampMs) / 1000UL;
  return true;
}

enum class LogCmd : uint8_t {
  Dump = 1, Clear = 2, DumpJson = 3, DumpAll = 4,
  DumpJsonBattery = 5, DumpJsonHardware = 6, DumpJsonFirmware = 7,
  AckFirmwareAlarm = 8,   // ends the firmware alarm
  DumpDiagSerial = 9, DumpDiagPortal = 10,   // CSV
  Wipe = 11,   // formats the filesystem, then restarts
};

// done counts clears and wipes; ok = read back empty
struct LogClearResult {
  uint32_t done;
  bool ok;
};
extern QueueHandle_t logClearResultQueue;

struct DiagNote {
  uint16_t code;
  int32_t  a;
  int32_t  b;
  uint32_t ms;
};
extern QueueHandle_t diagQueue;

struct DiagDumpLine {
  char text[256];
  bool isLast;   // text is empty then
};
extern QueueHandle_t diagSerialQueue;
extern QueueHandle_t diagPortalQueue;

struct LogDumpEntry {
  bool hasRecord;
  LogRecord record;
  bool hasPrev;
  LogRecord prevRecord;
  bool isLast;
};

extern QueueHandle_t stateQueue;
extern QueueHandle_t batteryStateQueue;
extern QueueHandle_t ioStateQueue;        // empty on hardware1
extern QueueHandle_t readingsQueue;       // empty without an adapter
extern QueueHandle_t clockQueue;
extern QueueHandle_t settingsStateQueue;
extern QueueHandle_t settingsUpdateQueue;
extern SemaphoreHandle_t settingsLock;    // Held while building and queueing a SettingsUpdate.
extern QueueHandle_t wifiUpdateQueue;
extern QueueHandle_t learnedUpdateQueue;

extern QueueHandle_t learnedResetQueue;
extern QueueHandle_t clockSetQueue;
extern QueueHandle_t socOverrideQueue;
extern QueueHandle_t socPersistQueue;
extern QueueHandle_t socLoadQueue;
extern QueueHandle_t logRequestQueue;
extern QueueHandle_t logCmdQueue;
extern QueueHandle_t logDumpLineQueue;
extern QueueHandle_t logJsonQueue;

// Drives the tick rates.
extern QueueHandle_t portalActiveQueue;
extern QueueHandle_t firmwareAlarmQueue;   // bool
extern QueueHandle_t faultPendingQueue;    // bool: a press acknowledges and opens the portal
extern QueueHandle_t faultAckQueue;        // bool: pressed
extern QueueHandle_t chimeHeardQueue;      // Chime of a notice, sounded and not held back
extern QueueHandle_t noticeFactsQueue;     // NoticeFacts; the readers add the time
extern QueueHandle_t noticeAnswerQueue;    // uint8_t, row of NOTICES
extern QueueHandle_t logCriticalQueue;     // bool

extern QueueHandle_t logClearGateQueue;

// force skips chimeAllowed().
struct ChirpRequest {
  Chime chime;
  bool force;
  bool atDevice;   // passes quiet hours
};
extern QueueHandle_t chirpQueue;

// Feature::Count with clear unmutes all.
struct MuteCmd {
  Feature feature;
  bool clear;
  bool untilBoot;
  uint32_t minutes;
};
extern QueueHandle_t muteCmdQueue;
extern QueueHandle_t muteStateQueue;

// true = up
extern QueueHandle_t portalCmdQueue;

// Printed by SerialCmdTask.
enum class SerialEventKind : uint8_t { Chime = 1, PortalUp, PortalDown, PinCleared, WifiDefault };
struct SerialEvent {
  SerialEventKind kind;
  uint8_t arg;          // Chime id
  bool muted;
  uint32_t ip;          // network order
};
extern QueueHandle_t serialEventQueue;

extern QueueHandle_t handoffQueue;
struct HandoffResult {
  bool ok;
  bool kept;
};
extern QueueHandle_t handoffDoneQueue;
