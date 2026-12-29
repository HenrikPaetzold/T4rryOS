#ifdef T4_FAULTS

#include "Faults.h"

#include <Arduino.h>
#include <FreeRTOS.h>
#include <queue.h>
#include <task.h>
#include <cstring>

#include "../IpcTypes.h"
#include "DiagLog.h"
#include "EventLog.h"

namespace {

enum class Want : uint8_t { None, Hang, Loop, Null, Recurse, Panic };
volatile Want want = Want::None;
volatile long logLeft = 0;
volatile long diagLeft = 0;
volatile long outputs = 0;
volatile long blocks = 0;

[[noreturn]] void hang() {
  while (true) vTaskDelay(pdMS_TO_TICKS(1000));
}

__attribute__((noinline)) uint32_t recurse(uint32_t depth) {
  volatile uint8_t pad[128];
  pad[0] = (uint8_t)depth;
  return recurse(depth + 1) + pad[0];
}

}

namespace Faults {

const char* command(const char* what, long n) {
  static const struct { const char* name; Want w; } kinds[] = {
    {"hang", Want::Hang}, {"loop", Want::Loop}, {"null", Want::Null},
    {"recurse", Want::Recurse}, {"panic", Want::Panic},
  };
  for (const auto& k : kinds) {
    if (strcmp(what, k.name) == 0) {
      want = k.w;
      return nullptr;
    }
  }
  if (strcmp(what, "io") == 0) {
    outputs = n;
    return nullptr;
  }
  if (strcmp(what, "vedirect") == 0) {
    blocks = n;
    return nullptr;
  }
  if (n <= 0) return "fault hang|loop|null|recurse|panic | log <n> | diag <n>";
  if (strcmp(what, "log") == 0) logLeft = n;
  else if (strcmp(what, "diag") == 0) diagLeft = n;
  else return "fault hang|loop|null|recurse|panic | log <n> | diag <n>";
  return nullptr;
}

void left(long& log, long& diag) {
  log = logLeft;
  diag = diagLeft;
}

bool outputForced(uint8_t i) { return outputs >> i & 1; }

void pollPortal() {
  switch (want) {
    case Want::Hang: hang();
    case Want::Null: *(volatile uint32_t*)0 = 1; break;   // boot ROM: bus fault
    case Want::Recurse: recurse(0); break;
    case Want::Panic: panic("test"); break;
    default: break;
  }
}

// One block a second out of VE.Direct 1.
void pollPorts() {
  static uint32_t sentMs = 0;
  if (blocks <= 0 || millis() - sentMs < 1000) return;
  sentMs = millis();
  blocks = blocks - 1;
  const char* text = "\r\nV\t13240\r\nI\t6400\r\nPPV\t87\r\nCS\t3\r\nChecksum\t";
  uint8_t sum = 0;
  for (const char* c = text; *c; c++) sum += (uint8_t)*c;
  Serial2.print(text);
  Serial2.write((uint8_t)(0 - sum));
}

void pollLoop() {
  if (want == Want::Loop) hang();
}

void pump() {
  while (logLeft > 0 && uxQueueSpacesAvailable(logRequestQueue) >= 2) {
    EventLog::requestStart(EventCategory::SensorError, 0);
    EventLog::requestResolve(EventCategory::SensorError, 0);
    logLeft = logLeft - 1;
  }
  while (diagLeft > 0 && uxQueueSpacesAvailable(diagQueue) > 0) {
    Diag::note(DiagCode::TempRead, (int32_t)diagLeft, 0);
    diagLeft = diagLeft - 1;
  }
}

}

#endif
