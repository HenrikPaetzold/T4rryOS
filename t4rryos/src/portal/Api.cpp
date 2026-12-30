#include "Api.h"

#include <Arduino.h>
#include <FreeRTOS.h>
#include <queue.h>

#include "../Config.h"
#include "../IpcTypes.h"
#include "../api/Actions.h"
#include "../api/Readings.h"
#include "../api/Status.h"
#include "../logic/CivilTime.h"
#include "../logic/FieldWriter.h"
#include "../logic/Pin.h"
#include "../logic/TripPlan.h"
#include "../tasks/DiagLog.h"
#include "../tasks/EventLog.h"
#include "../tasks/PortalTask.h"
#if __has_include("PageAssetLocal.h")
#include "PageAssetLocal.h"
#else
#include "PageAsset.h"
#endif
#include "../System.h"

namespace {

PinGuard pinGuard;

void respondOk(WebServer& server) {
  server.send(200, "application/json", "{\"ok\":true}");
}

void respondFail(WebServer& server, int code, const char* why) {
  server.send(code, "application/json", String("{\"ok\":false,\"error\":\"") + why + "\"}");
}

void handleRoot(WebServer& server) {
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html", (PGM_P)PAGE_GZ, PAGE_GZ_LEN);
}

void handleIcon(WebServer& server) {
  server.sendHeader("Cache-Control", "max-age=604800");
  server.send_P(200, "image/png", (PGM_P)ICON_PNG, ICON_PNG_LEN);
}

void handleManifest(WebServer& server) {
  server.sendHeader("Cache-Control", "max-age=604800");
  server.send_P(200, "application/manifest+json", MANIFEST_JSON);
}

// send() needs one String.
void appendToString(void* ctx, const char* text) { *static_cast<String*>(ctx) += text; }

void handleStatus(WebServer& server) {
  String j;
  j.reserve(1024);
  FieldWriter w(appendToString, &j, true);
  w.begin();
  writeStatus(w);
  w.end();
  server.send(200, "application/json", j);
}

void handleReadings(WebServer& server) {
  ReadingRow rows[READING_ROWS];
  uint8_t n = listReadings(rows);
  String j = "[";
  FieldWriter w(appendToString, &j, true);
  for (uint8_t i = 0; i < n; i++) {
    if (i) j += ",";
    w.begin();
    writeReading(w, rows[i]);
    w.end();
  }
  j += "]";
  server.send(200, "application/json", j);
}

void respond(WebServer& server, const ActionResult& r) {
  if (r.ok()) respondOk(server);
  else respondFail(server, r.code, r.error);
}

bool pinOrFail(WebServer& server, const Settings& s) {
  if (s.pin[0] == '\0') {
    respondFail(server, 403, "pin not set");
    return false;
  }
  uint32_t now = millis();
  if (pinLockedOut(pinGuard, now)) {
    respondFail(server, 429, "pin locked");
    return false;
  }
  bool ok = pinMatches(s.pin, server.arg("pin").c_str());
  pinRecord(pinGuard, ok, now);
  if (!ok) {
    Diag::note(DiagCode::PinWrong);
    respondFail(server, 403, "wrong pin");
  }
  return ok;
}

// Answers 503 itself.
bool settingsOrFail(WebServer& server, SettingsState& cfg) {
  if (xQueuePeek(settingsStateQueue, &cfg, 0) == pdTRUE) return true;
  respondFail(server, 503, "settings not loaded");
  return false;
}

bool pinned(WebServer& server) {
  SettingsState cfg = {};
  return settingsOrFail(server, cfg) && pinOrFail(server, cfg.settings);
}

void handleTarget(WebServer& server) {
  SettingsState cfg = {};
  if (!settingsOrFail(server, cfg)) return;
  SharedControlState ctl = {};
  BatteryState bat = {};
  xQueuePeek(stateQueue, &ctl, 0);
  xQueuePeek(batteryStateQueue, &bat, 0);
  Settings s = cfg.settings;
  s.tripDays = constrain((int)server.arg("days").toInt(), 0, TRIP_MAX_DAYS);
  s.tripEndUnix = 0;
  TripPlanInput in;                 // the rest is in fullReason
  in.socUsable = ctl.fullReason == (uint8_t)FullReason::None ||
                 ctl.fullReason == (uint8_t)FullReason::Interval;
  in.daysSinceFullSync = bat.daysSinceFullSync;
  char j[32];
  snprintf(j, sizeof(j), "{\"targetPercent\":%.0f}", targetSocPercent(s, withToday(cfg.learned, bat), in));
  server.send(200, "application/json", j);
}

// "days" 0 ends the trip; "endUnix" needs the clock.
void handleTrip(WebServer& server) {
  if (server.hasArg("days")) {
    long days = server.arg("days").toInt();
    respond(server, days == 0 ? actEndTrip() : actStartTrip(days));
  } else if (server.hasArg("endUnix")) {
    respond(server, actMoveTripEnd((uint32_t)strtoul(server.arg("endUnix").c_str(), nullptr, 10)));
  } else {
    respondFail(server, 400, "bad request");
  }
}

void handleNotice(WebServer& server) {
  respond(server, actAnswerNotice(server.arg("name").c_str()));
}

void handleSettings(WebServer& server) {
  if (!pinned(server)) return;
  SettingsPatch p;
  for (int i = 0; i < SETTING_COUNT; i++) {
    p.has[i] = server.hasArg(SETTING_SPECS[i].key);
    if (p.has[i]) p.value[i] = server.arg(SETTING_SPECS[i].key).toFloat();
  }
  p.hasQuiet = server.hasArg("quiet") && server.hasArg("quietFrom") && server.hasArg("quietTo");
  if (p.hasQuiet) {
    long from = server.arg("quietFrom").toInt(), to = server.arg("quietTo").toInt();
    if (from < 0 || from > 23 || to < 0 || to > 23) {
      respondFail(server, 400, "bad request");
      return;
    }
    p.quietOn = server.arg("quiet") == "1";
    p.quietFromHour = (uint8_t)from;
    p.quietToHour = (uint8_t)to;
  }
  respond(server, actApplySettings(p));
}

// Without "new": checks the PIN.
void handlePin(WebServer& server) {
  SettingsState cfg = {};
  if (!settingsOrFail(server, cfg)) return;
  if (!server.hasArg("new")) {
    if (pinOrFail(server, cfg.settings)) respondOk(server);
    return;
  }
  String pin = server.arg("new");
  if (!pinWellFormed(pin.c_str())) {
    respondFail(server, 400, "bad pin");
    return;
  }
  if (cfg.settings.pin[0] != '\0' && !pinOrFail(server, cfg.settings)) return;
  respond(server, actSetPin(pin.c_str()));
}

void handleWifi(WebServer& server) {
  if (!pinned(server)) return;
  if (server.hasArg("default")) {
    respond(server, actDefaultWifiPassword());
  } else if (server.hasArg("new")) {
    respond(server, actSetWifiPassword(server.arg("new").c_str()));
  } else {
    respondFail(server, 400, "bad request");
  }
}

ActionResult clearLog() { return portalClear(false); }
ActionResult wipe() { return portalClear(true); }

struct PortalAction {
  const char* name;
  bool pin;
  bool wait;    // the result follows in the status
  ActionResult (*run)();
};

// ackfw without PIN: the notice is on the main page.
const PortalAction ACTIONS[] = {
  {"sync", true, false, actCheckedSync},
  {"full", false, false, actForceFull},
  {"save", false, false, actSaveCharge},
  {"ackfw", false, false, actAckFirmwareAlarm},
  {"forget", true, false, actForgetLearned},
  {"clearlog", true, true, clearLog},
  {"wipe", true, true, wipe},
};

void handleAction(WebServer& server) {
  String what = server.arg("do");
  for (const PortalAction& a : ACTIONS) {
    if (what != a.name) continue;
    if (a.pin && !pinned(server)) return;
    ActionResult r = a.run();
    if (a.wait && r.ok()) server.send(200, "application/json", "{\"ok\":true,\"wait\":true}");
    else respond(server, r);
    return;
  }
  respondFail(server, 400, "unknown action");
}

// tz: winter offset in minutes.
void handleTime(WebServer& server) {
  if (!server.hasArg("unix")) {
    respondFail(server, 400, "missing unix");
    return;
  }
  bool quiet = server.arg("quiet") == "1";
  ActionResult r = actSetTime((uint32_t)strtoul(server.arg("unix").c_str(), nullptr, 10));
  if (r.ok() && server.hasArg("tz") && server.hasArg("eu")) {
    long tz = server.arg("tz").toInt();
    bool eu = server.arg("eu") == "1";
    SettingsState cfg = {};
    bool have = xQueuePeek(settingsStateQueue, &cfg, 0) == pdTRUE && cfg.loaded;
    if (!have || cfg.settings.tzQuarterHours * 15L != tz || (cfg.settings.tzRule == TZ_RULE_EU) != eu) {
      r = actSetTimeZone(tz, eu);
    }
  }
  if (quiet && r.ok()) server.send(200, "application/json", "{\"ok\":true}");
  else respond(server, r);
}

struct LocalZone {
  int8_t quarterHours = 4;
  bool eu = true;
};

LocalZone localZone() {
  SettingsState cfg = {};
  LocalZone z;
  if (xQueuePeek(settingsStateQueue, &cfg, 0) == pdTRUE && cfg.loaded) {
    z.quarterHours = cfg.settings.tzQuarterHours;
    z.eu = cfg.settings.tzRule == TZ_RULE_EU;
  }
  return z;
}

void appendLogEntry(String& out, const LogRecord& r, const LocalZone& z) {
  char when[24];
  if (r.startUnix != 0) {
    CivilTime t = unixToCivil(toLocal(r.startUnix, z.quarterHours, z.eu));
    snprintf(when, sizeof(when), "%02u.%02u. %02u:%02u",
             (unsigned)t.day, (unsigned)t.month, (unsigned)t.hour, (unsigned)t.minute);
  } else {
    snprintf(when, sizeof(when), "ohne Uhr");
  }

  char detail[48];
  float startC = (r.tempAtStartCentiC == LOG_TEMP_INVALID) ? NAN : r.tempAtStartCentiC / 100.0f;
  if (isResetEvent((EventCategory)r.category)) {
    snprintf(detail, sizeof(detail), "einmalig");
  } else if (r.resolved) {
    uint32_t durS;
    char dur[16] = "";
    if (logDurationS(r, durS)) snprintf(dur, sizeof(dur), ", %lus", (unsigned long)durS);
    if (isnan(startC)) snprintf(detail, sizeof(detail), "behoben%s", dur);
    else snprintf(detail, sizeof(detail), "behoben%s, %.1f C", dur, startC);
  } else {
    if (isnan(startC)) snprintf(detail, sizeof(detail), "offen");
    else snprintf(detail, sizeof(detail), "offen, %.1f C", startC);
  }

  out += "{\"when\":\"";  out += when;
  out += "\",\"cat\":\""; out += EventLog::categoryName((EventCategory)r.category);
  out += "\",\"grp\":\""; out += categoryGroup((EventCategory)r.category);
  out += "\",\"crit\":"; out += isCriticalEvent((EventCategory)r.category) ? "true" : "false";
  out += ",\"detail\":\""; out += detail;
  out += "\"}";
}

void appendCsvRow(String& out, const LogRecord& r, const LocalZone& z) {
  char when[24] = "";
  if (r.startUnix != 0) {
    CivilTime t = unixToCivil(toLocal(r.startUnix, z.quarterHours, z.eu));
    snprintf(when, sizeof(when), "%04d-%02u-%02u %02u:%02u:%02u",
             t.year, (unsigned)t.month, (unsigned)t.day,
             (unsigned)t.hour, (unsigned)t.minute, (unsigned)t.second);
  }

  out += r.id;                    out += ",";
  out += when;                    out += ",";
  out += EventLog::categoryName((EventCategory)r.category);
  out += ",";
  out += categoryGroup((EventCategory)r.category);
  out += ",";
  out += r.resolved ? "resolved" : "open";
  out += ",";
  uint32_t durS;
  if (logDurationS(r, durS)) out += (unsigned long)durS;
  out += ",";
  if (r.tempAtStartCentiC != LOG_TEMP_INVALID) out += String(r.tempAtStartCentiC / 100.0f, 1);
  out += ",";
  if (r.tempAtResolvedCentiC != LOG_TEMP_INVALID) out += String(r.tempAtResolvedCentiC / 100.0f, 1);
  out += ",";
  out += r.bootId;
  out += "\r\n";
}

bool requestDump(WebServer& server, LogCmd c) {
  if (xQueueSend(logCmdQueue, &c, 0) == pdTRUE) return true;
  respondFail(server, 503, "busy");
  return false;
}

void handleLog(WebServer& server) {
  LogCmd c = LogCmd::DumpJson;
  String g = server.arg("grp");
  if (g == "battery") c = LogCmd::DumpJsonBattery;
  else if (g == "hardware") c = LogCmd::DumpJsonHardware;
  else if (g == "firmware") c = LogCmd::DumpJsonFirmware;
  if (!requestDump(server, c)) return;
  LocalZone zone = localZone();
  // A walk through the ring may take seconds.
  TickType_t wait = pdMS_TO_TICKS(10000);

  String j = "[";
  bool first = true;
  int guard = 0;

  while (guard++ < LOG_JSON_MAX_ENTRIES + 4) {
    System::heartbeat(Beat::Portal);
    LogDumpEntry e;
    if (xQueueReceive(logJsonQueue, &e, wait) != pdTRUE) {
      Diag::note(DiagCode::DumpTimeout, 2);
      break;
    }
    wait = pdMS_TO_TICKS(2000);
    if (e.hasRecord) {
      if (!first) j += ",";
      appendLogEntry(j, e.record, zone);
      first = false;
    }
    if (e.isLast) break;
  }
  j += "]";

  server.send(200, "application/json", j);
}

// Streamed: too big for the RAM.
void handleLogCsv(WebServer& server) {
  if (!requestDump(server, LogCmd::DumpAll)) return;
  LocalZone zone = localZone();

  server.sendHeader("Content-Disposition", "attachment; filename=\"t4rry-log.csv\"");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");
  server.sendContent("id,time_local,category,group,state,duration_s,temp_start_c,temp_end_c,boot\r\n");

  int guard = 0;
  while (guard++ < LOG_CAPACITY + 4) {
    System::heartbeat(Beat::Portal);
    LogDumpEntry e;
    if (xQueueReceive(logJsonQueue, &e, pdMS_TO_TICKS(2000)) != pdTRUE) {
      Diag::note(DiagCode::DumpTimeout, 2);
      break;
    }
    if (e.hasRecord) {
      String row;
      row.reserve(96);
      appendCsvRow(row, e.record, zone);
      server.sendContent(row);
    }
    if (e.isLast) break;
  }
  server.sendContent("");
}

void handleDiagCsv(WebServer& server) {
  if (!requestDump(server, LogCmd::DumpDiagPortal)) return;

  server.sendHeader("Content-Disposition", "attachment; filename=\"t4rry-diag.csv\"");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");

  const int maxLines = DIAG_SEGMENTS * DIAG_SEGMENT_RECORDS + DIAG_SUMMARY_ROWS + DIAG_BUILDS + 8;
  bool complete = false;
  for (int i = 0; i < maxLines; i++) {
    System::heartbeat(Beat::Portal);
    DiagDumpLine line;
    if (xQueueReceive(diagPortalQueue, &line, pdMS_TO_TICKS(5000)) != pdTRUE) break;
    if (line.isLast) {
      complete = true;
      break;
    }
    server.sendContent(line.text);
    server.sendContent("\r\n");
  }
  if (!complete) Diag::note(DiagCode::DumpTimeout, 3);
  server.sendContent("");
}

}

void apiRegister(WebServer& server) {
  server.on("/", HTTP_GET, [&server]() { handleRoot(server); });
  server.on("/icon.png", HTTP_GET, [&server]() { handleIcon(server); });
  server.on("/manifest.webmanifest", HTTP_GET, [&server]() { handleManifest(server); });
  server.on("/api/status", HTTP_GET, [&server]() { handleStatus(server); });
  server.on("/api/readings", HTTP_GET, [&server]() { handleReadings(server); });
  server.on("/api/log", HTTP_GET, [&server]() { handleLog(server); });
  server.on("/api/log.csv", HTTP_GET, [&server]() { handleLogCsv(server); });
  server.on("/api/diag.csv", HTTP_GET, [&server]() { handleDiagCsv(server); });
  server.on("/api/trip", HTTP_POST, [&server]() { handleTrip(server); });
  server.on("/api/notice", HTTP_POST, [&server]() { handleNotice(server); });
  server.on("/api/target", HTTP_GET, [&server]() { handleTarget(server); });
  server.on("/api/settings", HTTP_POST, [&server]() { handleSettings(server); });
  server.on("/api/pin", HTTP_POST, [&server]() { handlePin(server); });
  server.on("/api/wifi", HTTP_POST, [&server]() { handleWifi(server); });
  server.on("/api/action", HTTP_POST, [&server]() { handleAction(server); });
  server.on("/api/time", HTTP_POST, [&server]() { handleTime(server); });
  server.onNotFound([&server]() { server.send(404, "text/plain", "not found"); });
}
