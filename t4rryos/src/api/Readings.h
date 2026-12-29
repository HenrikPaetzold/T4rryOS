#pragma once

#include "../Config.h"
#include "../logic/FieldWriter.h"

struct ReadingRow {
  const char* port;
  const char* key;
  const char* label;
  const char* unit;
  uint8_t decimals;
  float value;
  const char* text;     // nullptr: a number
};

const uint8_t READING_ROWS = SERIAL_PORTS * READINGS_MAX + IO_COUNT;

uint8_t listReadings(ReadingRow (&rows)[READING_ROWS]);

void writeReading(FieldWriter& w, const ReadingRow& r);
