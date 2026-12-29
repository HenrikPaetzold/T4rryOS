#include <stdlib.h>

#include "../logic/VeDirect.h"
#include "Adapter.h"

// MPPT, BMV, SmartShunt, Orion XS

namespace {

const uint8_t kCsCode[] = {0, 1, 2, 3, 4, 5, 6, 7, 9, 11, 245, 246, 247, 248, 252};
const char* const kCsText[] = {"aus", "Sparbetrieb", "Fehler", "Bulk", "Absorption", "Float", "Storage",
                               "Ausgleich", "Inverter", "Netzteil", "startet", "Absorption",
                               "Ausgleich", "BatterySafe", "extern", nullptr};
static_assert(sizeof(kCsText) / sizeof(kCsText[0]) == sizeof(kCsCode) + 1, "one text per code");

// VE.Direct labels
const Reading kReadings[] = {
  {"PPV", "Solar", "W", 0, nullptr},
  {"P", "Leistung", "W", 0, nullptr},
  {"V", "Spannung", "V", 2, nullptr},
  {"I", "Strom", "A", 1, nullptr},
  {"SOC", "Ladezustand", "%", 1, nullptr},
  {"DC_IN_V", "Eingang", "V", 2, nullptr},
  {"CS", "Zustand", "", 0, kCsText},
  {"H20", "Ertrag heute", "kWh", 2, nullptr},
  {"ERR", "Fehler", "", 0, nullptr},
};
const float kFactor[] = {1.0f, 1.0f, 0.001f, 0.001f, 0.1f, 0.01f, 1.0f, 0.01f, 1.0f};
const uint8_t COUNT = sizeof(kReadings) / sizeof(kReadings[0]);
static_assert(COUNT <= READINGS_MAX, "too many readings");
static_assert(sizeof(kFactor) / sizeof(kFactor[0]) == COUNT, "one factor per reading");
const uint8_t CS = 6;
const uint8_t ERR = 8;

float stateIndex(float code) {
  for (uint8_t i = 0; i < sizeof(kCsCode); i++) {
    if (kCsCode[i] == code) return i;
  }
  return NAN;
}

VeDirect parser[SERIAL_PORTS];

void onByte(uint8_t port, uint8_t byte, uint32_t, Readings& out) {
  VeDirect& p = parser[port];
  if (!p.feed(byte)) return;
  for (uint8_t i = 0; i < COUNT; i++) {
    const char* text = p.value(kReadings[i].key);
    if (!text) continue;                    // a BMV splits its fields over two blocks
    char* end;
    float v = strtof(text, &end) * kFactor[i];
    if (end == text || *end) v = NAN;       // "---"
    if (i == CS) v = stateIndex(v);
    if (i == ERR && v == 0.0f) v = NAN;
    out.set(i, v);
  }
}

}

extern const SerialAdapter victronAdapter;
const SerialAdapter victronAdapter = {kReadings, COUNT, 19200, onByte};
