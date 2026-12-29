#pragma once

#include <math.h>
#include <stdint.h>

// See documentation.md, Adapters.

const uint8_t SERIAL_PORTS = 1;        // VE.Direct 1
const uint8_t READINGS_MAX = 10;       // per connector
const uint32_t READING_STALE_MS = 10000;

struct Reading {
  const char* key;
  const char* label;             // on the page
  const char* unit;
  uint8_t decimals;
  const char* const* states;     // text for 0, 1, ..., ends with nullptr
};

class Readings {
 public:
  void set(uint8_t index, float value) {
    if (index >= READINGS_MAX) return;
    value_[index] = value;
    setMs_[index] = nowMs_;
  }
  void clear(uint8_t index) { set(index, NAN); }

  // NAN: none, or older than READING_STALE_MS
  void now(uint32_t ms) { nowMs_ = ms; }
  float value(uint8_t index) const {
    return nowMs_ - setMs_[index] < READING_STALE_MS ? value_[index] : NAN;
  }

 private:
  float value_[READINGS_MAX] = {NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN};
  uint32_t setMs_[READINGS_MAX] = {};
  uint32_t nowMs_ = 0;
};

struct SerialAdapter {
  const Reading* readings;
  uint8_t count;
  uint32_t baud;                 // 8N1
  // Returns within 5 ms; no delay, no heap, no pins. port counts from 0.
  void (*onByte)(uint8_t port, uint8_t byte, uint32_t ms, Readings& out);
};

// nullptr for a number or an unknown state.
inline const char* readingText(const Reading& r, float value) {
  if (!r.states || !(value >= 0.0f)) return nullptr;
  for (uint8_t i = 0; r.states[i]; i++) {
    if (i == (uint32_t)value) return r.states[i];
  }
  return nullptr;
}
