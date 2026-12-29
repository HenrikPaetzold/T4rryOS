#include "../t4rryos/src/logic/WifiPassword.cpp"

#include <cstring>
#include <string>

#include "test_framework.h"

int main() {
  // WPA2: 8 to 63.
  CHECK(wifiPasswordWellFormed("12345678"));
  CHECK(wifiPasswordWellFormed(std::string(63, 'x').c_str()));
  CHECK(!wifiPasswordWellFormed(std::string(64, 'x').c_str()));
  CHECK(!wifiPasswordWellFormed("1234567"));
  CHECK(!wifiPasswordWellFormed(""));
  CHECK(!wifiPasswordWellFormed(nullptr));
  CHECK(!wifiPasswordWellFormed("with space"));
  CHECK(!wifiPasswordWellFormed("tab\there1"));
  CHECK(!wifiPasswordWellFormed("umlaut\xc3\xa4xyz"));    // not ASCII
  CHECK(wifiPasswordWellFormed("~!@#$%^&*()\"\\"));

  // Garbled: the default, so nobody is locked out.
  CHECK(strcmp(wifiPasswordInUse(""), PORTAL_PASSWORD) == 0);
  CHECK(strcmp(wifiPasswordInUse("short"), PORTAL_PASSWORD) == 0);
  CHECK(strcmp(wifiPasswordInUse("my own pass"), PORTAL_PASSWORD) == 0);
  CHECK(strcmp(wifiPasswordInUse("MyOwnPass1"), "MyOwnPass1") == 0);

  CHECK(wifiPasswordWellFormed(PORTAL_PASSWORD));

  TEST_MAIN_END();
}
