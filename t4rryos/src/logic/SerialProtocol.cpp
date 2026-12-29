#include "SerialProtocol.h"

#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>

// The order of "help".
const SerialCommandSpec SERIAL_COMMANDS[] = {
  {"help",   "",                     "list the commands", false},
  {"info",   "",                     "firmware, build and hardware flags", false},
  {"status", "",                     "live readings, the same fields as the portal", false},
  {"log",    "[clear]",              "fault log, newest last; 'log clear' empties it and the diagnostic records", false},
  {"diag",   "",                     "diagnostic records as CSV: firmware builds, a summary per code, the ring", false},
  {"ack",    "",                     "acknowledge the internal-error alarm", true},
  {"time",   "[<unix>]",             "read the clock, or set it (seconds, UTC)", false},
  {"tz",     "[<minutes> eu|fixed]", "time zone: winter offset from UTC and summer time rule", false},
  {"trip",   "<days> | end <unix>",  "start a trip of n days (0 ends it), or move its end", true},
  {"set",    "<key> <value>",        "reservePct, storagePct, manualDailyAh (start value, 0 = none), bpCutoffV", true},
  {"pin",    "[<digits> | clear]",   "show the settings PIN, set it, or clear it", true},
  {"wifi",   "<password> | default", "the portal's WiFi password (8-63, no spaces); from its next start", true},
  {"soc",    "<percent>",            "set the state of charge by hand (estimated, not synced)", true},
  {"sync",   "",                     "mark the pack full and synced now (commissioning)", true},
  {"full",   "",                     "charge to 100 % until the next sync", true},
  {"portal", "on | off",             "bring the WiFi portal up or take it down", true},
  {"io",     "",                     "the terminals IO1-IO4 of hardware2: role, output, reading", false},
  {"readings", "",                   "values from the connectors and inputs of hardware2", false},
  {"features", "",                   "feature groups: switch, mute, timings", false},
  {"feature", "<group> on|off | <group> <key> <value>", "switch a group for good, or set one of its timings", true},
  {"mute",   "<group> <minutes>|boot", "silence a group for a while, or until the next restart", true},
  {"unmute", "<group> | all",        "end a mute", true},
  {"chime",  "<name> | all",         "play a chime, even when muted: buzzer test", true},
  {"reboot", "[bootsel] [force]",    "save the counter, restart; 'bootsel' for a firmware update", true},
  {"forget", "",                     "forget daily figure, unseen loss, charge efficiency", true},
  {"reset",  "",                     "wipe the flash: settings, PIN, WiFi, learned, counter, logs; restarts", true},
};
const int SERIAL_COMMAND_COUNT = sizeof(SERIAL_COMMANDS) / sizeof(SERIAL_COMMANDS[0]);

bool sameWord(const char* a, const char* b) {
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    a++;
    b++;
  }
  return *a == *b;
}

SerialParse parseSerialRequest(char* line, SerialRequest& r) {
  r.id[0] = '\0';
  r.verb = nullptr;
  r.argc = 0;

  char* tokens[SERIAL_ARGS_MAX + 2];
  int n = 0;
  char* p = line;
  while (*p) {
    while (*p == ' ' || *p == '\t') *p++ = '\0';
    if (!*p) break;
    if (n == SERIAL_ARGS_MAX + 2) return SerialParse::TooManyArgs;
    tokens[n++] = p;
    while (*p && *p != ' ' && *p != '\t') p++;
  }
  if (n == 0) return SerialParse::Empty;

  int first = 0;
  if (tokens[0][0] == '@') {
    const char* id = tokens[0] + 1;
    size_t len = strlen(id);
    if (len == 0 || len > (size_t)SERIAL_ID_MAX) return SerialParse::BadId;
    for (size_t i = 0; i < len; i++) {
      if (!isalnum((unsigned char)id[i])) return SerialParse::BadId;
    }
    memcpy(r.id, id, len + 1);
    first = 1;
    if (n == 1) return SerialParse::Empty;
  }

  if (n - first - 1 > SERIAL_ARGS_MAX) return SerialParse::TooManyArgs;
  r.verb = tokens[first];
  for (int i = first + 1; i < n; i++) r.args[r.argc++] = tokens[i];
  return SerialParse::Ok;
}

const SerialCommandSpec* findSerialCommand(const char* verb) {
  for (int i = 0; i < SERIAL_COMMAND_COUNT; i++) {
    if (sameWord(verb, SERIAL_COMMANDS[i].name)) return &SERIAL_COMMANDS[i];
  }
  return nullptr;
}

bool serialAlias(const char* verb, const char*& name, const char*& impliedArg) {
  if (sameWord(verb, "clear")) {
    name = "log";
    impliedArg = "clear";
    return true;
  }
  return false;
}

bool parseFloatArg(const char* s, float& out) {
  if (!s || !*s) return false;
  char* end = nullptr;
  errno = 0;
  float v = strtof(s, &end);
  if (errno != 0 || *end != '\0' || !std::isfinite(v)) return false;
  out = v;
  return true;
}

bool parseUnsignedArg(const char* s, uint32_t& out) {
  if (!s || !*s) return false;
  uint64_t v = 0;
  for (const char* p = s; *p; p++) {
    if (!isdigit((unsigned char)*p)) return false;
    v = v * 10 + (uint64_t)(*p - '0');
    if (v > 0xFFFFFFFFULL) return false;
  }
  out = (uint32_t)v;
  return true;
}

bool parseIntArg(const char* s, long& out) {
  if (!s || !*s) return false;
  bool neg = *s == '-';
  uint32_t mag = 0;
  if (!parseUnsignedArg(neg ? s + 1 : s, mag) || mag > 0x7FFFFFFFUL) return false;
  out = neg ? -(long)mag : (long)mag;
  return true;
}
