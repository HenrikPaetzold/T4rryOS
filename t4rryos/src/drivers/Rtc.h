#pragma once

#include <Arduino.h>
#include <Wire.h>

// Stopped: the time is lost.
enum class RtcRead : uint8_t { Ok = 0, Bus = 1, Stopped = 2 };

namespace Rtc {

// DS3231 first, then PCF8563.
bool begin(TwoWire& bus);

// False for another chip at the DS3231's address.
bool identified(int32_t& a, int32_t& b);

RtcRead readTime(uint32_t& unixTime);

bool write(uint32_t unixTime);

}
