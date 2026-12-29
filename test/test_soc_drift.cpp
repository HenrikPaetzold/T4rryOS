#include "../t4rryos/src/logic/SocDrift.cpp"

#include "test_framework.h"

namespace {

bool near(float a, float b, float tol) {
  float d = a - b;
  if (d < 0.0f) d = -d;
  return d <= tol;
}

const uint32_t DAY_MS = 86400UL * 1000UL;

void runInterval(DriftInterval& iv, float days, float chargedAh, float truePerDay,
                 float trueLoss) {
  // Both ends full: out = in * (1 - loss) - drift * days
  float out = chargedAh * (1.0f - trueLoss) - truePerDay * days;
  driftTick(iv, chargedAh, 0);
  driftTick(iv, -out, (uint32_t)(days * DAY_MS));
}

}

int main() {
  // Priors: 3 %/month, 1 % charge loss
  {
    LearnedState l;
    DriftModel m = driftModel(l);
    CHECK(near(ahPerDayToPercentPerMonth(m.ahPerDay), 3.0f, 0.01f));
    CHECK(near(m.chargeLoss, 0.01f, 0.0001f));
  }

  {
    DriftInterval iv;
    driftTick(iv, 5.0f, DAY_MS);
    CHECK(iv.netAh == 0.0 && iv.seconds == 0.0);
    LearnedState l;
    DriftSample s;
    CHECK(driftAtSync(iv, l, s) == DriftClose::Opened);
    CHECK(iv.open && l.driftCount == 0);
  }

  // The interval runs on across the sync.
  {
    LearnedState l;
    DriftSample s;
    DriftInterval iv;
    driftAtSync(iv, l, s);
    runInterval(iv, 3.0f, 20.0f, 0.1f, 0.01f);
    CHECK(driftAtSync(iv, l, s) == DriftClose::TooShort);
    CHECK(l.driftCount == 0 && near((float)iv.seconds, 3.0f * 86400.0f, 1.0f));
    runInterval(iv, 5.0f, 20.0f, 0.1f, 0.01f);
    CHECK(driftAtSync(iv, l, s) == DriftClose::Stored);
    CHECK(l.driftCount == 1 && s.hours == 192);
    CHECK(s.netCah == 120);          // 40 Ah * 0.01 + 8 d * 0.1 Ah
    CHECK(s.chargedDah == 400);
    CHECK(iv.open && iv.netAh == 0.0);
  }

  // Both terms recovered.
  {
    LearnedState l;
    DriftSample s;
    DriftInterval iv;
    driftAtSync(iv, l, s);
    const float perDay = 0.05f;      // 1.5 %/month
    const float loss = 0.004f;
    float days[]    = {30, 10, 30, 14, 28, 9};
    float charged[] = {3, 300, 5, 450, 10, 280};
    for (int i = 0; i < 6; i++) {
      runInterval(iv, days[i], charged[i], perDay, loss);
      CHECK(driftAtSync(iv, l, s) == DriftClose::Stored);
    }
    DriftModel m = driftModel(l);
    CHECK(near(m.ahPerDay, perDay, 0.01f));
    CHECK(near(m.chargeLoss, loss, 0.001f));
    CHECK(m.ahPerDaySpread < 0.03f);
  }

  // One parked month outweighs the prior.
  {
    LearnedState l;
    DriftSample s;
    DriftInterval iv;
    driftAtSync(iv, l, s);
    runInterval(iv, 30.0f, 2.0f, 0.2f, 0.01f);   // 6 %/month
    driftAtSync(iv, l, s);
    DriftModel m = driftModel(l);
    float pct = ahPerDayToPercentPerMonth(m.ahPerDay);
    CHECK(pct > 5.0f && pct < 6.0f);
  }

  // A pack does not charge itself.
  {
    LearnedState l;
    l.driftCount = 3;
    for (int i = 0; i < 3; i++) l.drift[i] = {720, -2000, 50};   // 30 d, -20 Ah
    DriftModel m = driftModel(l);
    CHECK(m.ahPerDay == 0.0f);
  }

  {
    LearnedState l;
    DriftSample s;
    DriftInterval iv;
    driftAtSync(iv, l, s);
    driftTick(iv, 7000.0f, 30 * DAY_MS);
    CHECK(driftAtSync(iv, l, s) == DriftClose::Unusable);
    CHECK(l.driftCount == 0 && iv.open && iv.chargedAh == 0.0);
  }

  {
    LearnedState l;
    DriftSample s;
    DriftInterval iv;
    driftAtSync(iv, l, s);
    for (int i = 0; i < DRIFT_SAMPLES + 3; i++) {
      runInterval(iv, 10.0f, 10.0f, 0.1f, 0.01f);
      driftAtSync(iv, l, s);
    }
    CHECK(l.driftCount == DRIFT_SAMPLES && l.driftWrite == 3);
    l.driftCount = 200;
    l.driftWrite = 200;
    DriftModel m = driftModel(l);
    CHECK(near(m.ahPerDay, 0.1f, 0.01f));
    CHECK(driftAtSync(iv, l, s) == DriftClose::TooShort);
  }

  TEST_MAIN_END();
}
