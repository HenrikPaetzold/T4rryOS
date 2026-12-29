#pragma once

#include <Arduino.h>
#include <Wire.h>

#include "Rtc.h"

namespace Ds3231 {

bool begin(TwoWire& bus);

bool readIdentity(uint8_t& status, uint8_t& tempMsb, uint8_t& tempLsb);

// False when silent or the oscillator stopped.
bool read(uint32_t& unixTime);

RtcRead readTime(uint32_t& unixTime);

bool write(uint32_t unixTime);

}
