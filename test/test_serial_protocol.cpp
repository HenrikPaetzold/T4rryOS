#include "../t4rryos/src/logic/SerialProtocol.cpp"

#include <cstring>

#include "test_framework.h"

namespace {

SerialParse parse(const char* in, SerialRequest& r, char* buf) {
  strcpy(buf, in);
  return parseSerialRequest(buf, r);
}

}

int main() {
  char buf[128];
  SerialRequest r;

  CHECK(parse("status", r, buf) == SerialParse::Ok);
  CHECK(r.id[0] == '\0' && strcmp(r.verb, "status") == 0 && r.argc == 0);
  CHECK(parse("  set \treservePct   25 ", r, buf) == SerialParse::Ok);
  CHECK(strcmp(r.verb, "set") == 0 && r.argc == 2);
  CHECK(strcmp(r.args[0], "reservePct") == 0 && strcmp(r.args[1], "25") == 0);

  CHECK(parse("@a7 trip end 1764000000", r, buf) == SerialParse::Ok);
  CHECK(strcmp(r.id, "a7") == 0 && strcmp(r.verb, "trip") == 0 && r.argc == 2);
  CHECK(parse("@12345678 info", r, buf) == SerialParse::Ok);
  CHECK(strcmp(r.id, "12345678") == 0);

  CHECK(parse("@ status", r, buf) == SerialParse::BadId);
  CHECK(parse("@123456789 status", r, buf) == SerialParse::BadId);
  CHECK(parse("@a-b status", r, buf) == SerialParse::BadId);
  CHECK(parse("@7", r, buf) == SerialParse::Empty);
  CHECK(parse("   ", r, buf) == SerialParse::Empty);
  CHECK(parse("", r, buf) == SerialParse::Empty);

  CHECK(parse("x 1 2 3 4", r, buf) == SerialParse::Ok);
  CHECK(parse("x 1 2 3 4 5", r, buf) == SerialParse::TooManyArgs);
  CHECK(parse("@1 x 1 2 3 4 5", r, buf) == SerialParse::TooManyArgs);

  CHECK(findSerialCommand("STATUS") != nullptr);
  CHECK(findSerialCommand("Reboot") != nullptr);
  CHECK(findSerialCommand("statu") == nullptr);
  CHECK(findSerialCommand("") == nullptr);
  for (int i = 0; i < SERIAL_COMMAND_COUNT; i++) {
    CHECK(findSerialCommand(SERIAL_COMMANDS[i].name) == &SERIAL_COMMANDS[i]);
    CHECK(strlen(SERIAL_COMMANDS[i].summary) > 0);
  }

  // "log clear"
  const char* name = nullptr;
  const char* implied = nullptr;
  CHECK(serialAlias("CLEAR", name, implied) && strcmp(name, "log") == 0 && strcmp(implied, "clear") == 0);
  CHECK(!serialAlias("log", name, implied));

  // The whole string or nothing.
  float f;
  CHECK(parseFloatArg("25", f) && f == 25.0f);
  CHECK(parseFloatArg("-1.5", f) && f == -1.5f);
  CHECK(!parseFloatArg("12x", f));
  CHECK(!parseFloatArg("", f));
  CHECK(!parseFloatArg("nan", f));
  CHECK(!parseFloatArg("inf", f));
  uint32_t u;
  CHECK(parseUnsignedArg("4294967295", u) && u == 4294967295UL);
  CHECK(!parseUnsignedArg("4294967296", u));
  CHECK(!parseUnsignedArg("-1", u));
  CHECK(!parseUnsignedArg("1.0", u));
  long l;
  CHECK(parseIntArg("-3", l) && l == -3);
  CHECK(parseIntArg("365", l) && l == 365);
  CHECK(!parseIntArg("3d", l));
  CHECK(!parseIntArg("-", l));

  TEST_MAIN_END();
}
