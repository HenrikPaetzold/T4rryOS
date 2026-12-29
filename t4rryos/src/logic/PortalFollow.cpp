#include "PortalFollow.h"

bool portalFollowOpens(PortalFollowState& s, bool following, bool ignitionOn) {
  bool ign = following && ignitionOn;
  bool rising = ign && !s.lastIgnition;
  s.lastIgnition = ign;
  return rising;
}
