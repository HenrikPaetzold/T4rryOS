#include "../t4rryos/src/logic/SocLogic.cpp"

#include "test_framework.h"

namespace {

SocParams makeParams() {
  SocParams p;
  p.capacityAh = 100.0f;
  p.chargedVoltage = 13.9f;
  p.tailCurrentA = 3.0f;
  p.chargeEfficiency = 0.99f;
  p.restCurrentA = 0.5f;
  p.chargedDetectMs = 3000;
  p.restForOcvMs = 5000;
  return p;
}

// As restored from /soc.bin
SocState restored(float remainingAh, bool synced) {
  SocState s;
  s.remainingAh = remainingAh;
  s.initialized = true;
  s.synced = synced;
  s.estimateStale = !synced;
  return s;
}

SocSample makeSample(float voltage, float current, float chargeDeltaAh, uint32_t nowMs) {
  SocSample s;
  s.valid = true;
  s.voltage = voltage;
  s.current = current;
  s.chargeDeltaAh = chargeDeltaAh;
  s.nowMs = nowMs;
  return s;
}

bool nearly(float a, float b) {
  float diff = a - b;
  if (diff < 0.0f) diff = -diff;
  return diff < 0.01f;
}

const unsigned long kDetectMs = 3000;
const unsigned long kRestMs = 5000;

}

int main() {
  const SocParams p = makeParams();

  // Both directions.
  {
    SocState s = restored(50.0f, false);
    SocResult r = updateSoc(s, makeSample(13.2f, 20.0f, 10.0f, 1000), p);
    CHECK(nearly(r.remainingAh, 59.9f));  // 10 Ah * 0.99
    CHECK(nearly(r.socPercent, 59.9f));

    r = updateSoc(s, makeSample(13.2f, -20.0f, -10.0f, 2000), p);
    CHECK(nearly(r.remainingAh, 49.9f));  // no loss on discharge
  }

  // 8640 ticks of 10 s at 0.1 Ah/day: a float counter would round many away.
  {
    SocState s = restored(50.0f, true);
    SocSample sample = makeSample(13.2f, -0.02f, 0.0f, 0);
    sample.unseenAh = 0.1f / 8640.0f;
    SocResult r;
    for (int i = 0; i < 8640; i++) {
      sample.nowMs = (uint32_t)i * 10000UL;
      r = updateSoc(s, sample, p);
    }
    CHECK(s.remainingAh > 49.8999 && s.remainingAh < 49.9001);
  }

  // Clamped at 0 and capacityAh.
  {
    SocState s = restored(95.0f, false);
    SocResult r = updateSoc(s, makeSample(13.2f, 20.0f, 10.0f, 1000), p);
    CHECK(nearly(r.remainingAh, 100.0f));
    CHECK(nearly(r.socPercent, 100.0f));

    s = restored(5.0f, false);
    r = updateSoc(s, makeSample(13.2f, -20.0f, -10.0f, 1000), p);
    CHECK(nearly(r.remainingAh, 0.0f));
    CHECK(nearly(r.socPercent, 0.0f));
  }

  // Charging only
  {
    SocState charge = restored(50.0f, false);
    SocState discharge = restored(50.0f, false);
    updateSoc(charge, makeSample(13.2f, 20.0f, 4.0f, 1000), p);
    updateSoc(discharge, makeSample(13.2f, -20.0f, -4.0f, 1000), p);
    CHECK(nearly(charge.remainingAh, 53.96f));
    CHECK(nearly(discharge.remainingAh, 46.0f));
  }

  // Full sync only after chargedDetectMs.
  {
    SocState s = restored(80.0f, false);
    SocResult r = updateSoc(s, makeSample(14.0f, 2.0f, 0.0f, 1000), p);
    CHECK(!r.synced);
    CHECK(!r.justSynced);

    r = updateSoc(s, makeSample(14.0f, 2.0f, 0.0f, 1000 + kDetectMs - 1), p);
    CHECK(!r.synced);

    r = updateSoc(s, makeSample(14.0f, 2.0f, 0.0f, 1000 + kDetectMs), p);
    CHECK(r.synced);
    CHECK(r.justSynced);
    CHECK(!r.estimateStale);
    CHECK(nearly(r.remainingAh, 100.0f));
  }

  {
    SocState s = restored(80.0f, false);
    updateSoc(s, makeSample(14.0f, 2.0f, 0.0f, 1000), p);
    updateSoc(s, makeSample(14.0f, 20.0f, 0.0f, 2000), p);
    CHECK(s.chargedSince == 0);

    SocResult r = updateSoc(s, makeSample(14.0f, 2.0f, 0.0f, 3000), p);
    CHECK(!r.synced);

    r = updateSoc(s, makeSample(14.0f, 2.0f, 0.0f, 3000 + kDetectMs - 1), p);
    CHECK(!r.synced);

    r = updateSoc(s, makeSample(14.0f, 2.0f, 0.0f, 3000 + kDetectMs), p);
    CHECK(r.synced);
  }

  // Never below chargedVoltage.
  {
    SocState s = restored(80.0f, false);
    updateSoc(s, makeSample(13.5f, 2.0f, 0.0f, 1000), p);
    SocResult r = updateSoc(s, makeSample(13.5f, 2.0f, 0.0f, 1000 + 10 * kDetectMs), p);
    CHECK(!r.synced);
    CHECK(nearly(r.remainingAh, 80.0f));
  }

  {
    SocState s = restored(80.0f, false);
    updateSoc(s, makeSample(14.0f, 2.0f, 0.0f, 1000), p);
    CHECK(s.chargedSince == 1000);

    SocSample bad;
    bad.valid = false;
    bad.chargeDeltaAh = 25.0f;  // must be ignored
    bad.nowMs = 2000;

    SocResult r = updateSoc(s, bad, p);
    CHECK(nearly(r.remainingAh, 80.0f));
    CHECK(r.estimateStale);
    CHECK(s.chargedSince == 0);
    CHECK(s.restingSince == 0);
  }

  {
    SocState s = restored(80.0f, false);
    updateSoc(s, makeSample(13.0f, 0.1f, 0.0f, 1000), p);
    SocResult r = updateSoc(s, makeSample(13.0f, 0.1f, 0.0f, 1000 + kRestMs - 1), p);
    CHECK(nearly(r.remainingAh, 80.0f));

    r = updateSoc(s, makeSample(13.0f, 0.1f, 0.0f, 1000 + kRestMs), p);
    CHECK(nearly(r.remainingAh, 20.0f));  // 13.0 V -> 20 %
    CHECK(r.estimateStale);

    SocState busy = restored(80.0f, false);
    updateSoc(busy, makeSample(13.0f, 2.0f, 0.0f, 1000), p);
    r = updateSoc(busy, makeSample(13.0f, 2.0f, 0.0f, 1000 + 10 * kRestMs), p);
    CHECK(nearly(r.remainingAh, 80.0f));
  }

  {
    SocState s = restored(100.0f, true);
    updateSoc(s, makeSample(13.0f, 0.1f, 0.0f, 1000), p);
    SocResult r = updateSoc(s, makeSample(13.0f, 0.1f, 0.0f, 1000 + 10 * kRestMs), p);
    CHECK(nearly(r.remainingAh, 100.0f));
    CHECK(r.synced);
  }

  // The first delta is dropped.
  {
    SocState s;
    CHECK(!s.initialized);
    SocResult r = updateSoc(s, makeSample(13.1f, -1.0f, 50.0f, 1000), p);
    CHECK(s.initialized);
    CHECK(nearly(r.remainingAh, 40.0f));  // 13.1 V -> 40 %
    CHECK(r.estimateStale);
    CHECK(!r.synced);
  }

  // As after a power cut
  {
    SocState s = restored(100.0f, true);
    s.estimateStale = true;
    updateSoc(s, makeSample(13.0f, 0.1f, 0.0f, 1000), p);
    SocResult r = updateSoc(s, makeSample(13.0f, 0.1f, 0.0f, 1000 + kRestMs), p);
    CHECK(nearly(r.remainingAh, 20.0f));
    CHECK(r.estimateStale);
  }

  // Not inside the flat band.
  {
    SocState s = restored(60.0f, true);
    s.estimateStale = true;
    updateSoc(s, makeSample(13.2f, 0.1f, 0.0f, 1000), p);
    SocResult r = updateSoc(s, makeSample(13.2f, 0.1f, 0.0f, 1000 + kRestMs), p);
    CHECK(nearly(r.remainingAh, 60.0f));
    CHECK(r.estimateStale);
  }

  {
    SocState s = restored(60.0f, true);
    s.estimateStale = true;
    updateSoc(s, makeSample(12.9f, 0.1f, 0.0f, 1000), p);
    SocResult r = updateSoc(s, makeSample(12.9f, 0.1f, 0.0f, 1000 + kRestMs), p);
    CHECK(r.ocvReinit && !r.ocvChecked);
    CHECK(nearly(r.beforePercent, 60.0f) && nearly(r.ocvPercent, 15.0f));

    SocState t = restored(80.0f, true);
    updateSoc(t, makeSample(13.5f, 0.1f, 0.0f, 1000), p);
    r = updateSoc(t, makeSample(13.5f, 0.1f, 0.0f, 1000 + kRestMs), p);
    CHECK(r.ocvChecked && !r.ocvReinit);

    SocState u = restored(99.0f, true);
    r = updateSoc(u, makeSample(13.5f, 5.0f, 2.0f, 1000), p);
    CHECK(nearly(r.clampedAh, 2.0f * 0.99f - 1.0f));
    r = updateSoc(u, makeSample(13.0f, -5.0f, -1.0f, 2000), p);
    CHECK(nearly(r.clampedAh, 0.0f));
  }

  {
    CHECK(nearly(socFromRestingVoltage(9.0f), 0.0f));
    CHECK(nearly(socFromRestingVoltage(10.0f), 0.0f));
    CHECK(nearly(socFromRestingVoltage(13.6f), 100.0f));
    CHECK(nearly(socFromRestingVoltage(14.4f), 100.0f));
    CHECK(nearly(socFromRestingVoltage(13.0f), 20.0f));
    CHECK(nearly(socFromRestingVoltage(13.05f), 30.0f));
  }

  // No check inside the flat band
  {
    SocState s = restored(80.0f, true);
    updateSoc(s, makeSample(13.2f, 0.1f, 0.0f, 1000), p);
    SocResult r = updateSoc(s, makeSample(13.2f, 0.1f, 0.0f, 1000 + kRestMs), p);
    CHECK(!r.implausible);
    CHECK(!r.estimateStale);
  }

  // Counter 80 %, resting voltage 10 %: distrusted, not corrected
  {
    SocState s = restored(80.0f, true);
    updateSoc(s, makeSample(12.8f, 0.1f, 0.0f, 1000), p);
    SocResult r = updateSoc(s, makeSample(12.8f, 0.1f, 0.0f, 1000 + kRestMs), p);
    CHECK(r.implausible);
    CHECK(r.estimateStale);       // stops the capping
    CHECK(nearly(r.remainingAh, 80.0f));
  }

  {
    SocState s = restored(25.0f, true);
    updateSoc(s, makeSample(13.0f, 0.1f, 0.0f, 1000), p);
    SocResult r = updateSoc(s, makeSample(13.0f, 0.1f, 0.0f, 1000 + kRestMs), p);
    CHECK(!r.implausible);
  }

  {
    SocState s = restored(80.0f, true);
    s.implausible = true;
    s.estimateStale = true;
    updateSoc(s, makeSample(14.0f, 2.0f, 0.0f, 1000), p);
    SocResult r = updateSoc(s, makeSample(14.0f, 2.0f, 0.0f, 1000 + kDetectMs), p);
    CHECK(r.synced);
    CHECK(!r.implausible);
    CHECK(!r.estimateStale);
  }

  // Once per charge session
  {
    SocState st;
    SocParams p = makeParams();
    // chargedSince uses 0 as "not set".
    SocSample s = makeSample(13.95f, 1.0f, 0.0f, 1000);
    updateSoc(st, s, p);

    s.nowMs = 1000 + p.chargedDetectMs + 1;
    CHECK(updateSoc(st, s, p).justSynced);

    for (int i = 1; i <= 20; i++) {                 // charger stays in the window
      s.nowMs = 1000 + p.chargedDetectMs + 1 + i * 1000;
      CHECK(!updateSoc(st, s, p).justSynced);
    }

    s.current = 10.0f;                              // bulk again
    s.nowMs += 1000;
    CHECK(!updateSoc(st, s, p).justSynced);

    s.current = 1.0f;                               // and re-entered
    uint32_t base = s.nowMs + 1000;
    s.nowMs = base;
    updateSoc(st, s, p);
    s.nowMs = base + p.chargedDetectMs + 1;
    CHECK(updateSoc(st, s, p).justSynced);          // next session
  }

  {
    SocParams sp = makeParams();
    sp.saveMinDeltaPercent = 1.0f;
    sp.saveMinIntervalMs = 600000;
    SocState st;
    SocResult r = updateSoc(st, makeSample(13.2f, 0.0f, 0.0f, 1000), sp);   // OCV guess
    CHECK(st.initialized);
    CHECK(!socSaveDue(true, st, r.socPercent, -1000.0f, 1000, 0, sp));     // stored pending
    CHECK(socSaveDue(false, st, r.socPercent, -1000.0f, 1000, 0, sp));     // first save

    SocState none;                                                          // nothing to save
    CHECK(!socSaveDue(false, none, 50.0f, -1000.0f, 1000, 0, sp));

    CHECK(!socSaveDue(false, st, 50.5f, 50.0f, 700000, 1000, sp));         // under 1 %
    CHECK(!socSaveDue(false, st, 52.0f, 50.0f, 500000, 1000, sp));         // too soon
    CHECK(socSaveDue(false, st, 52.0f, 50.0f, 601000, 1000, sp));
  }

  {
    SocParams sp = makeParams();
    sp.saveMinDeltaPercent = 1.0f;
    sp.saveMinIntervalMs = 600000;
    SocState st;
    st.initialized = true;
    st.remainingAh = sp.capacityAh;
    updateSoc(st, makeSample(14.0f, 1.0f, 0.0f, 1000), sp);
    CHECK(!socSaveDue(false, st, 100.0f, 100.0f, 1000, 500, sp));
    uint32_t t = 1000 + sp.chargedDetectMs;
    CHECK(updateSoc(st, makeSample(14.0f, 1.0f, 0.0f, t), sp).justSynced);
    CHECK(socSaveDue(false, st, 100.0f, 100.0f, t, 500, sp));
    CHECK(!socSaveDue(true, st, 100.0f, 100.0f, t, 500, sp));              // stored pending
  }

  {
    SocState st;
    CHECK(updateSoc(st, makeSample(13.2f, -5.0f, 0.0f, 1000), p).unknown);   // under load
    SocResult r = updateSoc(st, makeSample(13.2f, 0.0f, 0.0f, 2000), p);
    r = updateSoc(st, makeSample(13.2f, 0.0f, 0.0f, 2000 + kRestMs + 1), p);
    CHECK(r.unknown);                                                         // flat band
    r = updateSoc(st, makeSample(12.9f, 0.0f, 0.0f, 2000 + 2 * kRestMs + 2), p);
    CHECK(!r.unknown && r.estimateStale);                                     // below it

    SocState full;
    updateSoc(full, makeSample(13.95f, 2.0f, 0.0f, 1000), p);
    r = updateSoc(full, makeSample(13.95f, 2.0f, 0.0f, 1000 + kDetectMs + 1), p);
    CHECK(r.justSynced && !r.unknown);

    SocState kept = restored(50.0f, false);                                   // from flash
    CHECK(!updateSoc(kept, makeSample(13.2f, -5.0f, -0.1f, 1000), p).unknown);
  }

  TEST_MAIN_END();
}
