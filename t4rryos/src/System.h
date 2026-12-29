#pragma once

#include "logic/Watchdog.h"

namespace System {
  void init();

  // Also inside long loops.
  void heartbeat(Beat b);
  void supervise();

  ResetCause resetCause();
  Beat resetBeat();             // Beat::Count when unknown
  uint32_t faultPc();           // 0 without a crash
  uint8_t resetStreak();        // this boot included
  void clearResetStreak();
  uint32_t stackFreeBytes(Beat b);
}
