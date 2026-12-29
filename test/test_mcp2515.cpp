#include <Arduino.h>
#include <SPI.h>

enum { LOW = 0, HIGH = 1, OUTPUT = 1, INPUT_PULLUP = 2 };
static SPIClassRP2040 bus;
static void pinMode(int, int) {}
static void digitalWrite(int, int level) { bus.select(level == LOW); }
static void delay(unsigned long) {}

#include "../t4rryos/src/drivers/Mcp2515.cpp"

#include "test_framework.h"

int main() {
  uint8_t status = 0;

  bus.regs[MCP2515_REG_CANSTAT] = 0x80;   // configuration mode after power-up
  CHECK(Mcp2515::sleep(bus, status));
  CHECK(status == 0x20 && bus.regs[MCP2515_REG_CANCTRL] == 0x20);

  // Restart of the Pico alone.
  CHECK(Mcp2515::sleep(bus, status));

  // Crystal not up yet: accesses are lost.
  bus.regs[MCP2515_REG_CANSTAT] = 0x80;
  bus.deaf = 3;
  CHECK(Mcp2515::sleep(bus, status));

  bus.present = false;
  CHECK(!Mcp2515::sleep(bus, status) && status == 0xFF);

  TEST_MAIN_END();
}
