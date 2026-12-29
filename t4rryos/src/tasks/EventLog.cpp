#include <Arduino.h>
#include <Wire.h>
#include <LittleFS.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>

#include "../Config.h"
#include "../IpcTypes.h"
#include "../drivers/Rtc.h"
#include "../logic/RtcLookup.h"
#include "../logic/SoftClock.h"
#include "../logic/CivilTime.h"
#include "../logic/WifiPassword.h"
#include "../logic/LogSlots.h"
#include "DiagLog.h"
#include "EventLog.h"
#include "FlashFiles.h"

#include <cstring>
#include "../System.h"

static const int RESOLVE_SCAN_LIMIT = 32;

namespace EventLog {

void requestStart(EventCategory category, float temp) {
  PendingLogEvent event;
  event.action = LogAction::Start;
  event.category = category;
  event.temp = temp;
  if (xQueueSend(logRequestQueue, &event, 0) != pdTRUE) Diag::noteQueueFull(DiagQueue::LogRequest);
}

void requestResolve(EventCategory category, float temp) {
  PendingLogEvent event;
  event.action = LogAction::Resolve;
  event.category = category;
  event.temp = temp;
  if (xQueueSend(logRequestQueue, &event, 0) != pdTRUE) Diag::noteQueueFull(DiagQueue::LogRequest);
}

const char* categoryName(EventCategory category) {
  switch (category) {
    case EventCategory::SensorError: return "SENSOR ERROR";
    case EventCategory::HighTemp:    return "HIGH TEMP";
    case EventCategory::ColdBlock:   return "COLD BLOCK";
    case EventCategory::BatteryLow:  return "BATTERY LOW";
    case EventCategory::SocUnsynced: return "SOC UNSYNCED";
    case EventCategory::ChargeWhileBlocked: return "CHARGE WHILE BLOCKED";
    case EventCategory::SocImplausible:     return "SOC IMPLAUSIBLE";
    case EventCategory::WatchdogCharge:     return "WATCHDOG CHARGE";
    case EventCategory::WatchdogBattery:    return "WATCHDOG BATTERY";
    case EventCategory::WatchdogPortal:     return "WATCHDOG PORTAL";
    case EventCategory::WatchdogSerial:     return "WATCHDOG SERIALCMD";
    case EventCategory::WatchdogFlashLog:   return "WATCHDOG FLASHLOG";
    case EventCategory::Watchdog:           return "WATCHDOG";
    case EventCategory::Crash:              return "CRASH";
    case EventCategory::StackOverflow:      return "STACK OVERFLOW";
    case EventCategory::OutOfMemory:        return "OUT OF MEMORY";
    case EventCategory::Brownout:           return "BROWNOUT";
    case EventCategory::FirmwareAlarmAck:   return "FIRMWARE ALARM ACK";
    case EventCategory::WatchdogPorts:      return "WATCHDOG PORTS";
    default:                         return "UNKNOWN";
  }
}

}

static LogRecord segment[LOG_SEGMENT_RECORDS];
static int segmentHeld = -1;
static_assert(sizeof(segment) <= 4096, "a segment is one flash block");
static_assert(LOG_CAPACITY % LOG_SEGMENT_RECORDS == 0, "whole segments");

static void segmentPath(int seg, char* buf, size_t size) {
  snprintf(buf, size, "%s/s%02d.bin", LOG_DIR, seg);
}

static void holdSegment(int seg) {
  if (seg == segmentHeld) return;
  memset(segment, 0, sizeof(segment));
  char path[32];
  segmentPath(seg, path, sizeof(path));
  File f = LittleFS.open(path, "r");
  if (f) {
    size_t n = f.readBytes((char*)segment, sizeof(segment));
    f.close();
    if (n != sizeof(segment)) Diag::note(DiagCode::FsRead, (int32_t)DiagFile::LogRecord, (int32_t)n);
  } else if (LittleFS.exists(path)) {
    Diag::note(DiagCode::FsRead, (int32_t)DiagFile::LogRecord, -1);
  }
  segmentHeld = seg;
}

static bool readRecordAtId(uint32_t id, LogRecord& out) {
  holdSegment(logSegment(id));
  out = segment[logIndex(id)];
  return out.magic == LOG_RECORD_MAGIC && out.id == id;
}

// LittleFS swaps the file in on close.
static void writeRecordAtId(uint32_t id, const LogRecord& record) {
  int seg = logSegment(id);
  holdSegment(seg);
  segment[logIndex(id)] = record;
  char path[32];
  segmentPath(seg, path, sizeof(path));
  File f = LittleFS.open(path, "w");
  if (!f) {
    segmentHeld = -1;
    return noteWrite(DiagFile::LogRecord, -1, sizeof(segment));
  }
  size_t n = f.write((const uint8_t*)segment, sizeof(segment));
  f.close();
  if (n != sizeof(segment)) segmentHeld = -1;
  noteWrite(DiagFile::LogRecord, (long)n, sizeof(segment));
}

static bool removeOldSlots() {
  bool found = false;
  Dir dir = LittleFS.openDir(LOG_DIR);
  while (dir.next()) {
    System::heartbeat(Beat::FlashLog);
    if (!dir.isFile() || !isOldLogSlot(dir.fileName().c_str())) continue;
    char path[48];
    snprintf(path, sizeof(path), "%s/%s", LOG_DIR, dir.fileName().c_str());
    LittleFS.remove(path);
    found = true;
  }
  return found;
}

static void noteCategory(EventCategory c, float temp) {
  if (c >= EventCategory::WatchdogCharge && c <= EventCategory::Brownout) return;
  Diag::note(diagCodeFor(c), isnan(temp) ? 0 : (int32_t)lroundf(temp * 100.0f));
}

static void appendStart(EventCategory category, float temp, LogMeta& meta, uint32_t nowUnix) {
  LogRecord record;
  record.magic = LOG_RECORD_MAGIC;
  record.id = meta.nextSeq;
  record.bootId = (uint16_t)meta.bootCounter;
  record.category = (uint8_t)category;
  record.resolved = 0;
  record.startTimestampMs = millis();
  record.resolvedTimestampMs = 0;
  record.startUnix = nowUnix;
  record.tempAtStartCentiC = isnan(temp) ? LOG_TEMP_INVALID : (int16_t)(temp * 100.0f);
  record.tempAtResolvedCentiC = LOG_TEMP_INVALID;
  noteCategory(category, temp);

  writeRecordAtId(record.id, record);
  meta.nextSeq++;
  writeMeta(meta);
}

static bool newestOfCategory(EventCategory category, const LogMeta& meta, LogRecord& out) {
  uint32_t oldestSeq = (meta.nextSeq > (uint32_t)LOG_CAPACITY) ? (meta.nextSeq - LOG_CAPACITY) : 0;
  for (int offset = 0; offset < RESOLVE_SCAN_LIMIT && (uint32_t)offset < meta.nextSeq; offset++) {
    uint32_t id = meta.nextSeq - 1 - offset;
    if (id < oldestSeq) break;
    if (readRecordAtId(id, out) && out.category == (uint8_t)category) return true;
  }
  return false;
}

// Undated entries always count.
static uint16_t firmwareEntriesSinceAck(const LogMeta& meta, uint32_t nowUnix, bool clockValid) {
  uint32_t oldestSeq = (meta.nextSeq > (uint32_t)LOG_CAPACITY) ? (meta.nextSeq - LOG_CAPACITY) : 0;
  uint16_t n = 0;
  for (uint32_t offset = 0; offset < 256 && offset < meta.nextSeq; offset++) {
    System::heartbeat(Beat::FlashLog);
    uint32_t id = meta.nextSeq - 1 - offset;
    if (id < oldestSeq) break;
    LogRecord r;
    if (!readRecordAtId(id, r)) continue;
    if (r.category == (uint8_t)EventCategory::FirmwareAlarmAck) break;
    if (clockValid && r.startUnix != 0 && nowUnix > r.startUnix &&
        nowUnix - r.startUnix > FW_ALARM_WINDOW_S) break;
    if (countsForFirmwareAlarm((EventCategory)r.category)) n++;
  }
  return n;
}

static void publishFirmwareAlarm(bool on) {
  xQueueOverwrite(firmwareAlarmQueue, &on);
}

static void publishLogCritical(bool on) {
  xQueueOverwrite(logCriticalQueue, &on);
}

static bool logHoldsCritical(const LogMeta& meta) {
  uint32_t oldestSeq = (meta.nextSeq > (uint32_t)LOG_CAPACITY) ? (meta.nextSeq - LOG_CAPACITY) : 0;
  for (uint32_t id = oldestSeq; id < meta.nextSeq; id++) {
    System::heartbeat(Beat::FlashLog);
    LogRecord r;
    if (readRecordAtId(id, r) && isCriticalEvent((EventCategory)r.category)) return true;
  }
  return false;
}

static void appendEvent(EventCategory category, LogMeta& meta, uint32_t nowUnix) {
  LogRecord record;
  record.magic = LOG_RECORD_MAGIC;
  record.id = meta.nextSeq;
  record.bootId = (uint16_t)meta.bootCounter;
  record.category = (uint8_t)category;
  record.resolved = 1;
  record.startTimestampMs = millis();
  record.resolvedTimestampMs = record.startTimestampMs;
  record.startUnix = nowUnix;
  record.tempAtStartCentiC = LOG_TEMP_INVALID;
  record.tempAtResolvedCentiC = LOG_TEMP_INVALID;
  noteCategory(category, NAN);

  writeRecordAtId(record.id, record);
  meta.nextSeq++;
  writeMeta(meta);
}

static void resolveLatestUnresolved(EventCategory category, float temp, const LogMeta& meta,
                                    uint32_t nowUnix, bool clockValid) {
  if (meta.nextSeq == 0) return;
  uint32_t oldestSeq = (meta.nextSeq > (uint32_t)LOG_CAPACITY) ? (meta.nextSeq - LOG_CAPACITY) : 0;

  for (int offset = 0; offset < RESOLVE_SCAN_LIMIT; offset++) {
    if ((uint32_t)offset >= meta.nextSeq) break;
    uint32_t id = meta.nextSeq - 1 - offset;
    if (id < oldestSeq) break;

    LogRecord record;
    if (!readRecordAtId(id, record)) continue;
    if (record.resolved) continue;
    if ((EventCategory)record.category != category) continue;

    record.resolved = 1;
    record.resolvedTimestampMs = millis();
    // millis() restarted: duration by the clock, if any.
    if (record.bootId != (uint16_t)meta.bootCounter) {
      uint32_t s = nowUnix - record.startUnix;
      if (clockValid && record.startUnix != 0 && nowUnix >= record.startUnix && s < 4294967UL) {
        record.resolvedTimestampMs = record.startTimestampMs + s * 1000UL;
      } else {
        record.resolved = LOG_RESOLVED_NO_DURATION;
      }
    }
    record.tempAtResolvedCentiC = isnan(temp) ? LOG_TEMP_INVALID : (int16_t)(temp * 100.0f);
    writeRecordAtId(id, record);
    return;
  }
}

static bool clearAll(LogMeta& meta) {
  segmentHeld = -1;
  Dir dir = LittleFS.openDir(LOG_DIR);
  while (dir.next()) {
    System::heartbeat(Beat::FlashLog);
    if (!dir.isFile()) continue;
    char path[48];
    snprintf(path, sizeof(path), "%s/%s", LOG_DIR, dir.fileName().c_str());
    LittleFS.remove(path);
  }
  meta.nextSeq = 0;
  writeMeta(meta);

  bool ok = true;
  Dir check = LittleFS.openDir(LOG_DIR);
  while (check.next()) {
    if (check.isFile() && strcmp(check.fileName().c_str(), "meta.bin") != 0) ok = false;
  }
  LogMeta back;
  ok = ok && readMeta(back) && back.nextSeq == 0;
  return DiagLog::clear() && ok;
}

// Only /log/meta.bin and the new summary remain.
static bool wipeAll(LogMeta& meta) {
  bool ok = LittleFS.format() && LittleFS.begin();
  if (!LittleFS.exists(LOG_DIR)) LittleFS.mkdir(LOG_DIR);
  ok = clearAll(meta) && ok;
  Dir root = LittleFS.openDir("/");
  while (root.next()) {
    String name = root.fileName();
    if (root.isFile() || (name != "log" && name != "diag")) ok = false;
  }
  return ok;
}

static void formatDurationSuffix(const LogRecord& record, char* buf, size_t size) {
  uint32_t durS;
  if (!logDurationS(record, durS)) {
    buf[0] = '\0';
    return;
  }
  if (durS >= 60) {
    snprintf(buf, size, "  for %lum%02lus", durS / 60UL, durS % 60UL);
  } else {
    snprintf(buf, size, "  for %lus", durS);
  }
}

static void formatTempPart(const LogRecord& record, char* buf, size_t size) {
  float startC = (record.tempAtStartCentiC == LOG_TEMP_INVALID) ? NAN : record.tempAtStartCentiC / 100.0f;

  if (!record.resolved) {
    if (isnan(startC)) snprintf(buf, size, "--");
    else snprintf(buf, size, "%.1f C", startC);
    return;
  }

  float resolvedC = (record.tempAtResolvedCentiC == LOG_TEMP_INVALID) ? NAN : record.tempAtResolvedCentiC / 100.0f;
  if (isnan(startC) && isnan(resolvedC)) snprintf(buf, size, "--");
  else snprintf(buf, size, "%.1f C -> %.1f C", startC, resolvedC);
}

static void formatWhen(const LogRecord& record, bool hasPrev, const LogRecord& prev,
                       char* buf, size_t size) {
  if (record.startUnix != 0) {
    CivilTime t = unixToCivil(record.startUnix);
    snprintf(buf, size, "%04d-%02u-%02u %02u:%02u",
             t.year, (unsigned)t.month, (unsigned)t.day,
             (unsigned)t.hour, (unsigned)t.minute);
    return;
  }
  if (!hasPrev) {
    snprintf(buf, size, "(first entry)");
  } else if (record.bootId != prev.bootId) {
    snprintf(buf, size, "-> restart ->");
  } else {
    uint32_t deltaS = (record.startTimestampMs - prev.startTimestampMs) / 1000UL;
    if (deltaS >= 60) snprintf(buf, size, "+%lum%02lus", deltaS / 60UL, deltaS % 60UL);
    else snprintf(buf, size, "+%lus", deltaS);
  }
}

void EventLog::formatRecordLine(const LogRecord& record, bool hasPrev, const LogRecord& prev,
                                char* buf, size_t size) {
  char tempPart[32];
  formatTempPart(record, tempPart, sizeof(tempPart));

  char durationPart[24];
  formatDurationSuffix(record, durationPart, sizeof(durationPart));

  char whenPart[24];
  formatWhen(record, hasPrev, prev, whenPart, sizeof(whenPart));

  snprintf(buf, size, "#%lu  %s  %s  %s%s  %s",
           (unsigned long)record.id,
           EventLog::categoryName((EventCategory)record.category),
           record.resolved ? "resolved" : "unresolved",
           tempPart, durationPart, whenPart);
}

// A reader that gives up must not block this task.
static const TickType_t DUMP_SEND_TIMEOUT = pdMS_TO_TICKS(3000);

static bool dumpSend(QueueHandle_t target, const LogDumpEntry& entry) {
  return xQueueSend(target, &entry, DUMP_SEND_TIMEOUT) == pdTRUE;
}

static void dumpAll(const LogMeta& meta, QueueHandle_t target, int maxEntries, const char* group = nullptr) {
  LogDumpEntry stale;
  while (xQueueReceive(target, &stale, 0) == pdTRUE) { }

  int total = (int)min(meta.nextSeq, (uint32_t)LOG_CAPACITY);

  if (total == 0) {
    LogDumpEntry entry = {};
    entry.hasRecord = false;
    entry.isLast = true;
    dumpSend(target, entry);
    return;
  }

  uint32_t oldestSeq = (meta.nextSeq > (uint32_t)LOG_CAPACITY) ? (meta.nextSeq - LOG_CAPACITY) : 0;

  // 0 = everything
  int first = 0;
  if (maxEntries > 0 && total > maxEntries) first = total - maxEntries;
  if (group) {
    int found = 0;
    first = total;
    while (first > 0 && (maxEntries == 0 || found < maxEntries)) {
      System::heartbeat(Beat::FlashLog);
      LogRecord r;
      first--;
      if (readRecordAtId(oldestSeq + first, r) && strcmp(categoryGroup((EventCategory)r.category), group) == 0) {
        found++;
      }
    }
  }

  LogRecord prev;
  bool hasPrev = false;

  for (int i = first; i < total; i++) {
    System::heartbeat(Beat::FlashLog);
    LogDumpEntry entry = {};
    entry.hasRecord = readRecordAtId(oldestSeq + i, entry.record);
    entry.isLast = (i == total - 1);
    if (group && entry.hasRecord &&
        strcmp(categoryGroup((EventCategory)entry.record.category), group) != 0) {
      if (!entry.isLast) continue;
      entry.hasRecord = false;   // only so the end still arrives
    }
    entry.hasPrev = hasPrev;
    entry.prevRecord = prev;

    if (entry.hasRecord) {
      prev = entry.record;
      hasPrev = true;
    }
    if (!dumpSend(target, entry)) return;
  }
}

static void checkFsUsage() {
  FSInfo info;
  if (!LittleFS.info(info) || info.totalBytes == 0) return;
  if (info.usedBytes * 100 > info.totalBytes * (size_t)DIAG_FS_FULL_PERCENT) {
    Diag::note(DiagCode::FsFull, (int32_t)(info.usedBytes / 1024), (int32_t)(info.totalBytes / 1024));
  }
}

static void noteBoot() {
  ResetCause cause = System::resetCause();
  int32_t task = (int32_t)System::resetBeat();
  Diag::note(DiagCode::Boot, (int32_t)cause, task);
  switch (cause) {
    case ResetCause::Watchdog:      Diag::note(DiagCode::Watchdog, task); break;
    case ResetCause::Crash:         Diag::note(DiagCode::Crash, (int32_t)System::faultPc(), task); break;
    case ResetCause::StackOverflow: Diag::note(DiagCode::StackOverflow, task); break;
    case ResetCause::OutOfMemory:   Diag::note(DiagCode::OutOfMemory, task); break;
    case ResetCause::Brownout:      Diag::note(DiagCode::Brownout); break;
    default: break;
  }
}

struct Health {
  uint32_t minHeap = UINT32_MAX;
  uint32_t minStack = UINT32_MAX;
  bool stackLow[(uint8_t)Beat::Count] = {};
};

static void checkHealth(Health& h) {
  for (uint8_t i = 0; i < (uint8_t)Beat::Count; i++) {
    uint32_t free = System::stackFreeBytes((Beat)i);
    if (free == 0) continue;
    if (free < h.minStack) h.minStack = free;
    if (free < DIAG_STACK_LOW_BYTES && !h.stackLow[i]) {
      Diag::note(DiagCode::StackLow, i, (int32_t)free);
      h.stackLow[i] = true;
    }
  }
  uint32_t heap = (uint32_t)rp2040.getFreeHeap();
  if (heap < DIAG_HEAP_LOW_BYTES && heap < h.minHeap) Diag::note(DiagCode::HeapLow, (int32_t)heap);
  if (heap < h.minHeap) h.minHeap = heap;
}

static void publishClearResult(bool ok) {
  LogClearResult r = {0, false};
  xQueuePeek(logClearResultQueue, &r, 0);
  r.done++;
  r.ok = ok;
  xQueueOverwrite(logClearResultQueue, &r);
}

// Then on the RAM clock.
static bool rtcIdentified() {
  int32_t a, b;
  if (Rtc::identified(a, b)) return true;
  Diag::note(DiagCode::RtcChip, a, b);
  return false;
}

void FlashLogTask(void* pvParameters) {
  (void)pvParameters;

  if (!LittleFS.begin()) Diag::note(DiagCode::FsMount);
  if (!LittleFS.exists(LOG_DIR)) LittleFS.mkdir(LOG_DIR);

  Wire.setSDA(PIN_SDA);
  Wire.setSCL(PIN_SCL);
  Wire.begin();
  bool rtcPresent = Rtc::begin(Wire);

  LogMeta meta;
  if (!readMeta(meta)) {
    if (LittleFS.exists(META_PATH)) Diag::note(DiagCode::FsRead, (int32_t)DiagFile::LogMeta);
    meta.magic = META_MAGIC;
    meta.nextSeq = 0;
    meta.bootCounter = 0;
  }
  if (removeOldSlots()) meta.nextSeq = 0;
  meta.bootCounter++;
  writeMeta(meta);

  DiagLog::begin((uint16_t)meta.bootCounter);
  noteBoot();
  RtcLookup rtcLookup;
  if (rtcPresent) rtcPresent = rtcIdentified();
  else rtcLookup.start(millis());
  checkFsUsage();

  Settings settings;
  LearnedState learned;
  readConfig(settings, learned);

  SettingsState cfgState;
  cfgState.settings = settings;
  cfgState.learned = learned;
  cfgState.loaded = true;
  readWifi(cfgState.wifiPass);
  xQueueOverwrite(settingsStateQueue, &cfgState);

  uint32_t nowUnix = 0;
  bool clockValid = false;
  if (rtcPresent) {
    RtcRead rr = Rtc::readTime(nowUnix);
    clockValid = rr == RtcRead::Ok;
    if (!clockValid) Diag::note(DiagCode::RtcRead, (int32_t)rr);
  }
  SoftClock ramClock;   // while the RTC fails
  ClockState clockState;
  clockState.unixTime = nowUnix;
  clockState.valid = clockValid;
  xQueueOverwrite(clockQueue, &clockState);

  EventCategory resetCat;
  if (resetLogCategory(System::resetCause(), System::resetBeat(), resetCat)) {
    LogRecord last;
    bool haveLast = newestOfCategory(resetCat, meta, last);
    if (resetWorthLogging(resetCat, haveLast, resetCat, haveLast ? last.startUnix : 0, nowUnix, clockValid)) {
      appendEvent(resetCat, meta, clockValid ? nowUnix : 0);
    }
  }
  bool fwAlarm = firmwareAlarmDue(System::resetStreak(),
                                  firmwareEntriesSinceAck(meta, nowUnix, clockValid));
  if (fwAlarm) Diag::note(DiagCode::FirmwareAlarm, System::resetStreak());
  publishFirmwareAlarm(fwAlarm);
  publishLogCritical(logHoldsCritical(meta));

  SocPersistRequest storedSoc = {};
  SocFile socFile;
  if (readSoc(socFile)) {
    storedSoc.valid = true;
    storedSoc.remainingAh = socFile.remainingAh;
    storedSoc.synced = socFile.synced != 0;
    storedSoc.unixTime = socFile.unixTime;
    storedSoc.unknown = socFile.stale == 2;
    if (clockValid && socFile.unixTime != 0 && nowUnix > socFile.unixTime) {
      float days = (float)(nowUnix - socFile.unixTime) / 86400.0f;
      storedSoc.elapsedDays = (days > 0.0f && days < 730.0f) ? days : 0.0f;
    }
    if ((SocSave)socFile.handoff != SocSave::Plain) {
      storedSoc.handoff = socFile.handoff;
      storedSoc.chargeC = socFile.chargeC;
      storedSoc.stale = socFile.stale != 0;
      storedSoc.driftOpen = socFile.driftOpen != 0;
      storedSoc.driftNetAh = socFile.driftNetAh;
      storedSoc.driftChargedAh = socFile.driftChargedAh;
      storedSoc.driftSeconds = socFile.driftSeconds;
      storedSoc.sameChain = socFile.bootId == (uint16_t)(meta.bootCounter - 1);
      if (clockValid && socFile.unixTime != 0 && nowUnix >= socFile.unixTime) {
        storedSoc.elapsedKnown = true;
        storedSoc.elapsedS = nowUnix - socFile.unixTime;
      }
    }
  }
  xQueueOverwrite(socLoadQueue, &storedSoc);

  uint32_t lastClockPublish = 0;
  uint32_t refUnix = clockValid ? nowUnix : 0;
  uint32_t refMs = millis();

  Health health;
  uint32_t lastHealthCheck = 0;
  uint32_t lastHealthNote = millis();

  bool wiped = false;
  uint32_t wipedAtMs = 0;

  while (true) {
    System::heartbeat(Beat::FlashLog);
    uint32_t now = millis();

    if (wiped) {
      if (now - wipedAtMs >= WIPE_RESTART_MS) rp2040.reboot();
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }

    DiagLog::pump(nowUnix, clockValid);
    DiagLog::saveIfDue(false);

    if (now - lastHealthCheck >= 60000UL) {
      lastHealthCheck = now;
      checkHealth(health);
    }
    if (now - lastHealthNote >= DIAG_HEALTH_MS) {
      lastHealthNote = now;
      Diag::note(DiagCode::Health, (int32_t)health.minHeap, (int32_t)health.minStack);
      checkFsUsage();
    }

    if (rtcLookup.due(now)) {
      if (Rtc::begin(Wire)) {
        rtcLookup.stop();
        rtcPresent = rtcIdentified();
      } else if (!rtcLookup.pending()) {
        Diag::note(DiagCode::RtcMissing);
      }
    }

    if (clockValid || rtcPresent) {
      if (now - lastClockPublish >= 1000) {
        lastClockPublish = now;
        uint32_t t;
        RtcRead rr = rtcPresent ? Rtc::readTime(t) : RtcRead::Ok;
        if (!rtcPresent || (rr != RtcRead::Ok && ramClock.valid())) {
          if (rtcPresent) Diag::note(DiagCode::RtcRead, (int32_t)rr);
          nowUnix = ramClock.now(now);
          clockValid = ramClock.valid();
        } else if (rr == RtcRead::Ok) {
          ramClock.clear();
          if (refUnix != 0) {
            int32_t diff = (int32_t)(t - (refUnix + (now - refMs) / 1000UL));
            if (diff > (int32_t)DIAG_CLOCK_JUMP_S || diff < -(int32_t)DIAG_CLOCK_JUMP_S) {
              Diag::note(DiagCode::ClockJump, diff);
            }
          }
          refUnix = t;
          refMs = now;
          nowUnix = t;
          clockValid = true;
        } else {
          Diag::note(DiagCode::RtcRead, (int32_t)rr);
          clockValid = false;
        }
        clockState.unixTime = nowUnix;
        clockState.valid = clockValid;
        xQueueOverwrite(clockQueue, &clockState);
      }
    }

    ClockSet setReq;
    // After the lookup, so the time reaches the chip.
    if (!rtcLookup.pending() && xQueueReceive(clockSetQueue, &setReq, 0) == pdTRUE) {
      if (rtcPresent && Rtc::write(setReq.unixTime)) {
        Diag::note(DiagCode::ClockSet, clockValid ? (int32_t)(setReq.unixTime - nowUnix) : 0);
        refUnix = setReq.unixTime;
        refMs = millis();
        nowUnix = setReq.unixTime;
        clockValid = true;
        clockState.unixTime = nowUnix;
        clockState.valid = true;
        xQueueOverwrite(clockQueue, &clockState);
      } else {
        Diag::note(DiagCode::RtcWrite);
        ramClock.set(setReq.unixTime, millis());
        nowUnix = setReq.unixTime;
        clockValid = true;
        clockState.unixTime = nowUnix;
        clockState.valid = true;
        xQueueOverwrite(clockQueue, &clockState);
      }
    }

    PendingLogEvent pending;
    if (xQueueReceive(logRequestQueue, &pending, 0) == pdTRUE) {
      if (pending.action == LogAction::Start) {
        // Open since before a restart: that entry continues.
        LogRecord last;
        if (!(newestOfCategory(pending.category, meta, last) && !last.resolved)) {
          appendStart(pending.category, pending.temp, meta, clockValid ? nowUnix : 0);
        }
        if (isCriticalEvent(pending.category)) publishLogCritical(true);
      } else {
        resolveLatestUnresolved(pending.category, pending.temp, meta, nowUnix, clockValid);
      }
    }

    SocPersistRequest socReq;
    bool handoffWritten = false;
    if (xQueueReceive(socPersistQueue, &socReq, 0) == pdTRUE) {
      writeSoc(socReq, meta);
      handoffWritten = socReq.handoff == (uint8_t)SocSave::Handoff;
    }

    bool configDirty = false;

    SettingsUpdate su;
    if (xQueueReceive(settingsUpdateQueue, &su, 0) == pdTRUE) {
      settings = su.settings;
      clampSettings(settings);
      cfgState.appliedSeq = su.seq;
      configDirty = true;
    }

    bool wifiDirty = false;
    WifiUpdate wu;
    if (xQueueReceive(wifiUpdateQueue, &wu, 0) == pdTRUE) {
      wu.pass[WIFI_PASS_MAX_LEN] = '\0';
      if (wu.pass[0] != '\0' && !wifiPasswordWellFormed(wu.pass)) wu.pass[0] = '\0';
      writeWifi(wu.pass);
      strcpy(cfgState.wifiPass, wu.pass);
      wifiDirty = true;
    }

    LearnedUpdate lu;
    if (xQueueReceive(learnedUpdateQueue, &lu, 0) == pdTRUE) {
      // Stays 0 without a clock.
      if (lu.justSynced && settings.forceFullUntilSync) {
        settings.forceFullUntilSync = false;
      }
      learned = lu.learned;
      configDirty = true;
    }

    LogCmd cmd;
    if (xQueueReceive(logCmdQueue, &cmd, 0) == pdTRUE) {
      if (cmd == LogCmd::Dump) {
        dumpAll(meta, logDumpLineQueue, 0);
      } else if (cmd == LogCmd::DumpJson) {
        dumpAll(meta, logJsonQueue, LOG_JSON_MAX_ENTRIES);
      } else if (cmd == LogCmd::DumpJsonBattery) {
        dumpAll(meta, logJsonQueue, LOG_JSON_MAX_ENTRIES, "battery");
      } else if (cmd == LogCmd::DumpJsonHardware) {
        dumpAll(meta, logJsonQueue, LOG_JSON_MAX_ENTRIES, "hardware");
      } else if (cmd == LogCmd::DumpJsonFirmware) {
        dumpAll(meta, logJsonQueue, LOG_JSON_MAX_ENTRIES, "firmware");
      } else if (cmd == LogCmd::DumpAll) {
        dumpAll(meta, logJsonQueue, 0);
      } else if (cmd == LogCmd::Clear) {
        bool ok = clearAll(meta);
        System::clearResetStreak();
        publishFirmwareAlarm(false);
        publishLogCritical(false);
        Diag::note(DiagCode::LogCleared);
        publishClearResult(ok);
      } else if (cmd == LogCmd::Wipe) {
        bool ok = wipeAll(meta);
        System::clearResetStreak();
        publishFirmwareAlarm(false);
        publishLogCritical(false);
        Diag::note(DiagCode::FactoryReset);
        DiagLog::pump(nowUnix, clockValid);
        DiagLog::saveIfDue(true);
        publishClearResult(ok);
        wiped = true;
        wipedAtMs = now;
        continue;
      } else if (cmd == LogCmd::DumpDiagSerial) {
        DiagLog::dump(diagSerialQueue, clockValid ? nowUnix : 0);
      } else if (cmd == LogCmd::DumpDiagPortal) {
        DiagLog::dump(diagPortalQueue, clockValid ? nowUnix : 0);
      } else if (cmd == LogCmd::AckFirmwareAlarm) {
        appendEvent(EventCategory::FirmwareAlarmAck, meta, clockValid ? nowUnix : 0);
        System::clearResetStreak();
        publishFirmwareAlarm(false);
      }
    }

    if (configDirty) {
      writeConfig(settings, learned);
      cfgState.settings = settings;
      cfgState.learned = learned;
      cfgState.loaded = true;
    }
    if (configDirty || wifiDirty) xQueueOverwrite(settingsStateQueue, &cfgState);

    // History and charge are on flash by now.
    if (handoffWritten) {
      DiagLog::pump(nowUnix, clockValid);
      DiagLog::saveIfDue(true);
      HandoffResult r = {true, true};
      xQueueOverwrite(handoffDoneQueue, &r);
    }

    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
