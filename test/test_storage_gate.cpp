#include "../t4rryos/src/logic/StorageGate.cpp"

#include "test_framework.h"

int main() {
  {
    StorageGateState g;
    CHECK(storageAllowsCharge(g, 50.0f, 80.0f, true, 5.0f));
    CHECK(storageAllowsCharge(g, 79.9f, 80.0f, true, 5.0f));
    CHECK(!storageAllowsCharge(g, 80.0f, 80.0f, true, 5.0f));
  }

  {
    StorageGateState g;
    storageAllowsCharge(g, 80.0f, 80.0f, true, 5.0f);      // blocked
    CHECK(!storageAllowsCharge(g, 78.0f, 80.0f, true, 5.0f));
    CHECK(!storageAllowsCharge(g, 75.1f, 80.0f, true, 5.0f));
    CHECK(storageAllowsCharge(g, 75.0f, 80.0f, true, 5.0f));   // 5 points below
  }

  {
    StorageGateState g;
    storageAllowsCharge(g, 80.0f, 80.0f, true, 5.0f);
    storageAllowsCharge(g, 70.0f, 80.0f, true, 5.0f);
    CHECK(storageAllowsCharge(g, 79.0f, 80.0f, true, 5.0f));
    CHECK(!storageAllowsCharge(g, 80.0f, 80.0f, true, 5.0f));
  }

  // It would end the sync window.
  {
    StorageGateState g;
    CHECK(storageAllowsCharge(g, 100.0f, 100.0f, true, 5.0f));
    CHECK(storageAllowsCharge(g, 99.9f, 100.0f, true, 5.0f));
    CHECK(g.allow);

    StorageGateState h;
    storageAllowsCharge(h, 60.0f, 60.0f, true, 5.0f);
    CHECK(!h.allow);
    CHECK(storageAllowsCharge(h, 100.0f, 100.0f, true, 5.0f));
  }

  // An untrusted reading never blocks.
  {
    StorageGateState g;
    storageAllowsCharge(g, 80.0f, 80.0f, true, 5.0f);      // blocked first
    CHECK(storageAllowsCharge(g, 100.0f, 100.0f, false, 5.0f));
    CHECK(g.allow);
  }

  // Engine running: band of 1.
  {
    StorageGateState g;
    storageAllowsCharge(g, 55.0f, 55.0f, true, 1.0f);      // blocked
    CHECK(!storageAllowsCharge(g, 54.5f, 55.0f, true, 1.0f));
    CHECK(storageAllowsCharge(g, 54.0f, 55.0f, true, 1.0f));
  }

  TEST_MAIN_END();
}
