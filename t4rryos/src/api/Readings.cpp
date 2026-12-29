#include "Readings.h"

#include <Arduino.h>
#include <FreeRTOS.h>
#include <queue.h>

#include "../IpcTypes.h"

namespace {

const char* const PORT_NAMES[] = {"vedirect1"};
static_assert(sizeof(PORT_NAMES) / sizeof(PORT_NAMES[0]) == SERIAL_PORTS, "one name per port");
const char* const IO_NAMES[] = {"io1", "io2", "io3", "io4"};
const char* const IO_LABELS[] = {"IO1", "IO2", "IO3", "IO4"};

}

uint8_t listReadings(ReadingRow (&rows)[READING_ROWS]) {
  uint8_t n = 0;
  ReadingsState s;
  if (xQueuePeek(readingsQueue, &s, 0) == pdTRUE) {
    for (uint8_t p = 0; p < SERIAL_PORTS; p++) {
      const SerialAdapter* a = SERIAL_ADAPTERS[p];
      for (uint8_t i = 0; a && i < a->count && i < READINGS_MAX; i++) {
        float v = s.value[p][i];
        if (isnan(v)) continue;
        const Reading& r = a->readings[i];
        rows[n++] = {PORT_NAMES[p], r.key, r.label, r.unit, r.decimals, v, readingText(r, v)};
      }
    }
  }
  IoState io;
  if (xQueuePeek(ioStateQueue, &io, 0) == pdTRUE) {
    for (uint8_t i = 0; i < IO_COUNT; i++) {
      const IoPortState& p = io.port[i];
      if (p.role == IoRole::Voltage) {
        rows[n++] = {IO_NAMES[i], "voltage", IO_LABELS[i], "V", 2, p.volts, nullptr};
      } else if (p.role == IoRole::Contact) {
        rows[n++] = {IO_NAMES[i], "contact", IO_LABELS[i], "", 0, p.high ? 1.0f : 0.0f, p.high ? "an" : "aus"};
      }
    }
  }
  return n;
}

void writeReading(FieldWriter& w, const ReadingRow& r) {
  w.text("port", r.port);
  w.text("key", r.key);
  w.text("label", r.label);
  w.num("value", r.value, r.decimals);
  w.integer("decimals", r.decimals);
  w.text("unit", r.unit);
  if (r.text) w.text("text", r.text);
  else w.null("text");
}
