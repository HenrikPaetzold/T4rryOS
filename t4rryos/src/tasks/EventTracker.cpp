#include "EventTracker.h"

#include "EventLog.h"

void closeLeftOpen(bool known, bool active, float value, bool& checked,
                   EventCategory category) {
  if (checked || !known) return;
  checked = true;
  if (!active) EventLog::requestResolve(category, value);
}

void trackSustainedEvent(bool active, float value, unsigned long sustainMs,
                         uint32_t now, uint32_t& activeSince, bool& loggedAsStarted,
                         EventCategory category) {
  if (active) {
    if (activeSince == 0) activeSince = now;

    if (!loggedAsStarted && now - activeSince >= sustainMs) {
      EventLog::requestStart(category, value);
      loggedAsStarted = true;
    }
  } else {
    if (loggedAsStarted) {
      EventLog::requestResolve(category, value);
      loggedAsStarted = false;
    }
    activeSince = 0;
  }
}
