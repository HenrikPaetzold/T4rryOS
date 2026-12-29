#pragma once

#include "../IpcTypes.h"

namespace EventLog {
  void requestStart(EventCategory category, float temp);
  void requestResolve(EventCategory category, float temp);
  const char* categoryName(EventCategory category);
  // "cfg=43464732/120/60 soc=... log=... meta=... diag=... dsum=..."
  void layoutText(char* buf, size_t size);
  void formatRecordLine(const LogRecord& record, bool hasPrev, const LogRecord& prev,
                        char* buf, size_t size);
}

void FlashLogTask(void* pvParameters);
