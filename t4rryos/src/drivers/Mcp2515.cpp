#include "Mcp2515.h"

#include "../Config.h"
#include "../logic/Mcp2515Regs.h"

namespace {

const uint32_t SPI_HZ = 1000000;
// Not verified: start-up of the 16 MHz crystal.
const uint32_t OSC_START_MS = 5;
const int SLEEP_TRIES = 5;

uint8_t transfer(SPIClassRP2040& bus, uint8_t instruction, uint8_t reg, uint8_t value) {
  bus.beginTransaction(SPISettings(SPI_HZ, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_CAN_CS, LOW);
  bus.transfer(instruction);
  uint8_t in = 0;
  if (instruction != MCP2515_RESET) {
    bus.transfer(reg);
    in = bus.transfer(value);
  }
  digitalWrite(PIN_CAN_CS, HIGH);
  bus.endTransaction();
  return in;
}

}

namespace Mcp2515 {

bool sleep(SPIClassRP2040& bus, uint8_t& status) {
  digitalWrite(PIN_CAN_CS, HIGH);
  pinMode(PIN_CAN_CS, OUTPUT);
  pinMode(PIN_CAN_MISO, INPUT_PULLUP);   // floats while CS is high
  bus.setRX(PIN_CAN_MISO);
  bus.setSCK(PIN_CAN_SCK);
  bus.setTX(PIN_CAN_MOSI);
  bus.begin(false);

  // Clears WAKIE: the bus does not wake it.
  transfer(bus, MCP2515_RESET, 0, 0);
  for (int i = 0; i < SLEEP_TRIES; i++) {
    delay(OSC_START_MS);
    transfer(bus, MCP2515_WRITE, MCP2515_REG_CANCTRL, MCP2515_MODE_SLEEP);   // CLKOUT off too
    status = transfer(bus, MCP2515_READ, MCP2515_REG_CANSTAT, 0);
    if ((status & MCP2515_MODE_MASK) == MCP2515_MODE_SLEEP) return true;
  }
  return false;
}

}
