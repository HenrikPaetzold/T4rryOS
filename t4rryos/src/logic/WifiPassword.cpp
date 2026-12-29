#include "WifiPassword.h"

#include <cstring>

bool wifiPasswordWellFormed(const char* pass) {
  if (!pass) return false;
  size_t n = strlen(pass);
  if (n < (size_t)WIFI_PASS_MIN_LEN || n > (size_t)WIFI_PASS_MAX_LEN) return false;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)pass[i];
    if (c <= 0x20 || c > 0x7E) return false;
  }
  return true;
}

const char* wifiPasswordInUse(const char* stored) {
  return wifiPasswordWellFormed(stored) ? stored : PORTAL_PASSWORD;
}
