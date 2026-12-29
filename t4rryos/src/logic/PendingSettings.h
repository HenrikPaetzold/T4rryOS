#pragma once

#include <stdint.h>

#include "../Settings.h"

// Builds on the last queued change until FlashLogTask has stored it.
class PendingSettings {
 public:
  const Settings& base(const Settings& stored, uint32_t appliedSeq) const {
    return seq_ != appliedSeq ? latest_ : stored;
  }
  uint32_t push(const Settings& s) {
    latest_ = s;
    return ++seq_;
  }

 private:
  Settings latest_ = {};
  uint32_t seq_ = 0;
};
