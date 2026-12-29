#include "../t4rryos/src/logic/PortalFollow.cpp"

#include "test_framework.h"

int main() {
  Features on;
  on.portalIgnition = PORTAL_IGNITION_ON;
  Features off;
  off.portalIgnition = PORTAL_IGNITION_OFF;

  CHECK(portalFollowsIgnition(on, true));
  CHECK(!portalFollowsIgnition(on, false));
  CHECK(!portalFollowsIgnition(off, true));

  // Once per ignition on.
  {
    PortalFollowState s;
    CHECK(!portalFollowOpens(s, true, false));
    CHECK(portalFollowOpens(s, true, true));
    CHECK(!portalFollowOpens(s, true, true));     // closed by hand: stays closed
    CHECK(!portalFollowOpens(s, true, false));
    CHECK(portalFollowOpens(s, true, true));      // next drive
  }

  // Boot with the engine running
  {
    PortalFollowState s;
    CHECK(portalFollowOpens(s, true, true));
    PortalFollowState t;
    CHECK(!portalFollowOpens(t, false, true));
    CHECK(portalFollowOpens(t, true, true));
  }

  // Switched off: never opens.
  {
    PortalFollowState s;
    CHECK(!portalFollowOpens(s, false, true));
    CHECK(!portalFollowOpens(s, false, false));
    CHECK(!portalHeldOpen(false, true));
    CHECK(portalHeldOpen(true, true));
    CHECK(!portalHeldOpen(true, false));
    CHECK(!portalButtonActs(true, true));
    CHECK(portalButtonActs(true, false));
    CHECK(portalButtonActs(false, true));
    CHECK(portalButtonActs(false, false));
  }

  TEST_MAIN_END();
}
