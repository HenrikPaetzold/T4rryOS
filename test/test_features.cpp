#include "../t4rryos/src/logic/ChimePattern.cpp"
#include "../t4rryos/src/logic/FieldWriter.cpp"
#include "../t4rryos/src/logic/Features.cpp"

#include <cstring>
#include <string>

#include "test_framework.h"

namespace {

void toString(void* ctx, const char* text) { *static_cast<std::string*>(ctx) += text; }

bool allowed(Chime c, const Features& f, const MuteState& m, uint32_t now = 0, int hour = -1) {
  return chimeAllowed(c, f, m, now, hour);
}

}

int main() {
  const uint32_t MIN = 60000UL;

  {
    Features f;
    MuteState m;
    for (uint8_t i = 0; i < (uint8_t)Chime::Count; i++) CHECK(allowed((Chime)i, f, m));
    CHECK(f.bypassIntervalMin == 15 && f.faultIntervalMin == 60);
    CHECK(f.criticalIntervalS == 30 && f.criticalLateMin == 5 && f.criticalUrgentRepeats == 10);
    CHECK(f.portalTimeoutMin == 5 && !f.quiet && f.portalIgnition == PORTAL_IGNITION_ON);
  }

  CHECK(featureOfChime(Chime::BypassSafe) == Feature::Bypass);
  CHECK(featureOfChime(Chime::FaultStanding) == Feature::Faults);
  CHECK(featureOfChime(Chime::BypassCritical) == Feature::Critical);
  CHECK(featureOfChime(Chime::Accepted) == Feature::Acks);
  CHECK(featureOfChime(Chime::Hello) == Feature::Acks);

  {
    Features f;
    MuteState m;
    CHECK(featureSwitch(f, Feature::Bypass, false) == nullptr);
    CHECK(!allowed(Chime::BypassSafe, f, m));
    CHECK(allowed(Chime::FaultStanding, f, m));
    CHECK(featureSwitch(f, Feature::Chimes, false) == nullptr);
    CHECK(!allowed(Chime::Accepted, f, m));
    CHECK(!allowed(Chime::FaultStanding, f, m));
    CHECK(allowed(Chime::BypassCritical, f, m));
  }

  // Critical has no stored off.
  {
    Features f;
    CHECK(featureSwitch(f, Feature::Critical, false) != nullptr);
    CHECK(featureSwitch(f, Feature::Critical, true) == nullptr);
    CHECK(featureSwitch(f, Feature::Portal, true) == nullptr && f.portalIgnition == PORTAL_IGNITION_ON);
    CHECK(featureSwitch(f, Feature::Portal, false) == nullptr && f.portalIgnition == PORTAL_IGNITION_OFF);
  }

  // Across the millis() wrap
  {
    Features f;
    MuteState m;
    muteSet(m, Feature::Critical, false, 10, 1000);
    CHECK(!allowed(Chime::BypassCritical, f, m, 1000 + 9 * MIN));
    CHECK(muteRemainingS(m.entry[(uint8_t)Feature::Critical], 1000 + 9 * MIN) == 60);
    CHECK(allowed(Chime::BypassCritical, f, m, 1000 + 10 * MIN));

    muteSet(m, Feature::Faults, false, 5, 0xFFFFFFFFUL - MIN);
    CHECK(!allowed(Chime::FaultStanding, f, m, 2 * MIN));   // wrapped, 3 min in
    CHECK(allowed(Chime::FaultStanding, f, m, 5 * MIN));

    muteSet(m, Feature::Acks, true, 0, 0);
    CHECK(!allowed(Chime::Accepted, f, m, 0xFFFFFFF0UL));   // until boot
    CHECK(muteRemainingS(m.entry[(uint8_t)Feature::Acks], 5) == 0);

    // "chimes" also mutes the critical alarm.
    MuteState all;
    muteSet(all, Feature::Chimes, false, 1, 0);
    CHECK(!allowed(Chime::BypassCritical, f, all, 30000));

    muteClear(m, Feature::Count);
    CHECK(allowed(Chime::Accepted, f, m, 5));

    // Held at a day.
    muteSet(m, Feature::Bypass, false, 100000, 0);
    CHECK(m.entry[(uint8_t)Feature::Bypass].durationMs == MUTE_MAX_MIN * MIN);
    // Not chimes: nothing to mute.
    muteSet(m, Feature::Quiet, false, 5, 0);
    CHECK(allowed(Chime::Accepted, f, m, 0));
  }

  // All but priority 1; off without a clock
  {
    CHECK(inQuietHours(22, 20, 5) && inQuietHours(3, 20, 5) && !inQuietHours(12, 20, 5));
    CHECK(inQuietHours(5, 4, 8) && !inQuietHours(8, 4, 8));
    CHECK(!inQuietHours(3, 6, 6));      // from == to: no quiet hours
    CHECK(!inQuietHours(-1, 20, 5));

    Features f;
    MuteState m;
    f.quiet = true;
    CHECK(!allowed(Chime::BypassSafe, f, m, 0, 23));
    CHECK(chimeAllowed(Chime::BypassSafe, f, m, 0, 23, true));   // the switch just thrown
    CHECK(!allowed(Chime::FaultStanding, f, m, 0, 2));
    CHECK(allowed(Chime::BypassCritical, f, m, 0, 23));
    CHECK(allowed(Chime::Accepted, f, m, 0, 23));
    CHECK(allowed(Chime::PortalUp, f, m, 0, 23));
    CHECK(!allowed(Chime::Hello, f, m, 0, 23));
    CHECK(allowed(Chime::BypassSafe, f, m, 0, -1));      // no clock
    CHECK(allowed(Chime::BypassSafe, f, m, 0, 12));
    CHECK(featureValue(f, Feature::Quiet, "acks", 0) == nullptr && f.quietAcksOff == QUIET_ACKS_OFF);
    CHECK(!allowed(Chime::Accepted, f, m, 0, 23));
    CHECK(!chimeAllowed(Chime::BypassSafe, f, m, 0, 23, true));
    CHECK(allowed(Chime::Accepted, f, m, 0, 12));
    CHECK(allowed(Chime::BypassCritical, f, m, 0, 23));
    CHECK(featureValue(f, Feature::Quiet, "acks", 2) != nullptr);
    CHECK(featureValue(f, Feature::Quiet, "acks", 1) == nullptr && f.quietAcksOff == 0);
  }

  for (uint8_t i = 0; i < (uint8_t)Chime::Count; i++) {
    Chime c = (Chime)i;
    uint8_t p = chimePriority(c);
    CHECK(p == (c == Chime::BypassCritical ? 1 : c == Chime::FirmwareAlarm ? 2
                : (c == Chime::BypassSafe || c == Chime::FaultStanding) ? 3 : 4));
  }

  {
    Features f;
    MuteState m;
    CHECK(featureOfChime(Chime::FirmwareAlarm) == Feature::Firmware);
    CHECK(featureSwitch(f, Feature::Firmware, false) != nullptr);
    CHECK(allowed(Chime::FirmwareAlarm, f, m, 0, 12));
    f.quiet = true;
    CHECK(!allowed(Chime::FirmwareAlarm, f, m, 0, 23));
    f.quiet = false;
    muteSet(m, Feature::Firmware, false, 30, 0);
    CHECK(!allowed(Chime::FirmwareAlarm, f, m, 0, 12));
  }

  {
    Features f;
    CHECK(featureValue(f, Feature::Faults, "intervalMin", 10) == nullptr && f.faultIntervalMin == 10);
    CHECK(featureValue(f, Feature::Faults, "INTERVALMIN", 11) == nullptr && f.faultIntervalMin == 11);
    CHECK(featureValue(f, Feature::Faults, "intervalMin", 0) != nullptr && f.faultIntervalMin == 11);
    CHECK(featureValue(f, Feature::Faults, "intervalMin", 2.5f) != nullptr);
    CHECK(featureValue(f, Feature::Bypass, "intervalMin", 10) == nullptr && f.bypassIntervalMin == 10);
    CHECK(featureValue(f, Feature::Critical, "intervalS", 5) != nullptr);
    CHECK(featureValue(f, Feature::Critical, "urgentRepeats", 3) == nullptr && f.criticalUrgentRepeats == 3);
    CHECK(featureValue(f, Feature::Quiet, "fromHour", 24) != nullptr);
    CHECK(featureValue(f, Feature::Quiet, "toHour", 7) == nullptr && f.quietToHour == 7);
    CHECK(featureValue(f, Feature::Portal, "timeoutMin", 30) == nullptr && f.portalTimeoutMin == 30);
    CHECK(featureValue(f, Feature::Acks, "intervalMin", 5) != nullptr);   // no timings
    CHECK(featureValue(f, Feature::Faults, "nope", 5) != nullptr);
  }

  for (uint8_t i = 0; i < (uint8_t)Feature::Count; i++) {
    Feature g;
    CHECK(featureFromName(featureName((Feature)i), g) && g == (Feature)i);
  }
  {
    Feature g;
    CHECK(featureFromName("CHIMES", g) && g == Feature::Chimes);
    CHECK(!featureFromName("beeps", g));
  }

  {
    Features f;
    MuteState m;
    muteSet(m, Feature::Bypass, false, 2, 0);
    std::string out;
    FieldWriter w(toString, &out, true);
    w.begin();
    writeFeature(w, Feature::Bypass, f, m, 30000);
    w.end();
    CHECK(out == "{\"feature\":\"bypass\",\"enabled\":true,\"muted\":true,\"mutedForS\":90,\"intervalMin\":15}");
  }
  {
    Features f;
    MuteState m;
    featureSwitch(f, Feature::Portal, true);
    std::string out;
    FieldWriter w(toString, &out, true);
    w.begin();
    writeFeature(w, Feature::Portal, f, m, 0);
    w.end();
    CHECK(out == "{\"feature\":\"portal\",\"enabled\":true,\"ignitionSense\":false,\"timeoutMin\":5}");
  }

  {
    Features f;
    f.faultIntervalMin = 0;
    f.criticalIntervalS = 60000;
    f.quietFromHour = 99;
    clampFeatures(f);
    CHECK(f.faultIntervalMin == 1 && f.criticalIntervalS == 600 && f.quietFromHour == 23);
  }

  // Former padding: only the "off" marker is off.
  for (unsigned v = 0; v < 256; v++) {
    Features f;
    f.portalIgnition = (uint8_t)v;
    clampFeatures(f);
    CHECK(f.portalIgnition == (v == PORTAL_IGNITION_OFF ? PORTAL_IGNITION_OFF : PORTAL_IGNITION_ON));
  }
  for (uint8_t garbage : {0x00, 0x01, 0xA5, 0xFF}) CHECK(PORTAL_IGNITION_OFF != garbage);

  TEST_MAIN_END();
}
