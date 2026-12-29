#pragma once

#include <Arduino.h>

// Protocol t4/1, described in documentation.md.

const int SERIAL_PROTOCOL_VERSION = 1;
const int SERIAL_LINE_MAX = 96;    // without the newline
const int SERIAL_ID_MAX   = 8;     // after the "@"
const int SERIAL_ARGS_MAX = 4;

struct SerialCommandSpec {
  const char* name;
  const char* args;
  const char* summary;
  bool writes;
};

extern const SerialCommandSpec SERIAL_COMMANDS[];
extern const int SERIAL_COMMAND_COUNT;

struct SerialRequest {
  char id[SERIAL_ID_MAX + 1];      // empty: typed by a human
  const char* verb;
  const char* args[SERIAL_ARGS_MAX];
  int argc;
};

enum class SerialParse : uint8_t { Ok = 0, Empty, BadId, TooManyArgs };

// Writes NULs into the line.
SerialParse parseSerialRequest(char* line, SerialRequest& r);

const SerialCommandSpec* findSerialCommand(const char* verb);

bool serialAlias(const char* verb, const char*& name, const char*& impliedArg);

bool sameWord(const char* a, const char* b);

// Refuses "12x", "", "nan", "inf".
bool parseFloatArg(const char* s, float& out);
bool parseUnsignedArg(const char* s, uint32_t& out);
bool parseIntArg(const char* s, long& out);
