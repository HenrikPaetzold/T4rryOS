#pragma once

#include <Arduino.h>

#include "../Config.h"

// Printable ASCII without spaces.
bool wifiPasswordWellFormed(const char* pass);

const char* wifiPasswordInUse(const char* stored);
