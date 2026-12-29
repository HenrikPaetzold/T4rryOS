#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "Rtc.h"

namespace Pcf8563 {

bool begin(TwoWire& bus);

RtcRead readTime(uint32_t& unixTime);

bool write(uint32_t unixTime);

}
