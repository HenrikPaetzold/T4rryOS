#include "../t4rryos/src/logic/ConsumptionEstimator.cpp"

#include "test_framework.h"

namespace {

bool nearly(float a, float b) {
  float d = a - b;
  if (d < 0.0f) d = -d;
  return d < 0.01f;
}

// Over 24 ticks. True: day recorded.
bool runDay(LearnedState& l, uint32_t day, float ahPerDay) {
  for (int h = 0; h < 24; h++) accumulateConsumption(l, -ahPerDay / 24.0f, day);
  return accumulateConsumption(l, 0.0f, day + 1);
}

// /soc.bin every 1 Ah
struct Device {
  LearnedState flash, l;
  float sinceSave = 0.0f;
  int writes = 0;

  void tick(uint32_t day, float ah, bool planned = false) {
    bool filed = accumulateConsumption(l, -ah, day);
    sinceSave += ah;
    bool socSaved = planned || sinceSave >= 0.999f;
    if (socSaved) sinceSave = 0.0f;
    if (learnedSaveDue(filed, socSaved, l, flash)) {
      flash = l;
      writes++;
    }
  }
  void restart() { l = flash; }
};

}

int main() {
  // Only discharge counts.
  {
    LearnedState l;
    accumulateConsumption(l, 0.0f, 100);          // open day 100
    for (int h = 0; h < 24; h++) accumulateConsumption(l, +5.0f, 100);
    CHECK(nearly(l.dayAh, 0.0f));
    CHECK(!accumulateConsumption(l, 0.0f, 101));
    CHECK(l.dayCount == 0);
  }

  {
    LearnedState l;
    accumulateConsumption(l, 0.0f, 100);
    CHECK(runDay(l, 100, 20.0f));
    CHECK(l.dayCount == 1);
    CHECK(l.dayHistory[0] == 20);
    CHECK(nearly(l.dayAh, 0.0f));
    CHECK(l.dayIndex == 101);
    CHECK(nearly(measuredDailyAh(l), 20.0f));
  }

  // Partial day after a cold start
  {
    LearnedState l;
    CHECK(!accumulateConsumption(l, -8.0f, 100));
    CHECK(l.dayCount == 0);
    CHECK(l.dayIndex == 100);
  }

  // Parked at 0.24 Ah a day
  {
    LearnedState l;
    accumulateConsumption(l, 0.0f, 100);
    for (uint32_t d = 100; d < 160; d++) CHECK(!runDay(l, d, 0.24f));
    CHECK(l.dayCount == 0);
    CHECK(nearly(measuredDailyAh(l), 0.0f));
    Settings s;
    CHECK(dailySourceOf(s, l) == DailySource::Fallback);
    CHECK(nearly(effectiveDailyAh(s, l), DAILY_CONSUMPTION_FALLBACK_AH));
  }

  {
    LearnedState l;
    accumulateConsumption(l, 0.0f, 100);
    runDay(l, 100, 20.0f);                                      // one day of use
    for (uint32_t d = 101; d < 160; d++) runDay(l, d, 0.24f);    // two months parked
    CHECK(l.dayCount == 1);
    CHECK(nearly(measuredDailyAh(l), 20.0f));
    Settings s;
    CHECK(dailySourceOf(s, l) == DailySource::Measured);
  }

  // The peak counts.
  {
    LearnedState l;
    accumulateConsumption(l, 0.0f, 100);
    runDay(l, 100, 18.0f);
    runDay(l, 101, 31.0f);
    runDay(l, 102, 12.0f);
    CHECK(l.dayCount == 3);
    CHECK(nearly(measuredDailyAh(l), 31.0f));
  }

  {
    LearnedState l;
    accumulateConsumption(l, 0.0f, 100);
    runDay(l, 100, 60.0f);                                      // the outlier
    uint32_t d = 101;
    for (int i = 0; i < 3; i++, d++) runDay(l, d, 15.0f);
    for (int i = 0; i < 20; i++, d++) runDay(l, d, 0.24f);      // parked in between
    CHECK(nearly(measuredDailyAh(l), 60.0f));                   // still remembered
    for (int i = 0; i < DAY_HISTORY_LEN - 3; i++, d++) runDay(l, d, 15.0f);
    CHECK(l.dayCount == DAY_HISTORY_LEN);
    CHECK(nearly(measuredDailyAh(l), 15.0f));                   // overwritten
  }

  // One day, not one per skipped day.
  {
    LearnedState l;
    accumulateConsumption(l, 0.0f, 100);
    runDay(l, 100, 25.0f);
    CHECK(l.dayCount == 1);
    for (int h = 0; h < 24; h++) accumulateConsumption(l, -0.5f, 101);
    CHECK(accumulateConsumption(l, 0.0f, 201));                // clock jumps 100 days
    CHECK(l.dayCount == 2);
    CHECK(nearly(measuredDailyAh(l), 25.0f));
  }

  // Measurement, start value, fallback
  {
    LearnedState l;
    accumulateConsumption(l, 0.0f, 100);
    runDay(l, 100, 14.0f);
    Settings s;
    CHECK(nearly(effectiveDailyAh(s, l), 14.0f));
    s.manualDailyAh = 18.0f;
    CHECK(dailySourceOf(s, l) == DailySource::Measured);
    CHECK(nearly(effectiveDailyAh(s, l), 14.0f));

    LearnedState none;
    CHECK(dailySourceOf(s, none) == DailySource::Manual);
    CHECK(nearly(effectiveDailyAh(s, none), 18.0f));

    l.dayAh = 9.0f;                                            // today lighter: no effect
    CHECK(nearly(effectiveDailyAh(s, l), 14.0f));
    l.dayAh = 21.0f;                                           // heavier: counts at once
    CHECK(nearly(effectiveDailyAh(s, l), 21.0f));
    CHECK(dailySourceOf(s, l) == DailySource::Measured);
  }

  // Clamped, not wrapped.
  {
    LearnedState l;
    accumulateConsumption(l, 0.0f, 100);
    runDay(l, 100, 400.0f);
    CHECK(l.dayHistory[0] == 255);
  }

  // Switched off every evening: recorded at the next start.
  {
    Device d;
    for (uint32_t day = 100; day < 108; day++) {
      for (int i = 0; i < 40; i++) d.tick(day, 0.5f);
      d.restart();
    }
    CHECK(d.l.dayCount == 7);
    for (int i = 0; i < 7; i++) CHECK(d.l.dayHistory[i] == 20);
    d.tick(108, 0.0f);
    d.restart();
    d.tick(108, 0.0f);
    CHECK(d.l.dayCount == 7 && d.l.dayWrite == 1);
  }

  for (int planned = 0; planned < 2; planned++) {
    Device d;
    d.tick(200, 0.0f);
    d.flash = d.l;
    for (int i = 0; i < 30; i++) d.tick(200, 0.5f);
    if (planned) d.tick(200, 0.4f, true);
    d.restart();
    for (int i = 0; i < 10; i++) d.tick(200, 0.5f);
    d.tick(201, 0.0f);
    CHECK(d.l.dayCount == 1 && d.l.dayHistory[0] == 20);
  }

  {
    Device d;
    d.tick(300, 0.0f);
    for (int i = 0; i < 40; i++) d.tick(300, 0.25f);
    CHECK(d.writes == 10);
    d.tick(300, 0.0f, true);
    CHECK(d.writes == 10);
  }

  TEST_MAIN_END();
}
