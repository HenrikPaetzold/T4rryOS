#include "ConsumptionEstimator.h"

bool accumulateConsumption(LearnedState& l, float deltaAh, uint32_t unixDay) {
  bool filed = false;

  if (l.dayIndex != unixDay) {
    // Without parked days and the partial day after a cold start.
    if (l.dayIndex != 0 && l.dayAh >= DAILY_PLAUSIBLE_MIN_AH) {
      l.dayHistory[l.dayWrite] = (uint8_t)clampRange(l.dayAh + 0.5f, 0.0f, 255.0f);
      l.dayWrite = (uint8_t)((l.dayWrite + 1) % DAY_HISTORY_LEN);
      if (l.dayCount < DAY_HISTORY_LEN) l.dayCount++;
      filed = true;
    }
    l.dayIndex = unixDay;
    l.dayAh = 0.0f;
  }

  if (deltaAh < 0.0f) l.dayAh += -deltaAh;
  return filed;
}

bool learnedSaveDue(bool dirty, bool socSaved, const LearnedState& l, const LearnedState& stored) {
  return dirty || (socSaved && (l.dayIndex != stored.dayIndex || l.dayAh != stored.dayAh));
}
