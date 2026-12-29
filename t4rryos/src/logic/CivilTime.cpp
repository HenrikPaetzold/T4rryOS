#include "CivilTime.h"

namespace {

// Howard Hinnant, days_from_civil and civil_from_days.
int32_t daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const int32_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int32_t)doe - 719468;
}

void civilFromDays(int32_t z, int& y, unsigned& m, unsigned& d) {
  z += 719468;
  const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int32_t yy = (int32_t)yoe + era * 400;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp + (mp < 10 ? 3 : -9);
  y = yy + (m <= 2);
}

}

uint32_t civilToUnix(const CivilTime& t) {
  int32_t days = daysFromCivil(t.year, t.month, t.day);
  return (uint32_t)days * 86400UL + t.hour * 3600UL + t.minute * 60UL + t.second;
}

CivilTime unixToCivil(uint32_t unixTime) {
  int32_t days = (int32_t)(unixTime / 86400UL);
  uint32_t rem = unixTime % 86400UL;

  int y;
  unsigned m, d;
  civilFromDays(days, y, m, d);

  CivilTime t;
  t.year   = y;
  t.month  = (uint8_t)m;
  t.day    = (uint8_t)d;
  t.hour   = (uint8_t)(rem / 3600UL);
  t.minute = (uint8_t)((rem % 3600UL) / 60UL);
  t.second = (uint8_t)(rem % 60UL);
  return t;
}

namespace {
uint32_t lastSundayOf31(int year, unsigned month) {
  int32_t d = daysFromCivil(year, month, 31);
  int32_t weekday = ((d % 7) + 11) % 7;   // 0 = Sunday; 1970-01-01 was a Thursday
  return (uint32_t)(d - weekday) * 86400UL;
}
}

bool euSummerTime(uint32_t unixTime) {
  int year = unixToCivil(unixTime).year;
  uint32_t start = lastSundayOf31(year, 3) + 3600UL;
  uint32_t end = lastSundayOf31(year, 10) + 3600UL;
  return unixTime >= start && unixTime < end;
}

int32_t localOffsetS(uint32_t unixTime, int8_t baseQuarterHours, bool euDst) {
  int32_t off = (int32_t)baseQuarterHours * 900L;
  if (euDst && euSummerTime(unixTime)) off += 3600L;
  return off;
}
