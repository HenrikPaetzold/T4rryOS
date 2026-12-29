#pragma once

#include <stdint.h>

// One device, 16 registers, auto-increment
class TwoWire {
 public:
  uint8_t address = 0;
  uint8_t regs[16] = {};

  void beginTransmission(uint8_t a) { selected_ = a; first_ = true; }
  void write(uint8_t v) {
    if (first_) at_ = v;
    else if (selected_ == address) regs[at_++ & 15] = v;
    first_ = false;
  }
  uint8_t endTransmission() { return selected_ == address ? 0 : 2; }
  int requestFrom(int a, int n) { return a == address ? n : 0; }
  int read() { return regs[at_++ & 15]; }

 private:
  uint8_t selected_ = 0, at_ = 0;
  bool first_ = false;
};
