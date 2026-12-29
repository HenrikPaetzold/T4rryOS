#pragma once

#include <stdint.h>

// Microchip DS20001801K, sections 10 and 12
const uint8_t MCP2515_RESET = 0xC0;
const uint8_t MCP2515_READ  = 0x03;
const uint8_t MCP2515_WRITE = 0x02;

const uint8_t MCP2515_REG_CANSTAT = 0x0E;
const uint8_t MCP2515_REG_CANCTRL = 0x0F;

const uint8_t MCP2515_MODE_MASK  = 0xE0;
const uint8_t MCP2515_MODE_SLEEP = 0x20;
