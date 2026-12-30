#pragma once

#include <Arduino.h>

#include "../logic/ChimePattern.h"
#include "../logic/ClearGate.h"
#include "../logic/Features.h"
#include "../Settings.h"

// The caller checks access. Codes are HTTP-style.

struct ActionResult {
  int code;
  const char* error;     // nullptr when ok
  bool ok() const { return code == 200; }
};

ActionResult actStartTrip(long days);            // 0 ends the trip, without a notice
ActionResult actEndTrip();                       // with the notice tripEnded
ActionResult actMoveTripEnd(uint32_t endUnix);   // needs a valid clock
ActionResult actAnswerNotice(const char* name);  // ok when it stands no more

struct SettingsPatch {
  bool has[SETTING_COUNT] = {};
  float value[SETTING_COUNT] = {};
  bool hasQuiet = false;       bool quietOn = false;
  uint8_t quietFromHour = 0;   uint8_t quietToHour = 0;
};
ActionResult actApplySettings(const SettingsPatch& p);

ActionResult actSetPin(const char* pin);
ActionResult actClearPin();
// From the next portal start.
ActionResult actSetWifiPassword(const char* pass);
ActionResult actDefaultWifiPassword();
ActionResult actForceFull();
// Refused unless the pack rests full.
ActionResult actCheckedSync();
ActionResult actCommissioningSync();
ActionResult actSetSoc(float percent);           // estimated, not synced
// A wipe keeps the RTC time and the INA228 register.
ActionResult actStartClear(bool wipe, ClearWait& w);
ClearPoll actClearPolled(const ClearWait& w);
ActionResult actSetTime(uint32_t unixTime);
ActionResult actAckFirmwareAlarm();
// Winter offset in minutes.
ActionResult actSetTimeZone(long offsetMin, bool euDst);
ActionResult actForgetLearned();
ActionResult actPortal(bool up);
ActionResult actChime(Chime c);                  // plays even when muted

ActionResult actFeatureSwitch(Feature f, bool on);
ActionResult actFeatureValue(Feature f, const char* key, float value);
ActionResult actMute(Feature f, bool untilBoot, uint32_t minutes);
ActionResult actUnmute(Feature f);               // Feature::Count: all

// kept = false: nothing to keep
ActionResult actHandoff(bool& kept);
ActionResult actSaveCharge();                    // before the user switches the device off
