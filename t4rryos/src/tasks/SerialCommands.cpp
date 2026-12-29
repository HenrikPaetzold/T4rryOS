#include <Arduino.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include <hardware/irq.h>
#include <hardware/resets.h>
#include <pico/bootrom.h>

#include "../Config.h"
#include "../IpcTypes.h"
#include "../api/Actions.h"
#include "../api/Readings.h"
#include "../api/Status.h"
#include "../logic/CivilTime.h"
#include "../logic/Features.h"
#include "../logic/FieldWriter.h"
#include "../logic/SerialProtocol.h"
#include "DiagLog.h"
#include "EventLog.h"
#include "Faults.h"
#include "SerialCommands.h"
#include "../System.h"

// The only writer to Serial; one call per line.

namespace {

void appendToString(void* ctx, const char* text) { *static_cast<String*>(ctx) += text; }

// "@id+ {...}" per item, then "@id {"ok":...}".
class Reply {
 public:
  explicit Reply(const char* id) : machine_(id[0] != '\0') {
    if (machine_) {
      prefix_ = "@";
      prefix_ += id;
    }
  }

  bool machine() const { return machine_; }

  template <typename F>
  void item(F fill) const {
    String line;
    if (machine_) line = prefix_ + "+ ";
    FieldWriter w(appendToString, &line, machine_);
    w.begin();
    fill(w);
    w.end();
    write(line);
  }

  template <typename F>
  void listed(F fill) const {
    if (machine_) return item(fill);
    String block;
    FieldWriter w(appendToString, &block, false);
    fill(w);
    Serial.print(block);
    Serial.println();
  }

  template <typename F>
  void ok(F fill) const {
    String line;
    if (machine_) line = prefix_ + " ";
    FieldWriter w(appendToString, &line, machine_);
    w.begin();
    if (machine_) w.boolean("ok", true);
    fill(w);
    w.end();
    if (!machine_ && line.length() == 0) line = "ok";
    write(line);
  }

  void ok() const {
    ok([](FieldWriter&) {});
  }

  void fail(int code, const char* error) const {
    String line;
    if (machine_) {
      line = prefix_ + " ";
      FieldWriter w(appendToString, &line, true);
      w.begin();
      w.boolean("ok", false);
      w.integer("code", code);
      w.text("error", error);
      w.end();
    } else {
      line = "error: ";
      line += error;
    }
    write(line);
  }

  void result(const ActionResult& r) const {
    if (r.ok()) ok();
    else fail(r.code, r.error);
  }

  static void write(const String& line) {
    if (line.endsWith("\n")) Serial.print(line);
    else Serial.println(line);
  }

 private:
  bool machine_;
  String prefix_;
};

void usage(const Reply& reply, const SerialCommandSpec& c) {
  char msg[64];
  snprintf(msg, sizeof(msg), "usage: %s %s", c.name, c.args);
  reply.fail(400, msg);
}

struct Dump {
  bool pending = false;
  char id[SERIAL_ID_MAX + 1] = "";
  uint32_t count = 0;
  uint32_t lastActivityMs = 0;
};
Dump dump;

const uint32_t DUMP_TIMEOUT_MS = 3000;

void startDump(const SerialRequest& r, const Reply& reply) {
  if (dump.pending) {
    reply.fail(503, "busy");
    return;
  }
  LogCmd c = LogCmd::Dump;
  if (xQueueSend(logCmdQueue, &c, 0) != pdTRUE) {
    reply.fail(503, "busy");
    return;
  }
  dump.pending = true;
  strncpy(dump.id, r.id, sizeof(dump.id));
  dump.count = 0;
  dump.lastActivityMs = millis();
}

void writeRecord(FieldWriter& w, const LogRecord& rec) {
  w.uinteger("id", rec.id);
  w.uinteger("bootId", rec.bootId);
  w.text("category", EventLog::categoryName((EventCategory)rec.category));
  w.text("group", categoryGroup((EventCategory)rec.category));
  w.boolean("resolved", rec.resolved);
  w.uinteger("startUnix", rec.startUnix);
  uint32_t durS;
  if (logDurationS(rec, durS)) w.uinteger("durationS", durS);
  else w.null("durationS");
  if (rec.tempAtStartCentiC == LOG_TEMP_INVALID) w.null("tempStartC");
  else w.num("tempStartC", rec.tempAtStartCentiC / 100.0f, 1);
  if (rec.tempAtResolvedCentiC == LOG_TEMP_INVALID) w.null("tempEndC");
  else w.num("tempEndC", rec.tempAtResolvedCentiC / 100.0f, 1);
}

void pumpDump() {
  LogDumpEntry entry;
  while (xQueueReceive(logDumpLineQueue, &entry, 0) == pdTRUE) {
    if (!dump.pending) continue;
    Reply reply(dump.id);
    dump.lastActivityMs = millis();
    if (entry.hasRecord) {
      dump.count++;
      if (reply.machine()) {
        reply.item([&](FieldWriter& w) { writeRecord(w, entry.record); });
      } else {
        char line[96];
        EventLog::formatRecordLine(entry.record, entry.hasPrev, entry.prevRecord, line, sizeof(line));
        Serial.println(line);
      }
    }
    if (entry.isLast) {
      dump.pending = false;
      if (reply.machine()) {
        reply.ok([&](FieldWriter& w) { w.uinteger("count", dump.count); });
      } else if (dump.count == 0) {
        Serial.println("(empty)");
      }
    }
  }
  if (dump.pending && millis() - dump.lastActivityMs > DUMP_TIMEOUT_MS) {
    dump.pending = false;
    Diag::note(DiagCode::DumpTimeout, 1);
    Reply(dump.id).fail(504, "log timeout");
  }
}

Dump diagDump;

void startDiag(const SerialRequest& r, const Reply& reply) {
  if (diagDump.pending) return reply.fail(503, "busy");
  LogCmd c = LogCmd::DumpDiagSerial;
  if (xQueueSend(logCmdQueue, &c, 0) != pdTRUE) return reply.fail(503, "busy");
  diagDump.pending = true;
  strncpy(diagDump.id, r.id, sizeof(diagDump.id));
  diagDump.count = 0;
  diagDump.lastActivityMs = millis();
}

void pumpDiag() {
  DiagDumpLine line;
  while (xQueueReceive(diagSerialQueue, &line, 0) == pdTRUE) {
    if (!diagDump.pending) continue;
    Reply reply(diagDump.id);
    diagDump.lastActivityMs = millis();
    if (line.isLast) {
      diagDump.pending = false;
      if (reply.machine()) reply.ok([&](FieldWriter& w) { w.uinteger("count", diagDump.count); });
      continue;
    }
    diagDump.count++;
    if (reply.machine()) reply.item([&](FieldWriter& w) { w.text("csv", line.text); });
    else Serial.println(line.text);
  }
  if (diagDump.pending && millis() - diagDump.lastActivityMs > 2 * DUMP_TIMEOUT_MS) {
    diagDump.pending = false;
    Diag::note(DiagCode::DumpTimeout, 3);
    Reply(diagDump.id).fail(504, "diag timeout");
  }
}

struct PendingClear {
  bool pending = false;
  char id[SERIAL_ID_MAX + 1] = "";
  ClearWait wait;
};
PendingClear clearReq;

void startClear(const SerialRequest& r, const Reply& reply, bool wipe) {
  if (clearReq.pending) return reply.fail(503, "busy");
  ActionResult a = actStartClear(wipe, clearReq.wait);
  if (!a.ok()) return reply.result(a);
  clearReq.pending = true;
  strncpy(clearReq.id, r.id, sizeof(clearReq.id));
}

void pumpClear() {
  if (!clearReq.pending) return;
  ClearPoll p = actClearPolled(clearReq.wait);
  if (p == ClearPoll::Pending) return;
  clearReq.pending = false;
  Reply reply(clearReq.id);
  if (p == ClearPoll::Ok) reply.ok();
  else if (p == ClearPoll::Failed) reply.fail(500, "not empty after clearing");
  else reply.fail(504, "clear timeout");
}

int chimeAllNext = -1;
uint32_t chimeAllAtMs = 0;
const uint32_t CHIME_ALL_SPACING_MS = 2200;

void pumpChimeAll() {
  if (chimeAllNext < 0 || (int32_t)(millis() - chimeAllAtMs) < 0) return;
  Chime c = (Chime)chimeAllNext;
  if (actChime(c).ok()) {
    chimeAllNext++;
    chimeAllAtMs = millis() + CHIME_ALL_SPACING_MS;
  }
  if (chimeAllNext >= (int)Chime::Count) chimeAllNext = -1;
}

void printEvent(const SerialEvent& e) {
  String line = "! ";
  FieldWriter w(appendToString, &line, true);
  w.begin();
  switch (e.kind) {
    case SerialEventKind::Chime:
      w.text("event", "chime");
      w.text("name", chimeName((Chime)e.arg));
      w.boolean("muted", e.muted);
      break;
    case SerialEventKind::PortalUp: {
      char ip[16];
      snprintf(ip, sizeof(ip), "%u.%u.%u.%u", (unsigned)(e.ip & 0xFF), (unsigned)(e.ip >> 8 & 0xFF),
               (unsigned)(e.ip >> 16 & 0xFF), (unsigned)(e.ip >> 24 & 0xFF));
      w.text("event", "portal");
      w.boolean("up", true);
      w.text("ip", ip);
      break;
    }
    case SerialEventKind::PortalDown:
      w.text("event", "portal");
      w.boolean("up", false);
      break;
    case SerialEventKind::PinCleared:
      w.text("event", "pinCleared");
      break;
    case SerialEventKind::WifiDefault:
      w.text("event", "wifiDefault");
      break;
    default:
      return;
  }
  w.end();
  Serial.println(line);
}

bool settingKey(const char* key, SettingsPatch& p, float v) {
  for (int i = 0; i < SETTING_COUNT; i++) {
    if (!sameWord(key, SETTING_SPECS[i].key) && !sameWord(key, SETTING_SPECS[i].alias)) continue;
    p.has[i] = true;
    p.value[i] = v;
    return true;
  }
  return false;
}

// Without the USB reset the boot drive did not mount.
void enterBootsel() {
  rp2040.idleOtherCore();
  irq_set_enabled(USBCTRL_IRQ, false);
  reset_block(RESETS_RESET_USBCTRL_BITS);
  unreset_block(RESETS_RESET_USBCTRL_BITS);
  busy_wait_ms(3);   // the host sees the disconnect
  reset_usb_boot(0, 0);
  while (true) {}
}

void reboot(const Reply& reply, bool bootsel, bool force) {
  Diag::note(DiagCode::RestartPlanned, bootsel ? 1 : 0);
  bool kept = false;
  if (!force) {
    ActionResult h = actHandoff(kept);
    if (!h.ok()) {
      char msg[96];
      snprintf(msg, sizeof(msg), "%s; not restarting ('force' restarts anyway)", h.error);
      reply.fail(h.code, msg);
      return;
    }
  }
  reply.ok([&](FieldWriter& w) {
    w.text("rebooting", bootsel ? "bootsel" : "normal");
    w.text("counter", force ? "not saved" : kept ? "kept" : "none");
  });
  Serial.flush();
  vTaskDelay(pdMS_TO_TICKS(200));   // the host reads the answer first
  if (bootsel) enterBootsel();
  else rp2040.reboot();
}

struct Call {
  const SerialRequest& r;
  const SerialCommandSpec& spec;
  const char* const* args;
  int argc;
  const Reply& reply;

  const char* arg(int i) const { return i < argc ? args[i] : ""; }
  bool is(int i, const char* word) const { return i < argc && sameWord(args[i], word); }
  void usage() const { ::usage(reply, spec); }
  void result(const ActionResult& a) const { reply.result(a); }
};

void cmdHelp(const Call& c) {
  for (int i = 0; i < SERIAL_COMMAND_COUNT; i++) {
    const SerialCommandSpec& s = SERIAL_COMMANDS[i];
    if (c.reply.machine()) {
      c.reply.item([&](FieldWriter& w) {
        w.text("name", s.name);
        w.text("args", s.args);
        w.text("summary", s.summary);
        w.boolean("writes", s.writes);
      });
    } else {
      char line[160];
      snprintf(line, sizeof(line), "%-7s %-20s %s", s.name, s.args, s.summary);
      Serial.println(line);
    }
  }
  if (c.reply.machine()) c.reply.ok([](FieldWriter& w) { w.integer("count", SERIAL_COMMAND_COUNT); });
}

void cmdInfo(const Call& c) { c.reply.ok([](FieldWriter& w) { writeInfo(w); }); }
void cmdStatus(const Call& c) { c.reply.ok([](FieldWriter& w) { writeStatus(w); }); }

void cmdLog(const Call& c) {
  if (c.argc == 0) startDump(c.r, c.reply);
  else if (c.argc == 1 && c.is(0, "clear")) startClear(c.r, c.reply, false);
  else c.usage();
}

void cmdDiag(const Call& c) {
  if (c.argc == 0) startDiag(c.r, c.reply);
  else c.usage();
}

void cmdTime(const Call& c) {
  if (c.argc == 0) {
    ClockState clk = {};
    xQueuePeek(clockQueue, &clk, 0);
    c.reply.ok([&](FieldWriter& w) {
      w.boolean("clockValid", clk.valid);
      w.uinteger("unixTime", clk.unixTime);
    });
    return;
  }
  uint32_t t;
  if (c.argc != 1 || !parseUnsignedArg(c.arg(0), t)) return c.usage();
  c.result(actSetTime(t));
}

void cmdTz(const Call& c) {
  if (c.argc == 0) {
    SettingsState cfg = {};
    ClockState clk = {};
    xQueuePeek(settingsStateQueue, &cfg, 0);
    xQueuePeek(clockQueue, &clk, 0);
    Settings s = cfg.loaded ? cfg.settings : Settings();
    bool eu = s.tzRule == TZ_RULE_EU;
    c.reply.ok([&](FieldWriter& w) {
      w.integer("offsetMin", s.tzQuarterHours * 15L);
      w.text("rule", eu ? "eu" : "fixed");
      if (clk.valid) w.integer("nowOffsetMin", localOffsetS(clk.unixTime, s.tzQuarterHours, eu) / 60L);
      else w.null("nowOffsetMin");
    });
    return;
  }
  long minutes;
  if (c.argc != 2 || !parseIntArg(c.arg(0), minutes)) return c.usage();
  if (c.is(1, "eu")) return c.result(actSetTimeZone(minutes, true));
  if (c.is(1, "fixed")) return c.result(actSetTimeZone(minutes, false));
  c.usage();
}

void cmdTrip(const Call& c) {
  long days;
  uint32_t end;
  if (c.argc == 1 && parseIntArg(c.arg(0), days)) c.result(actStartTrip(days));
  else if (c.argc == 2 && c.is(0, "end") && parseUnsignedArg(c.arg(1), end)) c.result(actMoveTripEnd(end));
  else c.usage();
}

void cmdSet(const Call& c) {
  float v;
  SettingsPatch p;
  if (c.argc != 2 || !parseFloatArg(c.arg(1), v)) return c.usage();
  if (!settingKey(c.arg(0), p, v)) return c.reply.fail(400, "unknown key");
  c.result(actApplySettings(p));
}

// In clear: USB is physical access.
void cmdPin(const Call& c) {
  if (c.argc == 0) {
    SettingsState cfg = {};
    xQueuePeek(settingsStateQueue, &cfg, 0);
    c.reply.ok([&](FieldWriter& w) {
      w.boolean("pinSet", cfg.settings.pin[0] != '\0');
      w.text("pin", cfg.settings.pin);
    });
    return;
  }
  if (c.argc != 1) return c.usage();
  c.result(c.is(0, "clear") ? actClearPin() : actSetPin(c.arg(0)));
}

void cmdWifi(const Call& c) {
  if (c.argc != 1) return c.usage();
  c.result(c.is(0, "default") ? actDefaultWifiPassword() : actSetWifiPassword(c.arg(0)));
}

void cmdSoc(const Call& c) {
  float v;
  if (c.argc != 1 || !parseFloatArg(c.arg(0), v)) return c.usage();
  c.result(actSetSoc(v));
}

void cmdPortal(const Call& c) {
  if (c.argc == 1 && c.is(0, "on")) c.result(actPortal(true));
  else if (c.argc == 1 && c.is(0, "off")) c.result(actPortal(false));
  else c.usage();
}

void cmdChime(const Call& c) {
  Chime ch;
  if (c.argc != 1) return c.usage();
  if (c.is(0, "all")) {
    chimeAllNext = 0;
    chimeAllAtMs = millis();
    c.reply.ok([](FieldWriter& w) { w.integer("count", (long)Chime::Count); });
    return;
  }
  if (!chimeFromName(c.arg(0), ch)) return c.reply.fail(400, "unknown chime");
  c.result(actChime(ch));
}

void cmdReboot(const Call& c) {
  bool bootsel = false, force = false;
  for (int i = 0; i < c.argc; i++) {
    if (c.is(i, "bootsel")) bootsel = true;
    else if (c.is(i, "force")) force = true;
    else return c.usage();
  }
  reboot(c.reply, bootsel, force);
}

void cmdFeatures(const Call& c) {
  if (c.argc != 0) return c.usage();
  SettingsState cfg = {};
  MuteState m;
  xQueuePeek(settingsStateQueue, &cfg, 0);
  xQueuePeek(muteStateQueue, &m, 0);
  uint32_t now = millis();
  for (uint8_t i = 0; i < (uint8_t)Feature::Count; i++) {
    c.reply.listed([&](FieldWriter& w) { writeFeature(w, (Feature)i, cfg.settings.features, m, now); });
  }
  if (c.reply.machine()) c.reply.ok([](FieldWriter& w) { w.integer("count", (long)Feature::Count); });
}

void cmdFeature(const Call& c) {
  Feature f;
  float v;
  if (c.argc < 2 || !featureFromName(c.arg(0), f)) return c.usage();
  if (c.argc == 2 && c.is(1, "on")) return c.result(actFeatureSwitch(f, true));
  if (c.argc == 2 && c.is(1, "off")) return c.result(actFeatureSwitch(f, false));
  if (c.argc == 3 && parseFloatArg(c.arg(2), v)) return c.result(actFeatureValue(f, c.arg(1), v));
  c.usage();
}

void cmdMute(const Call& c) {
  Feature f;
  uint32_t minutes = 0;
  if (c.argc != 2 || !featureFromName(c.arg(0), f)) return c.usage();
  if (c.is(1, "boot")) return c.result(actMute(f, true, 0));
  if (!parseUnsignedArg(c.arg(1), minutes)) return c.usage();
  c.result(actMute(f, false, minutes));
}

void cmdUnmute(const Call& c) {
  Feature f;
  if (c.argc != 1) return c.usage();
  if (c.is(0, "all")) return c.result(actUnmute(Feature::Count));
  if (!featureFromName(c.arg(0), f)) return c.usage();
  c.result(actUnmute(f));
}

void cmdIo(const Call& c) {
  if (c.argc != 0) return c.usage();
  IoState io;
  uint8_t n = xQueuePeek(ioStateQueue, &io, 0) == pdTRUE ? IO_COUNT : 0;
  for (uint8_t i = 0; i < n; i++) c.reply.listed([&](FieldWriter& w) { writeIo(w, i, io.port[i]); });
  if (c.reply.machine()) c.reply.ok([&](FieldWriter& w) { w.integer("count", n); });
  else if (n == 0) Serial.println("(hardware2 only)");
}

void cmdReadings(const Call& c) {
  if (c.argc != 0) return c.usage();
  ReadingRow rows[READING_ROWS];
  uint8_t n = listReadings(rows);
  for (uint8_t i = 0; i < n; i++) c.reply.listed([&](FieldWriter& w) { writeReading(w, rows[i]); });
  if (c.reply.machine()) c.reply.ok([&](FieldWriter& w) { w.integer("count", n); });
  else if (n == 0) Serial.println("(no readings)");
}

void cmdReset(const Call& c) {
  if (c.argc != 0) return c.usage();
  startClear(c.r, c.reply, true);
}

struct Command {
  const char* name;
  void (*run)(const Call&);
  ActionResult (*action)();
};

const Command COMMANDS[] = {
  {"help", cmdHelp, nullptr},
  {"info", cmdInfo, nullptr},
  {"status", cmdStatus, nullptr},
  {"log", cmdLog, nullptr},
  {"diag", cmdDiag, nullptr},
  {"time", cmdTime, nullptr},
  {"tz", cmdTz, nullptr},
  {"trip", cmdTrip, nullptr},
  {"set", cmdSet, nullptr},
  {"pin", cmdPin, nullptr},
  {"wifi", cmdWifi, nullptr},
  {"soc", cmdSoc, nullptr},
  {"portal", cmdPortal, nullptr},
  {"chime", cmdChime, nullptr},
  {"reboot", cmdReboot, nullptr},
  {"io", cmdIo, nullptr},
  {"readings", cmdReadings, nullptr},
  {"features", cmdFeatures, nullptr},
  {"feature", cmdFeature, nullptr},
  {"mute", cmdMute, nullptr},
  {"unmute", cmdUnmute, nullptr},
  {"reset", cmdReset, nullptr},
  {"ack", nullptr, actAckFirmwareAlarm},
  {"sync", nullptr, actCommissioningSync},
  {"full", nullptr, actForceFull},
  {"forget", nullptr, actForgetLearned},
};

#ifdef T4_FAULTS
const SerialCommandSpec FAULT_SPEC = {"fault", "[hang|loop|null|recurse|panic | log <n> | diag <n> | io <mask> | vedirect <n>]",
                                      "test build: hang or crash a task, flood a log, switch IO outputs", true};

void cmdFault(const Call& c) {
  if (c.argc == 0) {
    long log, diag;
    Faults::left(log, diag);
    return c.reply.ok([&](FieldWriter& w) {
      w.integer("logLeft", log);
      w.integer("diagLeft", diag);
    });
  }
  if (c.argc > 2) return c.usage();
  if (Faults::command(c.arg(0), c.argc == 2 ? atol(c.arg(1)) : 0)) return c.usage();
  c.reply.ok();
}
#endif

void dispatch(const Call& c) {
  for (const Command& cmd : COMMANDS) {
    if (!sameWord(cmd.name, c.spec.name)) continue;
    if (cmd.run) return cmd.run(c);
    if (c.argc != 0) return c.usage();
    return c.result(cmd.action());
  }
  c.reply.fail(500, "not implemented");
}

void handleLine(char* line, bool overflow) {
  SerialRequest r;
  SerialParse parsed = parseSerialRequest(line, r);
  Reply reply(r.id);

  if (parsed == SerialParse::Empty) return;
  if (overflow) return reply.fail(400, "line too long");
  if (parsed == SerialParse::BadId) return Reply("").fail(400, "bad id: '@' and 1-8 letters or digits");
  if (parsed == SerialParse::TooManyArgs) return reply.fail(400, "too many arguments");

  const char* args[SERIAL_ARGS_MAX + 1];
  int argc = 0;
  const char* verb = r.verb;
  const char* implied = nullptr;
  if (serialAlias(r.verb, verb, implied)) args[argc++] = implied;
  for (int i = 0; i < r.argc; i++) args[argc++] = r.args[i];

  const SerialCommandSpec* c = findSerialCommand(verb);
#ifdef T4_FAULTS
  if (!c && sameWord(verb, "fault")) return cmdFault(Call{r, FAULT_SPEC, args, argc, reply});
#endif
  if (!c) {
    if (reply.machine()) reply.fail(404, "unknown command");
    else Serial.println("unknown command, try 'help'");
    return;
  }
  dispatch(Call{r, *c, args, argc, reply});
}

void pollSerialInput() {
  static char buf[SERIAL_LINE_MAX + 1];
  static size_t len = 0;
  static bool overflow = false;

  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (len > 0 || overflow) {
        buf[len] = '\0';
        handleLine(buf, overflow);
      }
      len = 0;
      overflow = false;
      continue;
    }
    // Too long: the start keeps the request id.
    if (len < sizeof(buf) - 1) buf[len++] = c;
    else overflow = true;
  }
}

}

void SerialCmdTask(void* pvParameters) {
  (void)pvParameters;

  Serial.print("! {\"event\":\"boot\",\"firmware\":\"");
  Serial.print(firmwareRevision());
  Serial.print("\",\"protocol\":");
  Serial.print(SERIAL_PROTOCOL_VERSION);
  Serial.println("}");

  while (true) {
    System::heartbeat(Beat::Serial);
    pollSerialInput();
    pumpDump();
    pumpDiag();
    pumpClear();
    pumpChimeAll();
    Faults::pump();

    SerialEvent e;
    while (xQueueReceive(serialEventQueue, &e, 0) == pdTRUE) printEvent(e);

    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
