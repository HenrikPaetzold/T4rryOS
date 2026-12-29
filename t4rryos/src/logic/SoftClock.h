#pragma once

#include <stdint.h>

// Without an RTC; lost on restart.
class SoftClock {
 public:
  void set(uint32_t unix, uint32_t ms) {
    base_ = unix;
    baseMs_ = ms;
    valid_ = true;
  }
  void clear() { valid_ = false; }
  bool valid() const { return valid_; }
  // Moves the base along: no interval spans a millis() wrap.
  uint32_t now(uint32_t ms) {
    uint32_t s = (ms - baseMs_) / 1000UL;
    base_ += s;
    baseMs_ += s * 1000UL;
    return base_;
  }

 private:
  uint32_t base_ = 0;
  uint32_t baseMs_ = 0;
  bool valid_ = false;
};
