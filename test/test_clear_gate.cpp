#include "../t4rryos/src/logic/ClearGate.cpp"

#include <cstring>

#include "test_framework.h"

int main() {
  const uint32_t WIN = 10000, TO = 120000;

  {
    ClearWait w;
    w.doneBefore = 4;
    w.sinceMs = 1000;
    CHECK(clearPoll(w, 4, true, 2000, TO) == ClearPoll::Pending);
    CHECK(clearPoll(w, 5, true, 2000, TO) == ClearPoll::Ok);
    CHECK(clearPoll(w, 5, false, 2000, TO) == ClearPoll::Failed);
    CHECK(clearPoll(w, 4, true, 1000 + TO, TO) == ClearPoll::Timeout);
  }

  {
    ClearGate g;
    CHECK(g.arm(true, 0, WIN));
    CHECK(g.busy() && g.wipe());
    CHECK(!g.arm(false, 0, WIN));
    for (int i = 0; i < 3; i++) CHECK(g.tick(100 * i, true, false, 3, 0, false, TO) == ClearGate::Event::None);
    CHECK(g.tick(WIN, false, false, 3, 0, false, TO) == ClearGate::Event::Start);
    ClearWait w;
    w.doneBefore = 0;
    w.sinceMs = WIN;
    CHECK(g.started(true, w));
    CHECK(g.state() == LogClearGate::Clearing);
    CHECK(g.tick(WIN + 10, false, false, 3, 0, false, TO) == ClearGate::Event::None);
    CHECK(g.tick(WIN + 20, false, false, 3, 1, true, TO) == ClearGate::Event::Done);
    CHECK(g.state() == LogClearGate::Done && !g.busy());
  }

  for (int presses = 2; presses <= 4; presses += 2) {
    ClearGate g;
    g.arm(false, 0, WIN);
    for (int i = 0; i < presses; i++) g.tick(10, true, false, 3, 0, false, TO);
    CHECK(g.tick(WIN, false, false, 3, 0, false, TO) == ClearGate::Event::Failed);
    CHECK(g.state() == LogClearGate::Failed);
  }
  {
    ClearGate g;
    g.arm(false, 0, WIN);
    for (int i = 0; i < 3; i++) g.tick(10, true, false, 3, 0, false, TO);
    g.tick(20, false, true, 3, 0, false, TO);
    CHECK(g.tick(WIN, false, false, 3, 0, false, TO) == ClearGate::Event::Failed);
  }

  // No read-back in time fails.
  {
    ClearGate g;
    ClearWait w;
    w.sinceMs = 0;
    CHECK(g.started(false, w));
    CHECK(!g.started(false, w));
    CHECK(g.busy());
    CHECK(g.tick(TO, false, false, 3, 0, false, TO) == ClearGate::Event::Failed);
    CHECK(strcmp(gateName(g.state()), "failed") == 0);
  }

  TEST_MAIN_END();
}
