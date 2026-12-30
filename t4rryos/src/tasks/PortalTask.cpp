#include <Arduino.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include <WiFi.h>
#include <WebServer.h>
#include <SimpleMDNS.h>

#include "../Config.h"
#include "../api/Actions.h"
#include "../IpcTypes.h"
#include "../logic/ButtonGesture.h"
#include "../logic/ChimePattern.h"
#include "../logic/CivilTime.h"
#include "../logic/Features.h"
#include "../logic/Pin.h"
#include "../logic/PortalFollow.h"
#include "../logic/WifiPassword.h"
#include "../portal/Api.h"
#include "DiagLog.h"
#include "PortalTask.h"
#include "../System.h"
#include "Faults.h"

static WebServer server(80);

static bool portalUp = false;
static uint32_t lastRequestMs = 0;
static bool wantToggle = false;
static bool wantReset = false;
static PortalFollowState follow;
static bool routesRegistered = false;

// A restart ends every mute.
static MuteState mutes;

static ClearGate gate;

static void publishGate() {
  LogClearGate g = gate.state();
  xQueueOverwrite(logClearGateQueue, &g);
}

static bool beginClear(bool wipe) {
  ClearWait w;
  if (!actStartClear(wipe, w).ok()) return false;
  gate.started(wipe, w);
  publishGate();
  return true;
}

ActionResult portalClear(bool wipe) {
  if (gate.busy()) return {409, "busy"};
  bool critical = true;
  xQueuePeek(logCriticalQueue, &critical, 0);
  if (!critical) return beginClear(wipe) ? ActionResult{200, nullptr} : ActionResult{409, "busy"};
  gate.arm(wipe, millis(), LOG_CLEAR_WINDOW_MS);
  publishGate();
  ChirpRequest c = {Chime::Accepted, false, false};
  xQueueSend(chirpQueue, &c, 0);
  return {200, nullptr};
}

static void onShortPress() { wantToggle = true; }
static void onResetHold()  { wantReset = true; }

static void emit(SerialEventKind kind, uint8_t arg = 0, uint32_t ip = 0, bool muted = false) {
  SerialEvent e = {kind, arg, muted, ip};
  if (xQueueSend(serialEventQueue, &e, 0) != pdTRUE) Diag::noteQueueFull(DiagQueue::SerialEvent);
}

static Features currentFeatures() {
  SettingsState cfg = {};
  if (xQueuePeek(settingsStateQueue, &cfg, 0) == pdTRUE && cfg.loaded) return cfg.settings.features;
  return Features();
}

// -1 without a clock.
static int localHour() {
  ClockState clk = {};
  if (xQueuePeek(clockQueue, &clk, 0) != pdTRUE || !clk.valid) return -1;
  SettingsState cfg = {};
  Settings s = (xQueuePeek(settingsStateQueue, &cfg, 0) == pdTRUE && cfg.loaded) ? cfg.settings : Settings();
  return unixToCivil(toLocal(clk.unixTime, s.tzQuarterHours, s.tzRule == TZ_RULE_EU)).hour;
}

static void drainMutes() {
  MuteCmd mc;
  bool any = false;
  while (xQueueReceive(muteCmdQueue, &mc, 0) == pdTRUE) {
    if (mc.clear) muteClear(mutes, mc.feature);
    else muteSet(mutes, mc.feature, mc.untilBoot, mc.minutes, millis());
    any = true;
  }
  if (any) xQueueOverwrite(muteStateQueue, &mutes);
}

static void play(Chime c, bool force = false, bool atDevice = false) {
  if (!force && !chimeAllowed(c, currentFeatures(), mutes, millis(), localHour(), atDevice)) {
    emit(SerialEventKind::Chime, (uint8_t)c, 0, true);
    return;
  }
  emit(SerialEventKind::Chime, (uint8_t)c);
  if (c == Chime::FaultStanding && !force) {
    bool heard = true;
    xQueueOverwrite(faultHeardQueue, &heard);
  }
  ChimePulses p = chimePattern(c);
  for (uint8_t i = 0; i < p.count; i++) {
    digitalWrite(PIN_BUZZER, HIGH);
    vTaskDelay(pdMS_TO_TICKS(p.isLong[i] ? BUZZER_LONG_MS : BUZZER_SHORT_MS));
    digitalWrite(PIN_BUZZER, LOW);
    if (i + 1 < p.count) vTaskDelay(pdMS_TO_TICKS(BUZZER_GAP_MS));
  }
}

static bool ignitionSensedOn() {
  SharedControlState ctl = {};
  return IGN_SENSE_INSTALLED && xQueuePeek(stateQueue, &ctl, 0) == pdTRUE && ctl.ignitionOn;
}

static void publishActive() {
  xQueueOverwrite(portalActiveQueue, &portalUp);
}

static void portalStart(bool atDevice = false) {
  if (portalUp) return;

  SettingsState cfg = {};
  xQueuePeek(settingsStateQueue, &cfg, 0);
  if (!WiFi.softAP(PORTAL_SSID, wifiPasswordInUse(cfg.wifiPass))) {
    Diag::note(DiagCode::ApFailed);
    play(Chime::ApFailed);
    return;
  }
  // WebServer never frees its handlers.
  if (!routesRegistered) {
    apiRegister(server);
    // server.client() may be null after handleClient().
    server.addHook([](const String&, const String&, WiFiClient*, HTTPServer::ContentTypeFunction) {
      lastRequestMs = millis();
      return HTTPServer::CLIENT_REQUEST_CAN_CONTINUE;
    });
    routesRegistered = true;
  }
  server.begin();
  if (MDNS.begin(PORTAL_HOSTNAME)) MDNS.addService("http", "tcp", 80);
  else Diag::note(DiagCode::MdnsFailed);

  portalUp = true;
  lastRequestMs = millis();
  publishActive();

  IPAddress ip = WiFi.softAPIP();
  emit(SerialEventKind::PortalUp, 0,
       (uint32_t)ip[0] | (uint32_t)ip[1] << 8 | (uint32_t)ip[2] << 16 | (uint32_t)ip[3] << 24);
  if (atDevice) play(Chime::PortalUp);
}

static void portalStop(bool atDevice = false) {
  if (!portalUp) return;

  server.stop();
  MDNS.end();
  WiFi.disconnectAP();   // WiFi.end() leaves the softAP up (arduino-pico 6.3.2).
  WiFi.end();

  portalUp = false;
  publishActive();
  emit(SerialEventKind::PortalDown);
  if (atDevice) play(Chime::PortalDown);
}

static void resetPin() {
  BatteryState bat = {};
  SettingsState cfg = {};
  SharedControlState ctl = {};
  bool haveBat = xQueuePeek(batteryStateQueue, &bat, 0) == pdTRUE;
  bool haveCfg = xQueuePeek(settingsStateQueue, &cfg, 0) == pdTRUE;
  bool ignSensed = IGN_SENSE_INSTALLED && xQueuePeek(stateQueue, &ctl, 0) == pdTRUE;
  if (!haveBat || !haveCfg || (IGN_SENSE_INSTALLED && !ignSensed) ||
      !pinResetAllowed(bat.bypassClosed, ignSensed, ctl.ignitionOn, bat.valid, bat.current)) {
    play(Chime::Failed);
    return;
  }
  if (actClearPin().code != 200) {
    play(Chime::Failed);
    return;
  }
  WifiUpdate wu = {};
  if (xQueueSend(wifiUpdateQueue, &wu, 0) == pdTRUE) emit(SerialEventKind::WifiDefault);
  emit(SerialEventKind::PinCleared);
  play(Chime::PinReset);
}

void PortalTask(void* pvParameters) {
  (void)pvParameters;

  pinMode(PIN_BTN, INPUT_PULLUP);
  digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_BUZZER, OUTPUT);
  if (System::resetCause() == ResetCause::Power) play(Chime::Hello);
  else emit(SerialEventKind::Chime, (uint8_t)Chime::Hello, 0, true);

  ButtonGesture::onShortPress(onShortPress);
  ButtonGesture::onHold(PIN_RESET_HOLD_MS, onResetHold);

  portalUp = false;
  publishActive();

  while (true) {
    System::heartbeat(Beat::Portal);
    Faults::pollPortal();
    uint32_t now = millis();
    Features feats = currentFeatures();
    bool following = portalFollowsIgnition(feats, IGN_SENSE_INSTALLED);
    bool ignOn = following && ignitionSensedOn();

    bool pressed = digitalRead(PIN_BTN) == LOW;
    ButtonGesture::update(pressed, now);

    LogClearResult res = {0, false};
    xQueuePeek(logClearResultQueue, &res, 0);
    bool waiting = gate.state() == LogClearGate::Waiting;
    ClearGate::Event ev = gate.tick(now, wantToggle, wantReset, LOG_CLEAR_PRESSES,
                                    res.done, res.ok, LOG_CLEAR_TIMEOUT_MS);
    if (waiting) wantToggle = wantReset = false;
    if (ev == ClearGate::Event::Start && !beginClear(gate.wipe())) {
      gate.failed();
      ev = ClearGate::Event::Failed;
    }
    if (ev == ClearGate::Event::Done || ev == ClearGate::Event::Failed) {
      publishGate();
      play(ev == ClearGate::Event::Done ? Chime::Accepted : Chime::Failed);
    }

    if (wantReset) {
      wantReset = false;
      resetPin();
    } else if (wantToggle) {
      wantToggle = false;
      bool faultPending = false;
      xQueuePeek(faultPendingQueue, &faultPending, 0);
      if (faultPending) {
        bool ack = true;
        xQueueOverwrite(faultAckQueue, &ack);
        faultPending = false;
        xQueueOverwrite(faultPendingQueue, &faultPending);
        if (portalUp) play(Chime::Accepted);
        else portalStart(true);
      } else if (portalButtonActs(following, ignOn)) {
        if (portalUp) portalStop(true);
        else portalStart(true);
      }
    }

    if (portalFollowOpens(follow, following, ignOn)) portalStart();

    drainMutes();
    bool wantUp;
    while (xQueueReceive(portalCmdQueue, &wantUp, 0) == pdTRUE) {
      drainMutes();     // a mute sent before this command is queued by now
      if (wantUp) portalStart(true);
      else portalStop(true);
    }

    if (portalUp) {
      server.handleClient();
      if (portalHeldOpen(following, ignOn)) lastRequestMs = now;
      // The hook may have stamped after now was read.
      if (millis() - lastRequestMs >= feats.portalTimeoutMin * 60000UL) portalStop();
    }

    ChirpRequest c;
    while (xQueueReceive(chirpQueue, &c, 0) == pdTRUE) play(c.chime, c.force, c.atDevice);

    vTaskDelay(pdMS_TO_TICKS(portalUp ? TICK_PORTAL_ACTIVE_MS : TICK_PORTAL_IDLE_MS));
  }
}
