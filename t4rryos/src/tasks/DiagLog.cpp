#include <Arduino.h>
#include <LittleFS.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>

#include <math.h>
#include <string.h>

#include "../IpcTypes.h"
#include "../System.h"
#include "../api/Status.h"
#include "DiagLog.h"

static const char* DIAG_DIR = "/diag";
static const char* SUMMARY_PATH = "/diag/summary.bin";

static DiagSummary summary;
static DiagBudget budget;
static uint16_t boot = 0;
static uint32_t nextSeq = 1;
static bool summaryDirty = false;
static uint32_t lastSummarySave = 0;
static volatile uint32_t dropped = 0;

static DiagRecord segmentBuf[DIAG_SEGMENT_RECORDS];

void Diag::note(DiagCode code, int32_t a, int32_t b) {
  DiagNote n = {(uint16_t)code, a, b, millis()};
  if (diagQueue == nullptr || xQueueSend(diagQueue, &n, 0) != pdTRUE) {
    __atomic_fetch_add(&dropped, 1, __ATOMIC_RELAXED);
  }
}

namespace {

void segmentPath(int segment, char* buf, size_t size) {
  snprintf(buf, size, "%s/s%02d.bin", DIAG_DIR, segment);
}

int readSegment(int segment) {
  char path[24];
  segmentPath(segment, path, sizeof(path));
  File f = LittleFS.open(path, "r");
  if (!f) return 0;
  size_t got = f.read((uint8_t*)segmentBuf, sizeof(segmentBuf));
  f.close();
  return (int)(got / sizeof(DiagRecord));
}

int16_t clamp16(float v) {
  if (isnan(v)) return DIAG_NONE16;
  if (v > 32767.0f) return 32767;
  if (v < -32767.0f) return -32767;
  return (int16_t)lroundf(v);
}

void fillContext(DiagRecord& r) {
  r.socPermille = DIAG_NONE16;
  r.voltageMv = DIAG_NO_VOLTAGE;
  r.currentCa = DIAG_NONE16;
  r.tempCc = DIAG_NONE16;
  BatteryState bs;
  if (xQueuePeek(batteryStateQueue, &bs, 0) == pdTRUE) {
    if (bs.valid) r.socPermille = clamp16(bs.socPercent * 10.0f);
    if (!isnan(bs.busVoltage) && bs.busVoltage >= 0.0f && bs.busVoltage < 65.0f) {
      r.voltageMv = (uint16_t)lroundf(bs.busVoltage * 1000.0f);
    }
    r.currentCa = clamp16(bs.current * 100.0f);
  }
  SharedControlState cs;
  if (xQueuePeek(stateQueue, &cs, 0) == pdTRUE && cs.valid) r.tempCc = clamp16(cs.temp * 100.0f);
}

void writeRecord(const DiagRecord& r) {
  char path[24];
  segmentPath(diagSegment(r.seq), path, sizeof(path));
  File f = LittleFS.open(path, diagSlot(r.seq) == 0 ? "w" : "a");
  if (!f) {
    DiagLog::countFsError(DiagCode::FsWrite, DiagFile::DiagRing);
    return;
  }
  size_t n = f.write((const uint8_t*)&r, sizeof(r));
  f.close();
  if (n != sizeof(r)) DiagLog::countFsError(DiagCode::FsWrite, DiagFile::DiagRing);
}

bool writeSummary() {
  File f = LittleFS.open(SUMMARY_PATH, "w");
  if (!f) {
    DiagLog::countFsError(DiagCode::FsWrite, DiagFile::DiagSummary);
    return false;
  }
  size_t n = f.write((const uint8_t*)&summary, sizeof(summary));
  f.close();
  if (n != sizeof(summary)) {
    DiagLog::countFsError(DiagCode::FsWrite, DiagFile::DiagSummary);
    return false;
  }
  return true;
}

void process(const DiagNote& n, uint32_t nowUnix, bool clockValid) {
  uint32_t uptimeS = n.ms / 1000UL;
  uint32_t unixTime = clockValid ? nowUnix : 0;
  DiagCount c = diagCount(summary, budget, n.code, n.a, unixTime, boot, uptimeS);
  summaryDirty = true;
  if (c.detail) {
    DiagRecord r = {};
    r.seq = nextSeq++;
    r.unixTime = unixTime;
    r.uptimeS = uptimeS;
    r.bootId = boot;
    r.code = c.code;
    r.a = c.a;
    r.b = c.code == n.code ? n.b : 0;
    fillContext(r);
    writeRecord(r);
  }
  // A new code may precede a crash: saved at once.
  if (c.rowAdded) DiagLog::saveIfDue(true);
}

bool send(QueueHandle_t target, const char* text, bool last) {
  DiagDumpLine line = {};
  strncpy(line.text, text, sizeof(line.text) - 1);
  line.isLast = last;
  return xQueueSend(target, &line, pdMS_TO_TICKS(3000)) == pdTRUE;
}

}

namespace DiagLog {

void countFsError(DiagCode code, DiagFile file) {
  diagCount(summary, budget, (uint16_t)code, (int32_t)file, 0, boot, millis() / 1000UL);
  summaryDirty = true;
}

void begin(uint16_t bootId) {
  boot = bootId;
  if (!LittleFS.exists(DIAG_DIR)) LittleFS.mkdir(DIAG_DIR);

  diagSummaryClear(summary);
  diagBudgetClear(budget);
  File f = LittleFS.open(SUMMARY_PATH, "r");
  if (f) {
    size_t got = f.read((uint8_t*)&summary, sizeof(summary));
    f.close();
    if (got != sizeof(summary) || summary.magic != DIAG_SUMMARY_MAGIC) {
      diagSummaryClear(summary);
      Diag::note(DiagCode::FsRead, (int32_t)DiagFile::DiagSummary, (int32_t)got);
    }
  }

  uint32_t last = 0;
  for (int s = 0; s < DIAG_SEGMENTS; s++) {
    System::heartbeat(Beat::FlashLog);
    uint32_t q = diagLastSeq(segmentBuf, readSegment(s));
    if (q > last) last = q;
  }
  nextSeq = last + 1;

  if (diagNoteBuild(summary, firmwareRevision(), boot)) summaryDirty = true;
  saveIfDue(true);
}

void pump(uint32_t nowUnix, bool clockValid) {
  uint32_t lost = __atomic_exchange_n(&dropped, 0, __ATOMIC_RELAXED);
  if (lost) {
    DiagNote n = {(uint16_t)DiagCode::QueueFull, (int32_t)DiagQueue::Diag, (int32_t)lost, millis()};
    process(n, nowUnix, clockValid);
  }
  DiagNote n;
  for (int i = 0; i < 16 && xQueueReceive(diagQueue, &n, 0) == pdTRUE; i++) {
    process(n, nowUnix, clockValid);
  }
}

void saveIfDue(bool force) {
  if (!summaryDirty) return;
  uint32_t now = millis();
  if (!force && now - lastSummarySave < DIAG_SUMMARY_SAVE_MS) return;
  lastSummarySave = now;
  if (writeSummary()) summaryDirty = false;
}

bool clear() {
  if (!LittleFS.exists(DIAG_DIR)) LittleFS.mkdir(DIAG_DIR);
  Dir dir = LittleFS.openDir(DIAG_DIR);
  while (dir.next()) {
    System::heartbeat(Beat::FlashLog);
    if (!dir.isFile()) continue;
    char path[48];
    snprintf(path, sizeof(path), "%s/%s", DIAG_DIR, dir.fileName().c_str());
    LittleFS.remove(path);
  }
  diagSummaryClear(summary);
  diagBudgetClear(budget);
  diagNoteBuild(summary, firmwareRevision(), boot);
  nextSeq = 1;
  summaryDirty = true;
  saveIfDue(true);

  bool ok = !summaryDirty;
  Dir check = LittleFS.openDir(DIAG_DIR);
  while (check.next()) {
    if (check.isFile() && strcmp(check.fileName().c_str(), "summary.bin") != 0) ok = false;
  }
  static DiagSummary back;   // too big for the task stack
  File f = LittleFS.open(SUMMARY_PATH, "r");
  if (!f || f.read((uint8_t*)&back, sizeof(back)) != sizeof(back)) ok = false;
  if (f) f.close();
  if (ok) {
    for (int i = 0; i < DIAG_SUMMARY_ROWS; i++) {
      if (back.rows[i].code != 0) ok = false;
    }
  }
  return ok;
}

uint32_t records() {
  uint32_t cap = (uint32_t)DIAG_SEGMENTS * DIAG_SEGMENT_RECORDS;
  return nextSeq - 1 < cap ? nextSeq - 1 : cap;
}

void dump(QueueHandle_t target, uint32_t nowUnix) {
  DiagDumpLine stale;
  while (xQueueReceive(target, &stale, 0) == pdTRUE) { }

  char line[sizeof(DiagDumpLine::text)];
  bool ok = true;
  diagCsvHeader(line, sizeof(line), firmwareRevision(), boot, nowUnix, millis() / 1000UL, records());
  ok = ok && send(target, line, false);

  ok = ok && send(target, DIAG_CSV_COLUMNS[0], false);
  for (int i = 0; ok && i < DIAG_BUILDS; i++) {
    if (summary.builds[i].revision[0] == '\0') continue;
    diagCsvBuild(line, sizeof(line), summary.builds[i]);
    ok = send(target, line, false);
  }

  ok = ok && send(target, DIAG_CSV_COLUMNS[1], false);
  for (int i = 0; ok && i < DIAG_SUMMARY_ROWS; i++) {
    if (summary.rows[i].code == 0) continue;
    diagCsvRow(line, sizeof(line), summary.rows[i]);
    ok = send(target, line, false);
  }

  ok = ok && send(target, DIAG_CSV_COLUMNS[2], false);
  int current = diagSegment(nextSeq);
  for (int k = 1; ok && k <= DIAG_SEGMENTS; k++) {
    System::heartbeat(Beat::FlashLog);
    int seg = (current + k) % DIAG_SEGMENTS;
    int count = readSegment(seg);
    for (int i = 0; ok && i < count; i++) {
      const DiagRecord& r = segmentBuf[i];
      if (r.seq == 0 || r.seq >= nextSeq || diagSlot(r.seq) != i) continue;
      diagCsvRecord(line, sizeof(line), r);
      ok = send(target, line, false);
    }
  }

  if (!ok || !send(target, "", true)) Diag::note(DiagCode::DumpTimeout, 3);
}

}
