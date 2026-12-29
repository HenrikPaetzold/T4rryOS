#pragma once

#include <stdint.h>

#include "../Config.h"

// The PCF8563 is silent until its crystal runs.
class RtcLookup {
 public:
  void start(uint32_t ms) {
    left_ = RTC_LOOKUP_RETRIES;
    lastMs_ = ms;
  }
  void stop() { left_ = 0; }
  bool pending() const { return left_ > 0; }
  bool due(uint32_t ms) {
    if (left_ == 0 || ms - lastMs_ < RTC_LOOKUP_RETRY_MS) return false;
    lastMs_ = ms;
    left_--;
    return true;
  }

 private:
  uint8_t left_ = 0;
  uint32_t lastMs_ = 0;
};
