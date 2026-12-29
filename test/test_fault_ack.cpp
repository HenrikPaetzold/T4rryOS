#include "../t4rryos/src/logic/FaultAck.h"

#include "test_framework.h"

int main() {
  FaultAck a;

  // Due until a press.
  CHECK(a.due(0b001) == 0b001);
  a.ack(0b001);
  CHECK(a.due(0b001) == 0);

  // A second kind sounds again.
  CHECK(a.due(0b011) == 0b010);
  a.ack(0b011);
  CHECK(a.due(0b011) == 0);

  // Cleared and back: sounds again.
  CHECK(a.due(0b010) == 0);
  CHECK(a.due(0b011) == 0b001);

  CHECK(a.due(0) == 0);

  // A second kind sounds at once, while the first still stands.
  FaultAck b;
  CHECK(b.joined(0b001));
  CHECK(!b.joined(0b001));
  CHECK(b.joined(0b011));
  CHECK(!b.joined(0b010));
  CHECK(b.joined(0b011));

  // A press does not end a low battery.
  FaultAck c;
  c.ack(FAULT_RESERVE | FAULT_CUTOFF | 0b001);
  CHECK(c.due(FAULT_RESERVE | FAULT_CUTOFF | 0b001) == FAULTS_CHARGE);
  TEST_MAIN_END();
}
