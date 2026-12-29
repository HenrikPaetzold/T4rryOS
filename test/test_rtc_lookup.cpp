#include "../t4rryos/src/logic/RtcLookup.h"

#include "test_framework.h"

int main() {
  // Not started: no try.
  RtcLookup l;
  CHECK(!l.pending() && !l.due(100000));

  // Across the millis() wrap.
  uint32_t t = 0xFFFFFFFFUL - RTC_LOOKUP_RETRY_MS;
  l.start(t);
  for (int i = 0; i < RTC_LOOKUP_RETRIES; i++) {
    CHECK(l.pending());
    CHECK(!l.due(t + RTC_LOOKUP_RETRY_MS - 1));
    t += RTC_LOOKUP_RETRY_MS;
    CHECK(l.due(t));
  }
  CHECK(!l.pending() && !l.due(t + RTC_LOOKUP_RETRY_MS));

  l.start(0);
  CHECK(l.due(RTC_LOOKUP_RETRY_MS));
  l.stop();
  CHECK(!l.pending() && !l.due(10 * RTC_LOOKUP_RETRY_MS));

  TEST_MAIN_END();
}
