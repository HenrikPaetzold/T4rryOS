#include <Arduino.h>
#include <Wire.h>
#include <INA228.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>

#include "../Config.h"
#include "../IpcTypes.h"
#include "DiagLog.h"
#include "EventTracker.h"
#include "../logic/ChargeLogic.h"
#include "../logic/SocLogic.h"
#include "../logic/ConsumptionEstimator.h"
#include "../logic/FaultAck.h"
#include "../logic/LowBattery.h"
#include "../logic/Notices.h"
#include "../logic/SocDrift.h"
#include "../logic/ChipId.h"
#include "BatteryMonitor.h"
#include "../System.h"

// I2C1; I2C0 belongs to FlashLogTask.
static INA228 ina(INA228_ADDRESS, &Wire1);

static const unsigned long INA_RETRY_MS  = 10000;
static const int INA_READ_ERROR_LIMIT = 3;
static const unsigned long BOOT_WINDOW_MS = 5000;
static const unsigned long LEARNED_PUSH_MIN_MS = 60UL * 1000UL;

static SocParams makeParams() {
  SocParams p;
  p.capacityAh = BATTERY_CAPACITY_AH;
  p.chargedVoltage = CHARGED_VOLTAGE;
  p.tailCurrentA = TAIL_CURRENT_A;
  p.chargeEfficiency = CHARGE_EFFICIENCY;
  p.restCurrentA = REST_CURRENT_A;
  p.chargedDetectMs = CHARGED_DETECT_MS;
  p.restForOcvMs = REST_FOR_OCV_MS;
  p.ocvTrustLowV = OCV_TRUST_LOW_V;
  p.ocvTrustHighV = OCV_TRUST_HIGH_V;
  p.ocvTolerancePercent = OCV_TOLERANCE_PERCENT;
  p.saveMinDeltaPercent = SOC_PERSIST_MIN_DELTA_PERCENT;
  p.saveMinIntervalMs = SOC_PERSIST_MIN_INTERVAL_MS;
  return p;
}

static void requestChime(Chime c, bool atDevice = false) {
  ChirpRequest r = {c, false, atDevice};
  if (xQueueSend(chirpQueue, &r, 0) != pdTRUE) Diag::noteQueueFull(DiagQueue::Chirp);
}

// Never reset the INA228: its CHARGE register is the counter.
static const uint8_t REG_SHUNT_CAL    = 0x02;
static const uint8_t REG_MANUFACTURER = 0x3E;
static const uint8_t REG_DEVICE_ID    = 0x3F;

// The library getters hide bus errors.
static bool readInaReg(uint8_t reg, uint16_t& value) {
  Wire1.beginTransmission(INA228_ADDRESS);
  Wire1.write(reg);
  if (Wire1.endTransmission() != 0) return false;
  if (Wire1.requestFrom((int)INA228_ADDRESS, 2) != 2) return false;
  value = (uint16_t)(Wire1.read() << 8);
  value |= (uint16_t)Wire1.read();
  return true;
}

static bool configureIna() {
  if (!ina.begin()) return false;
  uint16_t maker, device;
  if (!readInaReg(REG_MANUFACTURER, maker) || !readInaReg(REG_DEVICE_ID, device)) return false;
  if (!ina228Identified(maker, device)) {
    Diag::note(DiagCode::InaChip, maker, device);
    return false;
  }
  // +-163.84 mV, +-218 A at 750 uOhm; the small range clips at 54 A.
  ina.setADCRange(false);
  ina.setMaxCurrentShunt(SHUNT_MAX_CURRENT_A, SHUNT_OHM);
  ina.setAverage(INA228_64_SAMPLES);
  return true;
}

void BatteryTask(void* pvParameters) {
  (void)pvParameters;

  Wire1.setSDA(PIN_SDA1);
  Wire1.setSCL(PIN_SCL1);
  Wire1.begin();

  pinMode(PIN_BYPASS_SENSE, INPUT_PULLUP);

  // The INA228 kept power.
  uint16_t calBefore = 0;
  uint16_t calAfter = 0;
  bool calRead = readInaReg(REG_SHUNT_CAL, calBefore);
  bool inaOk = configureIna();
  if (!inaOk) Diag::note(DiagCode::InaConfig, 1);
  calRead = calRead && inaOk && readInaReg(REG_SHUNT_CAL, calAfter);
  const bool inaKept = inaKeptPower(calRead, calBefore, calAfter);
  uint32_t lastRetry = millis();

  SocState soc;
  SocParams params = makeParams();

  LearnedState learned;
  bool learnedLoaded = false;
  bool learnedDirty = false;
  uint32_t lastLearnedPush = 0;
  DriftModel drift = driftModel(learned);
  DriftInterval interval;

  // Saturates at ~29000 Ah; only differences count.
  double lastChargeC = 0.0;
  bool chargePrimed = false;

  float lastReadV = 0.0f;
  float lastReadI = 0.0f;
  bool haveLastRead = false;
  int readErrors = 0;

  uint32_t bootMs = millis();

  bool socLoadPending = true;

  // The first step after a handoff spans the restart.
  bool handoffCheckPending = false;
  float handoffMaxAh = 0.0f;

  uint32_t lowSince = 0;          bool lowLogged = false;
  uint32_t unsyncedSince = 0;     bool unsyncedLogged = false;
  uint32_t blockedChargeSince = 0; bool blockedChargeLogged = false;
  uint32_t implausibleSince = 0;  bool implausibleLogged = false;
  bool lowChecked = false, unsyncedChecked = false, blockedChargeChecked = false,
       implausibleChecked = false;

  uint32_t bpWarnSince = 0;
  bool bpWarnedBefore = false;
  bool bypassClosedBefore = false;
  uint32_t lastAlarmMs = 0;
  int alarmCount = 0;
  uint32_t lastFwAlarmMs = 0;
  int fwAlarmCount = 0;
  uint32_t lastSafeChimeMs = 0;
  uint32_t lastFaultChimeMs = 0;
  FaultAck faultAck;
  LowBattery lowBattery;
  NoticeChimes noticeChimes;
  UnplugShore unplug;
  NoticeFacts facts;
  facts.poweredOn = System::resetCause() == ResetCause::Power;

  bool syncToReport = false;
  float lastPersistedPercent = -1000.0f;
  uint32_t lastPersistMs = 0;
  uint32_t lastTickMs = millis();

  while (true) {
    System::heartbeat(Beat::Battery);
    uint32_t now = millis();
    uint32_t tickMs = now - lastTickMs;
    lastTickMs = now;

    ClockState clock = {};
    xQueuePeek(clockQueue, &clock, 0);

    SettingsState cfg = {};
    bool haveCfg = xQueuePeek(settingsStateQueue, &cfg, 0) == pdTRUE && cfg.loaded;
    if (haveCfg && !learnedLoaded) {
      learned = cfg.learned;
      learnedLoaded = true;
      drift = driftModel(learned);
    }

    bool resetLearned = false;
    if (xQueueReceive(learnedResetQueue, &resetLearned, 0) == pdTRUE && resetLearned) {
      uint32_t lastSync = learned.lastSyncUnix;
      learned = LearnedState();
      learned.lastSyncUnix = lastSync;
      learnedDirty = true;
      drift = driftModel(learned);
    }

    if (socLoadPending) {
      SocPersistRequest loaded;
      if (xQueueReceive(socLoadQueue, &loaded, 0) == pdTRUE) {
        if (facts.poweredOn) facts.offDays = (int)loaded.elapsedDays;
        int32_t unused = ((SocSave)loaded.handoff == SocSave::Plain ? 1 : 0) |
                         (loaded.sameChain ? 0 : 2) | (inaKept ? 0 : 4) | (inaOk ? 0 : 8);
        if (loaded.valid && inaOk &&
            counterContinues((SocSave)loaded.handoff, loaded.sameChain, inaKept)) {
          if (SHUNT_INSTALLED) Diag::note(DiagCode::CounterStart, 1);
          soc.remainingAh = clampRange(loaded.remainingAh, 0.0f, BATTERY_CAPACITY_AH);
          soc.initialized = true;
          soc.synced = loaded.synced;
          soc.estimateStale = loaded.stale;
          soc.unknown = loaded.unknown;
          lastChargeC = loaded.chargeC;
          chargePrimed = true;
          handoffCheckPending = loaded.elapsedKnown;
          handoffMaxAh = (loaded.elapsedS + 10UL) * HANDOFF_MAX_CURRENT_A / 3600.0f;
          if (loaded.driftOpen && loaded.elapsedKnown) {
            interval.open = true;
            interval.netAh = loaded.driftNetAh;
            interval.chargedAh = loaded.driftChargedAh;
            interval.seconds = loaded.driftSeconds + loaded.elapsedS;
          }
        } else if (loaded.valid) {
          // Includes the INA228 offset.
          float lost = drift.ahPerDay * loaded.elapsedDays;
          soc.remainingAh = clampRange(loaded.remainingAh - lost, 0.0f, BATTERY_CAPACITY_AH);
          soc.initialized = true;
          soc.synced = loaded.synced;
          soc.estimateStale = true;
          soc.unknown = loaded.unknown;
          if (SHUNT_INSTALLED) Diag::note(DiagCode::CounterStart, 2, unused);
        } else if (SHUNT_INSTALLED) {
          Diag::note(DiagCode::CounterStart, 0);
        }
        socLoadPending = false;
      } else if (now - bootMs > BOOT_WINDOW_MS) {
        socLoadPending = false;
        if (SHUNT_INSTALLED) Diag::note(DiagCode::CounterStart, 0);
      }
    }

    if (!inaOk && now - lastRetry >= INA_RETRY_MS) {
      lastRetry = now;
      inaOk = configureIna();
      if (!inaOk) Diag::note(DiagCode::InaConfig, 2);
    }

    SocSample sample;
    sample.valid = inaOk && SHUNT_INSTALLED;
    sample.nowMs = now;

    float busVoltage = NAN;
    float current = NAN;

    if (inaOk) {
      // The library returns 0 on a bus error; getLastError() clears.
      float v = ina.getBusVoltage();
      int32_t failed = ina.getLastError() == 0 ? 0 : 1;
      float i = ina.getCurrent();
      failed |= ina.getLastError() == 0 ? 0 : 2;
      double chargeC = ina.getCharge();
      failed |= ina.getLastError() == 0 ? 0 : 4;
      bool readOk = failed == 0;

      readErrors = readOk ? 0 : readErrors + 1;
      if (!readOk) Diag::note(DiagCode::InaRead, failed, readErrors);

      if (readErrors >= INA_READ_ERROR_LIMIT) {
        Diag::note(DiagCode::InaLost, readErrors);
        interval.open = false;
        inaOk = false;
        chargePrimed = false;
        haveLastRead = false;
        readErrors = 0;
        sample.valid = false;
        lastRetry = now;
      } else if (!readOk && !haveLastRead) {
        sample.valid = false;
      } else {
        if (readOk) {
          lastReadV = v;
          lastReadI = i;
          haveLastRead = true;
        }
        // The next delta covers this tick.
        busVoltage = lastReadV;
        current = lastReadI;
        sample.voltage = busVoltage;
        sample.current = current;

        float deltaAh = 0.0f;
        if (readOk) {
          if (!chargePrimed) {
            lastChargeC = chargeC;
            chargePrimed = true;
          }
          deltaAh = (float)((chargeC - lastChargeC) / 3600.0);
          lastChargeC = chargeC;

          if (handoffCheckPending) {
            handoffCheckPending = false;
            if (fabsf(deltaAh) > handoffMaxAh) {
              Diag::note(DiagCode::StepRejected, (int32_t)lroundf(deltaAh * 1000.0f),
                         (int32_t)lroundf(handoffMaxAh * 1000.0f));
              deltaAh = 0.0f;
              soc.estimateStale = true;
              interval.open = false;
            }
          }

          // A garbled I2C word.
          if (fabsf(deltaAh) > BATTERY_CAPACITY_AH * 0.5f) {
            Diag::note(DiagCode::StepRejected, (int32_t)fmaxf(fminf(deltaAh * 1000.0f, 2e9f), -2e9f),
                       (int32_t)(BATTERY_CAPACITY_AH * 500.0f));
            deltaAh = 0.0f;
            interval.open = false;
          }
        }
        sample.chargeDeltaAh = deltaAh;
      }
    } else {
      chargePrimed = false;
    }

    if (sample.valid) {
      driftTick(interval, sample.chargeDeltaAh, tickMs);
      sample.unseenAh = drift.ahPerDay * (tickMs / 86400000.0f);
    }
    params.chargeEfficiency = 1.0f - drift.chargeLoss;

    float percentBefore = ahToPercent((float)soc.remainingAh);
    SocResult result = updateSoc(soc, sample, params);

    if (sample.valid) {
      if (result.justSynced) {
        int32_t hours = 0;
        if (clock.valid && learned.lastSyncUnix != 0 && clock.unixTime > learned.lastSyncUnix) {
          hours = (int32_t)((clock.unixTime - learned.lastSyncUnix) / 3600UL);
        }
        Diag::note(DiagCode::FullSync, (int32_t)lroundf(percentBefore * 10.0f), hours);
      }
      if (result.ocvChecked) {
        Diag::note(DiagCode::OcvCheck, (int32_t)lroundf(result.beforePercent * 10.0f),
                   (int32_t)lroundf(result.ocvPercent * 10.0f));
      }
      if (result.ocvReinit) {
        Diag::note(DiagCode::OcvReinit, (int32_t)lroundf(result.beforePercent * 10.0f),
                   (int32_t)lroundf(result.ocvPercent * 10.0f));
      }
      if (result.clampedAh != 0.0f) {
        Diag::note(DiagCode::SocClamped, (int32_t)lroundf(fabsf(result.clampedAh) * 1e6f),
                   result.clampedAh > 0.0f ? 1 : 0);
      }
    }
    if (inaOk && !isnan(current) && fabsf(current) > SHUNT_MAX_CURRENT_A * 0.95f) {
      Diag::note(DiagCode::CurrentHigh, (int32_t)lroundf(current * 100.0f));
    }

    if (sample.valid) {
      if (clock.valid &&
          accumulateConsumption(learned, sample.chargeDeltaAh, clock.unixTime / 86400UL)) {
        learnedDirty = true;
      }
    }

    if (result.justSynced) {
      DriftSample stored;
      if (driftAtSync(interval, learned, stored) == DriftClose::Stored) {
        drift = driftModel(learned);
        Diag::note(DiagCode::DriftSample, stored.netCah * 10, stored.hours);
        Diag::note(DiagCode::DriftCharged, stored.chargedDah, learned.driftCount);
        Diag::note(DiagCode::DriftFit, (int32_t)lroundf(drift.ahPerDay * 1000.0f),
                   (int32_t)lroundf(drift.chargeLoss * 1e6f));
      }
      if (clock.valid) learned.lastSyncUnix = clock.unixTime;
      // Also without a clock: ends "charge fully now".
      syncToReport = true;
      learnedDirty = true;
    }

    // After updateSoc, so it wins.
    SocOverride override;
    if (xQueueReceive(socOverrideQueue, &override, 0) == pdTRUE) {
      Diag::note(DiagCode::SocSet, (int32_t)lroundf(override.socPercent * 10.0f), override.markSynced);
      soc.remainingAh = percentToAh(clampRange(override.socPercent, 0.0f, SOC_FULL_PERCENT));
      soc.initialized = true;
      soc.synced = override.markSynced || soc.synced;
      soc.estimateStale = !override.markSynced;
      soc.unknown = false;
      if (override.markSynced) soc.implausible = false;
      result.remainingAh = soc.remainingAh;
      result.socPercent = ahToPercent(soc.remainingAh);
      result.synced = soc.synced;
      result.estimateStale = soc.estimateStale;
      result.unknown = false;
      result.implausible = soc.implausible;
      soc.saveNow = true;
    }

    SharedControlState control = {};
    bool haveControl = xQueuePeek(stateQueue, &control, 0) == pdTRUE;
    bool chargeWhileBlocked = haveControl && sample.valid && !control.tempAllows &&
                              sample.current > CHARGE_WHILE_BLOCKED_A;

    bool bypassClosed = BYPASS_SENSE_INSTALLED && digitalRead(PIN_BYPASS_SENSE) == LOW;

    // tempAllows is also false during the on-delay.
    bool temperatureKnown = haveControl && control.sensorSettled;
    bool temperatureCritical = temperatureHarmful(temperatureKnown, control.valid, control.temp,
                                                  control.highTempLockout);
    bool chargeWhileCritical = (chargeWhileBlocked || bypassClosed) && temperatureCritical;

    bool bpWarning = false;
    if (haveCfg && sample.valid && !isnan(busVoltage) &&
        fabsf(current) < BP_WARN_MAX_CURRENT_A &&
        busVoltage < cfg.settings.batteryProtectCutoffV + BP_WARN_MARGIN_V) {
      if (bpWarnSince == 0) bpWarnSince = now;
      bpWarning = now - bpWarnSince >= BP_WARN_SUSTAIN_MS;
    } else {
      bpWarnSince = 0;
    }
    if (bpWarning && !bpWarnedBefore) {
      Diag::note(DiagCode::BpWarning, (int32_t)lroundf(busVoltage * 1000.0f),
                 (int32_t)lroundf(cfg.settings.batteryProtectCutoffV * 1000.0f));
    }
    bpWarnedBefore = bpWarning;
    if (bypassClosed && !bypassClosedBefore) Diag::note(DiagCode::BypassClosed);
    bypassClosedBefore = bypassClosed;

    int daysSinceSync = 0;
    if (clock.valid && learned.lastSyncUnix != 0 && clock.unixTime > learned.lastSyncUnix) {
      daysSinceSync = (int)((clock.unixTime - learned.lastSyncUnix) / 86400UL);
    }

    ChargeFeed feed;
    feed.currentA = sample.valid ? current : NAN;
    feed.ignitionSensed = IGN_SENSE_INSTALLED && haveControl;
    feed.ignitionOn = control.ignitionOn;
    feed.bypassClosed = bypassClosed;
    for (IoRole r : IO_ROLES) feed.otherCharger |= BOARD_REV == 2 && r == IoRole::ChargeOther;

    BatteryState state;
    state.busVoltage = inaOk ? busVoltage : NAN;
    state.current = inaOk ? current : NAN;
    state.socPercent = result.socPercent;
    state.remainingAh = result.remainingAh;
    state.valid = sample.valid;
    state.synced = result.synced;
    state.estimateStale = result.estimateStale;
    state.socUnknown = result.unknown;
    state.bypassClosed = bypassClosed;
    state.chargeWhileCritical = chargeWhileCritical;
    state.bpWarning = bpWarning;
    state.implausible = result.implausible;
    state.daysSinceFullSync = daysSinceSync;
    state.todayAh = learned.dayAh;
    state.chargeSource = chargeSource(feed).name;
    state.driftDays = interval.open ? (float)(interval.seconds / 86400.0) : -1.0f;

    xQueueOverwrite(batteryStateQueue, &state);

    bool socKnown = sample.valid && !socLoadPending;
    closeLeftOpen(socKnown && !result.estimateStale, result.socPercent < SOC_LOW_WARN_PERCENT,
                  NAN, lowChecked, EventCategory::BatteryLow);
    closeLeftOpen(!socLoadPending, SHUNT_INSTALLED && !result.synced, NAN, unsyncedChecked,
                  EventCategory::SocUnsynced);
    closeLeftOpen((sample.valid || !SHUNT_INSTALLED) && temperatureKnown, chargeWhileCritical, NAN, blockedChargeChecked,
                  EventCategory::ChargeWhileBlocked);
    closeLeftOpen(socKnown, result.implausible, NAN, implausibleChecked,
                  EventCategory::SocImplausible);
    trackSustainedEvent(sample.valid && !result.estimateStale &&
                            result.socPercent < SOC_LOW_WARN_PERCENT,
                        NAN, EVENT_SUSTAIN_MS, now, lowSince, lowLogged,
                        EventCategory::BatteryLow);
    trackSustainedEvent(SHUNT_INSTALLED && !result.synced, NAN, SOC_UNSYNCED_WARN_MS, now,
                        unsyncedSince, unsyncedLogged, EventCategory::SocUnsynced);
    trackSustainedEvent(chargeWhileCritical, haveControl && control.valid ? control.temp : NAN,
                        EVENT_SUSTAIN_MS, now, blockedChargeSince, blockedChargeLogged,
                        EventCategory::ChargeWhileBlocked);
    trackSustainedEvent(result.implausible, NAN, EVENT_SUSTAIN_MS, now,
                        implausibleSince, implausibleLogged, EventCategory::SocImplausible);

    // Not before the stored charge has arrived.
    if (SHUNT_INSTALLED && socSaveDue(socLoadPending, soc, result.socPercent,
                                      lastPersistedPercent, now, lastPersistMs, params)) {
      SocPersistRequest req = {};
      req.remainingAh = result.remainingAh;
      req.synced = result.synced;
      req.valid = true;
      req.unixTime = clock.valid ? clock.unixTime : 0;
      if (inaOk && chargePrimed) {
        req.handoff = (uint8_t)SocSave::Register;
        req.chargeC = lastChargeC;
        req.stale = soc.estimateStale;
        req.unknown = soc.unknown;
        req.driftOpen = interval.open;
        req.driftNetAh = interval.netAh;
        req.driftChargedAh = interval.chargedAh;
        req.driftSeconds = interval.seconds;
      }
      if (xQueueSend(socPersistQueue, &req, 0) == pdTRUE) {
        lastPersistedPercent = result.socPercent;
        lastPersistMs = now;
        soc.saveNow = false;
        learnedDirty = learnedSaveDue(learnedDirty, true, learned, cfg.learned);
      } else {
        Diag::noteQueueFull(DiagQueue::SocPersist);
      }
    }

    if (learnedDirty && (lastLearnedPush == 0 || now - lastLearnedPush >= LEARNED_PUSH_MIN_MS)) {
      LearnedUpdate up;
      up.learned = learned;
      up.justSynced = syncToReport;
      if (xQueueSend(learnedUpdateQueue, &up, 0) == pdTRUE) {
        learnedDirty = false;
        syncToReport = false;
        lastLearnedPush = now;
        cfg.learned = learned;
      } else {
        Diag::noteQueueFull(DiagQueue::LearnedUpdate);
      }
    }

    if (haveCfg) {
      lowBattery.update(sample.valid && !result.unknown, result.socPercent,
                        cfg.settings.reservePercent, bpWarning, sample.valid ? busVoltage : NAN);
    }

    Chime heard;
    while (xQueueReceive(chimeHeardQueue, &heard, 0) == pdTRUE) noticeChimes.heard(heard);
    uint8_t answered;
    while (xQueueReceive(noticeAnswerQueue, &answered, 0) == pdTRUE) {
      Settings unused;
      NOTICES[answered].answer(unused, facts);
    }
    if (unplug.standing() && !facts.unplugShore) unplug.answer();
    bool parked = haveCfg && clock.valid && !tripRunning(cfg.settings, clock.unixTime);
    if (haveCfg && clock.valid && !parked) facts.poweredOn = false;
    if (haveCfg && clock.valid && sample.valid) {
      UnplugInput in;
      in.parked = parked;
      in.trusted = result.synced && !result.estimateStale && !result.implausible;
      in.ignitionOn = feed.ignitionOn;
      in.onShore = feedsShore(feed) && !feedsNone(feed);
      in.currentA = current;
      in.socPercent = result.socPercent;
      in.goalPercent = cfg.settings.storageTargetPercent;
      unplug.update(in, now);
    }
    facts.unplugShore = unplug.standing();
    facts.nowUnix = clock.valid ? clock.unixTime : 0;
    xQueueOverwrite(noticeFactsQueue, &facts);
    // One failed clock read must not start the count over.
    if (haveCfg && clock.valid) noticeChimes.update(cfg.settings, facts);

    // Only what the page asks the user to act on.
    uint8_t faults = 0;
    if (sample.valid ? result.implausible : SHUNT_INSTALLED) faults |= 1;
    if (temperatureKnown && !control.valid) faults |= 2;
    if (SHUNT_INSTALLED && !result.synced && unsyncedLogged) faults |= 4;
    if (lowBattery.reserve) faults |= FAULT_RESERVE;
    if (lowBattery.cutoff) faults |= FAULT_CUTOFF;
    bool ackPressed = false;
    if (xQueueReceive(faultAckQueue, &ackPressed, 0) == pdTRUE && ackPressed) {
      faultAck.ack(faults);
      noticeChimes.pressed();
    }
    uint8_t faultsDue = faultAck.due(faults);
    bool faultStanding = faultsDue != 0;
    if (faultAck.joined(faultsDue)) lastFaultChimeMs = 0;
    uint8_t faultsHeard = current > CHARGING_A ? faultsDue & ~FAULTS_CHARGE : faultsDue;

    Features feat = haveCfg ? cfg.settings.features : Features();
    bool firmwareAlarm = false;
    xQueuePeek(firmwareAlarmQueue, &firmwareAlarm, 0);
    if (chargeWhileCritical) {
      uint32_t interval = (alarmCount < feat.criticalUrgentRepeats)
                              ? feat.criticalIntervalS * 1000UL
                              : feat.criticalLateMin * 60000UL;
      if (lastAlarmMs == 0 || now - lastAlarmMs >= interval) {
        lastAlarmMs = now;
        if (alarmCount < feat.criticalUrgentRepeats) alarmCount++;
        requestChime(Chime::BypassCritical);
      }
    } else if (firmwareAlarm) {
      uint32_t interval = fwAlarmCount < FW_ALARM_URGENT ? FW_ALARM_INTERVAL_MS : FW_ALARM_LATE_MS;
      if (lastFwAlarmMs == 0 || now - lastFwAlarmMs >= interval) {
        lastFwAlarmMs = now;
        if (fwAlarmCount < FW_ALARM_URGENT) fwAlarmCount++;
        requestChime(Chime::FirmwareAlarm);
      }
    } else if (temperatureKnown && (chargeWhileBlocked || bypassClosed)) {
      // The first one is someone at the device.
      if (lastSafeChimeMs == 0 || now - lastSafeChimeMs >= feat.bypassIntervalMin * 60000UL) {
        requestChime(Chime::BypassSafe, lastSafeChimeMs == 0);
        lastSafeChimeMs = now | 1;
      }
    } else {
      Chime c = Chime::Count;
      if (faultsHeard != 0 &&
          (lastFaultChimeMs == 0 || now - lastFaultChimeMs >= feat.faultIntervalMin * 60000UL)) {
        lastFaultChimeMs = now;
        c = Chime::FaultStanding;
      } else if (clock.valid) {
        c = noticeChimes.due(now, feat.faultIntervalMin);
      }
      if (c != Chime::Count) {
        requestChime(c);
        noticeChimes.sent(c, now);
      }
    }

    if (!chargeWhileCritical) { lastAlarmMs = 0; alarmCount = 0; }
    if (!firmwareAlarm)       { lastFwAlarmMs = 0; fwAlarmCount = 0; }
    if (!chargeWhileBlocked && !bypassClosed) lastSafeChimeMs = 0;
    if (!faultStanding)       lastFaultChimeMs = 0;
    bool faultPending = ((faultsDue & ~FAULTS_CHARGE) != 0 || noticeChimes.sounding()) &&
                        feat.chimes && feat.faultReminder;
    xQueueOverwrite(faultPendingQueue, &faultPending);

    bool portalActive = false;
    xQueuePeek(portalActiveQueue, &portalActive, 0);
    // History first, then the charge.
    bool wantHandoff = false;
    if (xQueueReceive(handoffQueue, &wantHandoff, 0) == pdTRUE && wantHandoff) {
      HandoffResult r = {true, false};
      if (learnedSaveDue(learnedDirty, true, learned, cfg.learned)) {
        LearnedUpdate up;
        up.learned = learned;
        up.justSynced = syncToReport;
        if (xQueueSend(learnedUpdateQueue, &up, 0) == pdTRUE) {
          learnedDirty = false;
          syncToReport = false;
          lastLearnedPush = now;
        } else {
          r.ok = false;
        }
      }
      if (r.ok && !socLoadPending && soc.initialized && SHUNT_INSTALLED && inaOk && chargePrimed) {
        SocPersistRequest req = {};
        req.remainingAh = soc.remainingAh;
        req.synced = soc.synced;
        req.valid = true;
        req.unixTime = clock.valid ? clock.unixTime : 0;
        req.handoff = (uint8_t)SocSave::Handoff;
        req.chargeC = lastChargeC;
        req.stale = soc.estimateStale;
        req.unknown = soc.unknown;
        req.driftOpen = interval.open;
        req.driftNetAh = interval.netAh;
        req.driftChargedAh = interval.chargedAh;
        req.driftSeconds = interval.seconds;
        if (xQueueSend(socPersistQueue, &req, pdMS_TO_TICKS(500)) == pdTRUE) {
          lastPersistedPercent = ahToPercent(soc.remainingAh);
          lastPersistMs = now;
          soc.saveNow = false;
          continue;   // FlashLogTask answers
        }
        r.ok = false;
      }
      xQueueOverwrite(handoffDoneQueue, &r);
    }

    // A restart must not wait for the idle tick.
    bool peek;
    xQueuePeek(handoffQueue, &peek,
               pdMS_TO_TICKS(portalActive ? TICK_BATT_ACTIVE_MS : TICK_BATT_IDLE_MS));
  }
}
