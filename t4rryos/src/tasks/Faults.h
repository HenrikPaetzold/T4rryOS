#pragma once

#include <stdint.h>

// Test build only (-DT4_FAULTS).
namespace Faults {
#ifdef T4_FAULTS
  // Usage text, nullptr when ok
  const char* command(const char* what, long n);
  void left(long& log, long& diag);
  void pollPortal();
  void pollPorts();
  void pollLoop();
  void pump();
  bool outputForced(uint8_t i);
#else
  inline void pollPortal() {}
  inline void pollPorts() {}
  inline void pollLoop() {}
  inline void pump() {}
  inline bool outputForced(uint8_t) { return false; }
#endif
}
