#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>

#include "../Config.h"
#include "../IpcTypes.h"
#include "DiagLog.h"
#include "EventTracker.h"
#include "Faults.h"
#include "../logic/ChargeLogic.h"
#include "../logic/TripPlan.h"
#include "../logic/StorageGate.h"
#include "../logic/Ignition.h"
#include "../logic/LoadShed.h"
#include "ChargeControl.h"
#include "../System.h"

static OneWire oneWire(PIN_ONEWIRE);
static DallasTemperature sensors(&oneWire);
static DeviceAddress probe;
static bool probeKnown = false;

// With the other core running, every other 1-Wire reading failed.
// No delay() inside: the scheduler is suspended.
struct OtherCoreIdle {
  OtherCoreIdle() { rp2040.idleOtherCore(); }
  ~OtherCoreIdle() { rp2040.resumeOtherCore(); }
};

// begin() misses a probe attached later.
static void findProbe() {
  OtherCoreIdle idle;
  oneWire.reset_search();
  probeKnown = oneWire.search(probe) && sensors.validAddress(probe) && sensors.validFamily(probe);
  // 0.125 C at half the conversion time
  if (probeKnown) sensors.setResolution(probe, 11);
}

static void chargeOutputInit() {
  digitalWrite(PIN_CHARGE_ENABLE, CHARGE_ENABLE_ACTIVE_LOW ? HIGH : LOW);
  pinMode(PIN_CHARGE_ENABLE, OUTPUT);
}

static uint32_t readAdc(int pin) {
  uint32_t sum = 0;
  for (int i = 0; i < IGN_ADC_SAMPLES; i++) sum += analogRead(pin);
  return sum / IGN_ADC_SAMPLES;
}

static IoPort ioPorts[IO_COUNT] = {IoPort(IO_ROLES[0]), IoPort(IO_ROLES[1]), IoPort(IO_ROLES[2]),
                                   IoPort(IO_ROLES[3])};

static void ioInit() {
  for (uint8_t i = 0; i < IO_COUNT; i++) {
    digitalWrite(PIN_IO_OUT[i], LOW);
    pinMode(PIN_IO_OUT[i], OUTPUT);
    if (i >= 2) pinMode(PIN_IO_IN[i], INPUT);
  }
}

static void updateIo(const IoDemand& demand, uint32_t now) {
  IoState state;
  for (uint8_t i = 0; i < IO_COUNT; i++) {
    IoPort& p = ioPorts[i];
    const IoPortState before = p.state();
    if (i < 2) p.readVolts(dividedVolts(readAdc(PIN_IO_IN[i]), IO_DIVIDER));
    else p.readLevel(digitalRead(PIN_IO_IN[i]) == HIGH);
    digitalWrite(PIN_IO_OUT[i], p.drive(demand, Faults::outputForced(i), now, MIN_OFF_MS) ? HIGH : LOW);

    state.port[i] = p.state();
    if (state.port[i].on != before.on) Diag::note(DiagCode::IoOutput, i + 1, state.port[i].on);
    if (state.port[i].fault != before.fault && state.port[i].fault != IoFault::None) {
      Diag::note(state.port[i].fault == IoFault::Overload ? DiagCode::IoOverload : DiagCode::IoNoLoad, i + 1);
    }
  }
  xQueueOverwrite(ioStateQueue, &state);
}

static void setChargeEnabled(bool on) {
  bool level = CHARGE_ENABLE_ACTIVE_LOW ? !on : on;
  digitalWrite(PIN_CHARGE_ENABLE, level ? HIGH : LOW);
}

static void readTemperature(uint32_t now, float& t, bool& valid) {
  static uint32_t lastSensorRequest = 0;
  static bool conversionPending = false;
  static float lastTemp = NAN;
  static bool lastValid = false;

  unsigned long conversionMs = sensors.millisToWaitForConversion(sensors.getResolution());

  static bool everRequested = false;

  if (!conversionPending && (!everRequested || now - lastSensorRequest >= conversionMs)) {
    everRequested = true;
    if (!probeKnown) findProbe();
    OtherCoreIdle idle;
    sensors.requestTemperatures();
    lastSensorRequest = now;
    conversionPending = true;
  } else if (conversionPending && (now - lastSensorRequest >= conversionMs)) {
    if (probeKnown) {
      OtherCoreIdle idle;
      lastTemp = sensors.getTempC(probe);
    } else {
      lastTemp = DEVICE_DISCONNECTED_C;
    }
    lastValid = !(lastTemp == DEVICE_DISCONNECTED_C || lastTemp < -40.0f || lastTemp > 125.0f);
    // A replaced probe has another address and 12 bits.
    if (!lastValid) probeKnown = false;
    conversionPending = false;
    // 85.00 C is the power-on value.
    static int32_t failures = 0;
    bool suspect = !lastValid || lastTemp == 85.0f;
    failures = suspect ? failures + 1 : 0;
    if (suspect) Diag::note(DiagCode::TempRead, (int32_t)lroundf(lastTemp * 100.0f), failures);
  }

  t = lastTemp;
  valid = lastValid;
}

static BlockReason reasonFor(bool valid, const ChargeDecision& d, bool tempAllows,
                             bool storageAllows, bool ignitionOn, bool held) {
  if (!valid) return BlockReason::Sensor;
  if (!tempAllows) {
    if (d.highWarning) return BlockReason::Hot;
    if (d.minOffActive) return BlockReason::MinOff;
    if (d.onDelayActive) return BlockReason::Delay;
    if (d.coldWarning) return BlockReason::Cold;
    return BlockReason::Cold;
  }
  if (!storageAllows) return BlockReason::Storage;
  if (!ignitionOn) return BlockReason::Ignition;
  if (held) return BlockReason::MinOff;
  return BlockReason::None;
}

void ChargeControlTask(void* pvParameters) {
  (void)pvParameters;

  chargeOutputInit();
  if (BOARD_REV == 2) ioInit();
  analogReadResolution(12);

  sensors.setWaitForConversion(false);
  // The EEPROM copy uses delay().
  sensors.setAutoSaveScratchPad(false);

  ChargeLogicState chargeLogicState;
  OutputGuardState outputGuard;
  StorageGateState storageGate;
  IgnitionState ignition;
  LoadShed loadShed;

  const uint32_t bootMs = millis();

  bool settled = false;
  uint32_t sensorErrorSince = 0;
  bool sensorErrorLogged = false;
  uint32_t highTempSince = 0;
  bool highTempLogged = false;
  uint32_t coldSince = 0;
  bool coldLogged = false;
  bool sensorErrorChecked = false, highTempChecked = false, coldChecked = false;

  while (true) {
    System::heartbeat(Beat::Charge);
    uint32_t now = millis();

    float t = NAN;
    bool valid = false;
    readTemperature(now, t, valid);

    ChargeDecision decision = updateChargeState(chargeLogicState, valid, t, now, ON_DELAY_MS, MIN_OFF_MS);
    bool tempAllows = chargeLogicState.chargeEnabled;

    // Missing after boot: the gate allows.
    BatteryState battery = {};
    bool haveBattery = xQueuePeek(batteryStateQueue, &battery, 0) == pdTRUE;
    SettingsState cfg = {};
    bool haveCfg = xQueuePeek(settingsStateQueue, &cfg, 0) == pdTRUE;

    TripPlanInput planIn;
    planIn.cappingEnabled = SHUNT_INSTALLED && CAPPING_ENABLED;
    planIn.socUsable = haveBattery && haveCfg && battery.valid &&
                       battery.synced && !battery.estimateStale && !battery.implausible;
    planIn.daysSinceFullSync = haveBattery ? battery.daysSinceFullSync : 0;
    ClockState clk = {};
    if (xQueuePeek(clockQueue, &clk, 0) == pdTRUE && clk.valid) planIn.nowUnix = clk.unixTime;

    float target = haveCfg ? targetSocPercent(cfg.settings, withToday(cfg.learned, battery), planIn)
                           : SOC_FULL_PERCENT;
    FullReason why = haveCfg ? fullReason(cfg.settings, planIn) : FullReason::Unsure;

    float ignV = IGN_SENSE_INSTALLED ? ignitionVolts(readAdc(PIN_IGN_SENSE)) : NAN;
    bool ignitionOn = !IGN_SENSE_INSTALLED || updateIgnition(ignition, ignV);

    float band = IGN_SENSE_INSTALLED && ignitionOn ? STORAGE_HYSTERESIS_DRIVING_PERCENT
                                                   : STORAGE_HYSTERESIS_PERCENT;
    bool storageAllows = storageAllowsCharge(storageGate, battery.socPercent, target,
                                              planIn.cappingEnabled && planIn.socUsable, band);

    bool wanted = tempAllows && storageAllows && ignitionOn;
    unsigned long holdMs = 0;
    bool chargeEnabled = guardOutput(outputGuard, wanted, now, MIN_OFF_MS, holdMs);
    setChargeEnabled(chargeEnabled);
    if (BOARD_REV == 2) {
      IoDemand demand;
      demand.charge = tempAllows && storageAllows;
      demand.ignition = ignitionOn;
      LoadShedInput shed;
      shed.socUsable = planIn.socUsable;
      shed.socPercent = battery.socPercent;
      shed.reservePercent = cfg.settings.reservePercent;
      shed.bpWarning = battery.bpWarning;
      shed.volts = haveBattery ? battery.busVoltage : NAN;
      demand.loads = loadShed.update(shed, now);
      MuteState mutes;
      xQueuePeek(muteStateQueue, &mutes, 0);
      demand.alarm = haveBattery && battery.chargeWhileCritical &&
                     chimeAllowed(Chime::BypassCritical, cfg.settings.features, mutes, now, -1);
      updateIo(demand, now);
    }

    settled = sensorSettled(settled, valid, now - bootMs);
    closeLeftOpen(settled, !valid, NAN, sensorErrorChecked, EventCategory::SensorError);
    closeLeftOpen(valid, decision.highWarning, t, highTempChecked, EventCategory::HighTemp);
    closeLeftOpen(valid, decision.coldWarning, t, coldChecked, EventCategory::ColdBlock);
    // -127: probe gone.
    trackSustainedEvent(settled && !valid, valid ? t : NAN, EVENT_SUSTAIN_MS, now, sensorErrorSince,
                         sensorErrorLogged, EventCategory::SensorError);
    trackSustainedEvent(valid && decision.highWarning, t, EVENT_SUSTAIN_MS, now, highTempSince,
                         highTempLogged, EventCategory::HighTemp);
    trackSustainedEvent(valid && decision.coldWarning, t, EVENT_SUSTAIN_MS, now, coldSince, coldLogged,
                         EventCategory::ColdBlock);

    SharedControlState state;
    state.temp = t;
    state.valid = valid;
    state.sensorSettled = settled;
    state.chargeEnabled = chargeEnabled;
    state.tempAllows = tempAllows;
    state.ignitionOn = ignitionOn;
    state.starterV = IGN_SENSE_INSTALLED && ignitionOn ? ignV : NAN;
    state.blockReason = reasonFor(valid, decision, tempAllows, storageAllows, ignitionOn,
                                  wanted && !chargeEnabled);
    static int8_t outputBefore = -1;
    if ((int8_t)chargeEnabled != outputBefore) {
      Diag::note(DiagCode::ChargeOutput, chargeEnabled ? 1 : 0, (int32_t)state.blockReason);
      outputBefore = (int8_t)chargeEnabled;
    }
    state.minOffActive = decision.minOffActive;
    state.onDelayActive = decision.onDelayActive;
    state.coldWarning = decision.coldWarning;
    state.highWarning = decision.highWarning;
    state.highTempLockout = chargeLogicState.highTempLockout;
    state.waitRemainingMs = holdMs ? holdMs : decision.waitRemainingMs;
    state.targetPercent = target;
    state.fullReason = (uint8_t)why;

    xQueueOverwrite(stateQueue, &state);

    bool portalActive = false;
    xQueuePeek(portalActiveQueue, &portalActive, 0);
    vTaskDelay(pdMS_TO_TICKS(portalActive ? TICK_CHARGE_ACTIVE_MS : TICK_CHARGE_IDLE_MS));
  }
}
