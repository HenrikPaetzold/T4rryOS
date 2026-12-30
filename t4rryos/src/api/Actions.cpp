#include "Actions.h"

#include <FreeRTOS.h>
#include <queue.h>

#include "../Config.h"
#include "../IpcTypes.h"
#include "../logic/Notices.h"
#include "../logic/PendingSettings.h"
#include "../logic/Pin.h"
#include "../logic/TripPlan.h"
#include "../logic/WifiPassword.h"
#include "../tasks/DiagLog.h"
#include "Status.h"

namespace {

const ActionResult OK = {200, nullptr};
const ActionResult BAD_REQUEST = {400, "bad request"};
const ActionResult BUSY = {503, "busy"};
const ActionResult NOT_LOADED = {503, "settings not loaded"};

const TickType_t ENQUEUE_WAIT = pdMS_TO_TICKS(1000);

ActionResult enqueue(QueueHandle_t q, const void* item) {
  return xQueueSend(q, item, ENQUEUE_WAIT) == pdTRUE ? OK : BUSY;
}

PendingSettings pending;

template <typename F>
ActionResult updateSettings(F mutate) {
  SettingsState cfg = {};
  if (xQueuePeek(settingsStateQueue, &cfg, 0) != pdTRUE) return NOT_LOADED;
  if (xSemaphoreTake(settingsLock, ENQUEUE_WAIT) != pdTRUE) return BUSY;
  SettingsUpdate up;
  up.settings = pending.base(cfg.settings, cfg.appliedSeq);
  ActionResult r = BAD_REQUEST;
  if (mutate(up.settings)) {
    clampSettings(up.settings);
    PendingSettings next = pending;
    up.seq = next.push(up.settings);
    r = enqueue(settingsUpdateQueue, &up);
    if (r.code == 200) pending = next;
  }
  xSemaphoreGive(settingsLock);
  return r;
}

bool readClock(ClockState& clk) {
  return xQueuePeek(clockQueue, &clk, 0) == pdTRUE && clk.valid;
}

// BatteryTask holds the facts; until its next tick the status shows them already answered.
void answerFacts(const Notice& n) {
  NoticeFacts f = noticeFacts(ClockState());
  Settings unused;
  n.answer(unused, f);
  xQueueOverwrite(noticeFactsQueue, &f);
  uint8_t row = (uint8_t)(&n - NOTICES);
  xQueueSend(noticeAnswerQueue, &row, 0);
}

}

ActionResult actStartTrip(long days) {
  if (days < 0 || days > TRIP_MAX_DAYS) return BAD_REQUEST;
  ClockState clk = {};
  bool haveClock = readClock(clk);
  ActionResult r = updateSettings([&](Settings& s) {
    s.tripDays = (int)days;
    s.tripEndUnix = (days > 0 && haveClock) ? clk.unixTime + days * SECONDS_PER_DAY : 0;
    return true;
  });
  if (r.ok()) answerFacts(*noticeByName("poweredOn"));
  return r;
}

ActionResult actEndTrip() {
  ClockState clk = {};
  bool haveClock = readClock(clk);
  return updateSettings([&](Settings& s) {
    s.tripEndUnix = s.tripDays > 0 && haveClock ? clk.unixTime : 0;
    s.tripDays = 0;
    return true;
  });
}

ActionResult actMoveTripEnd(uint32_t end) {
  ClockState clk = {};
  if (!readClock(clk)) return BAD_REQUEST;
  if (end <= clk.unixTime || end > clk.unixTime + TRIP_MAX_DAYS * SECONDS_PER_DAY) return BAD_REQUEST;
  ActionResult r = updateSettings([&](Settings& s) {
    s.tripEndUnix = end;
    if (s.tripDays <= 0) s.tripDays = 1;              // marks the trip as running
    s.tripDays = tripDaysRemaining(s, clk.unixTime);  // used if the clock is lost
    return true;
  });
  if (r.ok()) answerFacts(*noticeByName("poweredOn"));
  return r;
}

ActionResult actAnswerNotice(const char* name) {
  const Notice* n = noticeByName(name);
  if (!n) return BAD_REQUEST;
  ClockState clk = {};
  if (!readClock(clk)) return BUSY;
  NoticeFacts facts = noticeFacts(clk);
  ActionResult r = updateSettings([&](Settings& s) {
    NoticeFacts f = facts;
    if (noticeStanding(*n, s, f)) n->answer(s, f);
    return true;
  });
  if (r.ok()) answerFacts(*n);
  return r;
}

ActionResult actApplySettings(const SettingsPatch& p) {
  return updateSettings([&](Settings& s) {
    for (int i = 0; i < SETTING_COUNT; i++) {
      if (p.has[i]) s.*SETTING_SPECS[i].field = p.value[i];
    }
    if (p.hasQuiet) {
      s.features.quiet = p.quietOn;
      s.features.quietFromHour = p.quietFromHour;
      s.features.quietToHour = p.quietToHour;
    }
    return true;
  });
}

ActionResult actSetPin(const char* pin) {
  if (!pinWellFormed(pin)) return {400, "bad pin"};
  return updateSettings([&](Settings& s) {
    strncpy(s.pin, pin, PIN_MAX_LEN);
    s.pin[PIN_MAX_LEN] = '\0';
    return true;
  });
}

ActionResult actClearPin() {
  return updateSettings([](Settings& s) {
    s.pin[0] = '\0';
    return true;
  });
}

ActionResult actSetWifiPassword(const char* pass) {
  if (!wifiPasswordWellFormed(pass)) return {400, "bad wifi password"};
  WifiUpdate u = {};
  strncpy(u.pass, pass, WIFI_PASS_MAX_LEN);
  return enqueue(wifiUpdateQueue, &u);
}

ActionResult actDefaultWifiPassword() {
  WifiUpdate u = {};
  return enqueue(wifiUpdateQueue, &u);
}

ActionResult actForceFull() {
  return updateSettings([](Settings& s) {
    s.forceFullUntilSync = true;
    return true;
  });
}

ActionResult actCheckedSync() {
  if (!SHUNT_INSTALLED) return {409, "no shunt fitted"};
  BatteryState bat = {};
  if (xQueuePeek(batteryStateQueue, &bat, 0) != pdTRUE ||
      isnan(bat.busVoltage) || isnan(bat.current)) {
    return {409, "no reading"};
  }
  if (fabsf(bat.current) >= TAIL_CURRENT_A) return {409, "not resting"};
  if (bat.busVoltage < SYNC_MIN_VOLTAGE_V) return {409, "not full"};
  return actCommissioningSync();
}

ActionResult actCommissioningSync() {
  SocOverride o;
  o.socPercent = SOC_FULL_PERCENT;
  o.markSynced = true;
  return enqueue(socOverrideQueue, &o);
}

ActionResult actSetSoc(float percent) {
  if (isnan(percent) || percent < 0.0f || percent > SOC_FULL_PERCENT) return {400, "out of range"};
  SocOverride o;
  o.socPercent = percent;
  o.markSynced = false;
  return enqueue(socOverrideQueue, &o);
}

ActionResult actStartClear(bool wipe, ClearWait& w) {
  LogClearResult r = {0, false};
  xQueuePeek(logClearResultQueue, &r, 0);
  w.doneBefore = r.done;
  w.sinceMs = millis();
  LogCmd c = wipe ? LogCmd::Wipe : LogCmd::Clear;
  return enqueue(logCmdQueue, &c);
}

ClearPoll actClearPolled(const ClearWait& w) {
  LogClearResult r = {0, false};
  xQueuePeek(logClearResultQueue, &r, 0);
  return clearPoll(w, r.done, r.ok, millis(), LOG_CLEAR_TIMEOUT_MS);
}

ActionResult actSetTime(uint32_t unixTime) {
  ClockSet s;
  s.unixTime = unixTime;
  return enqueue(clockSetQueue, &s);
}

ActionResult actForgetLearned() {
  Diag::note(DiagCode::LearnedForgotten);
  bool reset = true;
  xQueueOverwrite(learnedResetQueue, &reset);
  return OK;
}

ActionResult actPortal(bool up) {
  return enqueue(portalCmdQueue, &up);
}

ActionResult actChime(Chime c) {
  if ((uint8_t)c >= (uint8_t)Chime::Count) return BAD_REQUEST;
  ChirpRequest r = {c, true, false};
  return enqueue(chirpQueue, &r);
}

ActionResult actAckFirmwareAlarm() {
  LogCmd c = LogCmd::AckFirmwareAlarm;
  return enqueue(logCmdQueue, &c);
}

ActionResult actSetTimeZone(long offsetMin, bool euDst) {
  if (offsetMin % 15 != 0 || offsetMin < -720 || offsetMin > 840) return {400, "out of range"};
  return updateSettings([&](Settings& s) {
    s.tzQuarterHours = (int8_t)(offsetMin / 15);
    s.tzRule = euDst ? TZ_RULE_EU : TZ_RULE_NONE;
    return true;
  });
}

ActionResult actFeatureSwitch(Feature f, bool on) {
  const char* why = nullptr;
  ActionResult r = updateSettings([&](Settings& s) {
    why = featureSwitch(s.features, f, on);
    return why == nullptr;
  });
  if (why) return {409, why};
  return r;
}

ActionResult actFeatureValue(Feature f, const char* key, float value) {
  const char* why = nullptr;
  ActionResult r = updateSettings([&](Settings& s) {
    why = featureValue(s.features, f, key, value);
    return why == nullptr;
  });
  if (why) return {400, why};
  return r;
}

ActionResult actMute(Feature f, bool untilBoot, uint32_t minutes) {
  if ((uint8_t)f >= FEATURE_MUTABLE_COUNT) return {400, "only chimes, acks, bypass, faults and critical mute"};
  if (!untilBoot && (minutes < 1 || minutes > MUTE_MAX_MIN)) return {400, "minutes out of range (1-1440)"};
  MuteCmd c = {f, false, untilBoot, minutes};
  return enqueue(muteCmdQueue, &c);
}

ActionResult actUnmute(Feature f) {
  if (f != Feature::Count && (uint8_t)f >= FEATURE_MUTABLE_COUNT) return {400, "not a mutable feature"};
  MuteCmd c = {f, true, false, 0};
  return enqueue(muteCmdQueue, &c);
}

ActionResult actSaveCharge() {
  bool kept;
  return actHandoff(kept);
}

ActionResult actHandoff(bool& kept) {
  HandoffResult r;
  xQueueReceive(handoffDoneQueue, &r, 0);        // a stale answer
  bool want = true;
  xQueueOverwrite(handoffQueue, &want);
  if (xQueueReceive(handoffDoneQueue, &r, pdMS_TO_TICKS(15000)) != pdTRUE) {
    Diag::note(DiagCode::HandoffFailed, 1);
    return {504, "the counter was not saved in time"};
  }
  if (!r.ok) {
    Diag::note(DiagCode::HandoffFailed, 2);
    return {503, "the counter could not be saved"};
  }
  kept = r.kept;
  return OK;
}
