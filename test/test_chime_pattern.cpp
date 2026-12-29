#include "../t4rryos/src/logic/ChimePattern.cpp"

#include "test_framework.h"

namespace {

bool same(const ChimePulses& a, const ChimePulses& b) {
  if (a.count != b.count) return false;
  for (uint8_t i = 0; i < a.count; i++) {
    if (a.isLong[i] != b.isLong[i]) return false;
  }
  return true;
}

}

int main() {
  const int total = (int)Chime::Count;

  // No two chimes sound alike.
  for (int i = 0; i < total; i++) {
    for (int k = i + 1; k < total; k++) {
      ChimePulses a = chimePattern((Chime)i);
      ChimePulses b = chimePattern((Chime)k);
      CHECK(!same(a, b));
    }
  }

  for (int i = 0; i < total; i++) {
    ChimePulses p = chimePattern((Chime)i);
    CHECK(p.count >= 1);
    CHECK(p.count <= CHIME_MAX_PULSES);
  }

  // Acknowledgements have no long pulse, problems start with one.
  {
    const Chime acks[] = {Chime::PortalUp, Chime::Accepted, Chime::PinReset};
    for (Chime c : acks) {
      ChimePulses p = chimePattern(c);
      for (uint8_t i = 0; i < p.count; i++) CHECK(!p.isLong[i]);
    }

    const Chime problems[] = {Chime::Failed, Chime::PortalDown, Chime::ApFailed,
                              Chime::BypassCritical, Chime::FaultStanding};
    for (Chime c : problems) CHECK(chimePattern(c).isLong[0]);
  }

  {
    ChimePulses crit = chimePattern(Chime::BypassCritical);
    CHECK(crit.count == 3);
    CHECK(crit.isLong[0] && crit.isLong[1] && crit.isLong[2]);

    ChimePulses safe = chimePattern(Chime::BypassSafe);
    CHECK(safe.count == 3);
    CHECK(!safe.isLong[0] && !safe.isLong[1] && safe.isLong[2]);

    ChimePulses hello = chimePattern(Chime::Hello);
    CHECK(hello.count == 3);
    CHECK(!hello.isLong[0] && hello.isLong[1] && !hello.isLong[2]);
  }

  for (int i = 0; i < total; i++) {
    Chime back;
    CHECK(chimeName((Chime)i)[0] != '\0');
    CHECK(chimeFromName(chimeName((Chime)i), back) && back == (Chime)i);
  }
  {
    Chime c;
    CHECK(chimeFromName("BYPASSCRITICAL", c) && c == Chime::BypassCritical);
    CHECK(!chimeFromName("beep", c));
    CHECK(chimeName(Chime::Count)[0] == '\0');
  }

  TEST_MAIN_END();
}
