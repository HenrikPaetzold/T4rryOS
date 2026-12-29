#pragma once

#include <stdint.h>
#include <string.h>

#include "../Config.h"

inline int logSegment(uint32_t id) { return (int)((id % LOG_CAPACITY) / LOG_SEGMENT_RECORDS); }
inline int logIndex(uint32_t id) { return (int)((id % LOG_CAPACITY) % LOG_SEGMENT_RECORDS); }

// "%04x.bin", one record per file.
inline bool isOldLogSlot(const char* name) {
  if (strlen(name) != 8 || strcmp(name + 4, ".bin") != 0) return false;
  for (int i = 0; i < 4; i++) {
    char c = name[i];
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}
