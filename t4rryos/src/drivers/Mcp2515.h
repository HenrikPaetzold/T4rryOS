#pragma once

#include <Arduino.h>
#include <SPI.h>

namespace Mcp2515 {

// Awake after power-up (5 mA). False when not confirmed.
bool sleep(SPIClassRP2040& bus, uint8_t& status);

}
