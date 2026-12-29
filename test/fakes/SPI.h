#pragma once

#include <stdint.h>

enum { MSBFIRST = 1, SPI_MODE0 = 0 };
struct SPISettings { SPISettings(uint32_t, int, int) {} };

// MCP2515; ignores the first `deaf` instructions
class SPIClassRP2040 {
 public:
  uint8_t regs[128] = {};
  int deaf = 0;
  bool present = true;

  void setRX(int) {}
  void setSCK(int) {}
  void setTX(int) {}
  void begin(bool) {}
  void beginTransaction(SPISettings) {}
  void endTransaction() {}

  void select(bool low) {
    if (low) at_ = 0;
    else if (at_ && deaf) deaf--;
  }
  uint8_t transfer(uint8_t v) {
    int i = at_++;
    if (!present || deaf) return 0xFF;
    if (i == 0) {
      op_ = v;
      if (v == 0xC0) mode(0x87);
    } else if (i == 1) {
      reg_ = v;
    } else if (op_ == 0x03) {
      return regs[reg_];
    } else if (op_ == 0x02) {
      if (reg_ == 0x0F) mode(v);
      else regs[reg_] = v;
    }
    return 0xFF;
  }

 private:
  int at_ = 0;
  uint8_t op_ = 0, reg_ = 0;
  void mode(uint8_t ctrl) { regs[0x0F] = ctrl; regs[0x0E] = ctrl & 0xE0; }
};
