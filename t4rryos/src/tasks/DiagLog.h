#pragma once

#include <Arduino.h>
#include <FreeRTOS.h>
#include <queue.h>

#include "../logic/DiagStore.h"

namespace Diag {
  // Any task, never blocks. a and b as in DIAG_CODES.
  void note(DiagCode code, int32_t a = 0, int32_t b = 0);
  inline void noteQueueFull(DiagQueue q) { note(DiagCode::QueueFull, (int32_t)q, 1); }
}

// FlashLogTask only.
namespace DiagLog {
  void begin(uint16_t bootId);
  void pump(uint32_t nowUnix, bool clockValid);
  void saveIfDue(bool force);
  bool clear();
  void dump(QueueHandle_t target, uint32_t nowUnix);
  uint32_t records();
  // Counted only: the flash is failing.
  void countFsError(DiagCode code, DiagFile file);
}
