#pragma once

#include <Arduino.h>

struct CivilTime {
  int      year;
  uint8_t  month;   // 1-12
  uint8_t  day;     // 1-31
  uint8_t  hour;
  uint8_t  minute;
  uint8_t  second;
};

uint32_t civilToUnix(const CivilTime& t);
CivilTime unixToCivil(uint32_t unixTime);

// Last Sunday of March to last Sunday of October, 01:00 UTC.
bool euSummerTime(uint32_t unixTime);

int32_t localOffsetS(uint32_t unixTime, int8_t baseQuarterHours, bool euDst);

inline uint32_t toLocal(uint32_t unixTime, int8_t baseQuarterHours, bool euDst) {
  return (uint32_t)((int32_t)unixTime + localOffsetS(unixTime, baseQuarterHours, euDst));
}
