#pragma once

#include <Arduino.h>

#include "../Settings.h"

// Ignition on holds the portal open; off starts the idle timeout.

inline bool portalIgnitionOn(const Features& f) { return f.portalIgnition != PORTAL_IGNITION_OFF; }

inline bool portalFollowsIgnition(const Features& f, bool ignSenseInstalled) {
  return ignSenseInstalled && portalIgnitionOn(f);
}

struct PortalFollowState {
  bool lastIgnition = false;
};

// True on each rising edge.
bool portalFollowOpens(PortalFollowState& s, bool following, bool ignitionOn);

inline bool portalHeldOpen(bool following, bool ignitionOn) { return following && ignitionOn; }

inline bool portalButtonActs(bool following, bool ignitionOn) { return !portalHeldOpen(following, ignitionOn); }
