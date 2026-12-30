#include <Arduino.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include <hardware/structs/m33.h>
#include <hardware/watchdog.h>

#include "Config.h"
#include "IpcTypes.h"
#include "tasks/ChargeControl.h"
#include "tasks/BatteryMonitor.h"
#include "tasks/EventLog.h"
#include "tasks/PortalTask.h"
#include "tasks/PortsTask.h"
#include "tasks/SerialCommands.h"
#include "tasks/DiagLog.h"
#include "System.h"

QueueHandle_t stateQueue;
QueueHandle_t batteryStateQueue;
QueueHandle_t ioStateQueue;
QueueHandle_t readingsQueue;
QueueHandle_t clockQueue;
QueueHandle_t settingsStateQueue;
QueueHandle_t settingsUpdateQueue;
SemaphoreHandle_t settingsLock;
QueueHandle_t wifiUpdateQueue;
QueueHandle_t learnedUpdateQueue;
QueueHandle_t learnedResetQueue;
QueueHandle_t clockSetQueue;
QueueHandle_t socOverrideQueue;
QueueHandle_t socPersistQueue;
QueueHandle_t socLoadQueue;
QueueHandle_t logRequestQueue;
QueueHandle_t logCmdQueue;
QueueHandle_t logDumpLineQueue;
QueueHandle_t logJsonQueue;
QueueHandle_t portalActiveQueue;
QueueHandle_t firmwareAlarmQueue;
QueueHandle_t faultPendingQueue;
QueueHandle_t faultAckQueue;
QueueHandle_t chimeHeardQueue;
QueueHandle_t noticeFactsQueue;
QueueHandle_t noticeAnswerQueue;
QueueHandle_t logCriticalQueue;
QueueHandle_t logClearGateQueue;
QueueHandle_t chirpQueue;
QueueHandle_t portalCmdQueue;
QueueHandle_t muteCmdQueue;
QueueHandle_t muteStateQueue;
QueueHandle_t handoffQueue;
QueueHandle_t handoffDoneQueue;
QueueHandle_t serialEventQueue;
QueueHandle_t logClearResultQueue;
QueueHandle_t diagQueue;
QueueHandle_t diagSerialQueue;
QueueHandle_t diagPortalQueue;

static TaskHandle_t taskHandles[(uint8_t)Beat::Count] = {};

static volatile uint32_t beatMs[(uint8_t)Beat::Count] = {};

static bool wdtStarted = false;
static bool wdtStopped = false;
static ResetCause lastCause = ResetCause::Unknown;
static Beat lastBeat = Beat::Count;
static uint32_t lastFaultPc = 0;

// Scratch 4-7 belong to the SDK; 0-2 survive every reset but power-on.
static const uint8_t WDT_SCRATCH = 0;      // cause and task
static const uint8_t WDT_SCRATCH_PC = 1;   // faulting instruction
static const uint8_t WDT_SCRATCH_STREAK = 2;   // program resets in a row
static uint8_t streak = 0;
static bool streakCleared = false;

static ResetCause chipResetCause() {
  switch (rp2040.getResetReason()) {
    case RP2040::PWRON_RESET:    return ResetCause::Power;
    case RP2040::RUN_PIN_RESET:  return ResetCause::RunPin;
    case RP2040::SOFT_RESET:     return ResetCause::Restart;
    case RP2040::WDT_RESET:      return ResetCause::Watchdog;
    case RP2040::DEBUG_RESET:    return ResetCause::Debug;
    case RP2040::GLITCH_RESET:   return ResetCause::Glitch;
    case RP2040::BROWNOUT_RESET: return ResetCause::Brownout;
    default:                     return ResetCause::Unknown;
  }
}

static void readResetReason() {
  uint32_t mark = watchdog_hw->scratch[WDT_SCRATCH];
  uint32_t pc = watchdog_hw->scratch[WDT_SCRATCH_PC];
  watchdog_hw->scratch[WDT_SCRATCH] = 0;
  watchdog_hw->scratch[WDT_SCRATCH_PC] = 0;
  lastCause = resolveResetCause(chipResetCause(), mark, lastBeat);
  if (lastCause == ResetCause::Crash) lastFaultPc = pc;
  uint8_t before = streakFromScratch(watchdog_hw->scratch[WDT_SCRATCH_STREAK]);
  streak = programReset(lastCause) ? (uint8_t)(before < 255 ? before + 1 : 255) : 0;
  watchdog_hw->scratch[WDT_SCRATCH_STREAK] = streakMark(streak);
}

// First, in case of a second fault.

static void __attribute__((noreturn)) restartAfter(ResetCause cause, Beat beat, uint32_t pc) {
  watchdog_hw->scratch[WDT_SCRATCH] = resetMark(cause, beat);
  watchdog_hw->scratch[WDT_SCRATCH_PC] = pc;
  // 0 would force the reset, which reads as power-on.
  watchdog_reboot(0, 0, 1);
  while (true) {}
}

static Beat currentBeat() {
  if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED) return Beat::Count;
  return beatFromTaskName(pcTaskGetName(nullptr));
}

// frame[6] is the PC.
extern "C" void __attribute__((used, noreturn)) t4HardFault(uint32_t* frame) {
  watchdog_hw->scratch[WDT_SCRATCH] = resetMark(ResetCause::Crash, Beat::Count);
  // STKOF: PSPLIM hit before FreeRTOS checked.
  bool stack = m33_hw->cfsr & M33_CFSR_UFSR_STKOF_BITS;
  restartAfter(stack ? ResetCause::StackOverflow : ResetCause::Crash, currentBeat(), frame[6]);
}

// EXC_RETURN bit 2: PSP or MSP.
extern "C" __attribute__((naked)) void isr_hardfault(void) {
  __asm volatile(
      "tst lr, #4      \n"
      "ite eq          \n"
      "mrseq r0, msp   \n"
      "mrsne r0, psp   \n"
      "b t4HardFault   \n");
}

// The core's weak hooks panic and halt.
extern "C" void vApplicationStackOverflowHook(TaskHandle_t, char* pcTaskName) {
  restartAfter(ResetCause::StackOverflow, beatFromTaskName(pcTaskName), 0);
}

extern "C" void vApplicationMallocFailedHook(void) {
  restartAfter(ResetCause::OutOfMemory, currentBeat(), 0);
}

namespace System {

void heartbeat(Beat b) {
  if ((uint8_t)b < (uint8_t)Beat::Count) beatMs[(uint8_t)b] = millis();
}

void supervise() {
  if (!wdtStarted) {
    rp2040.wdt_begin(WDT_TIMEOUT_MS);
    wdtStarted = true;
  }
  if (wdtStopped) return;
  if (!streakCleared && millis() >= FW_ALARM_STABLE_MS) {
    watchdog_hw->scratch[WDT_SCRATCH_STREAK] = streakMark(0);
    streakCleared = true;
  }
  static bool slow[(uint8_t)Beat::Count] = {};
  uint32_t nowMs = millis();
  for (uint8_t i = 0; i < (uint8_t)Beat::Count; i++) {
    uint32_t gap = beatAgeMs(beatMs[i], nowMs);
    bool isSlow = beatMs[i] != 0 && gap > beatLimitMs((Beat)i) / 2;
    if (isSlow && !slow[i]) Diag::note(DiagCode::SlowLoop, i, (int32_t)gap);
    slow[i] = isSlow;
  }

  Beat stuck = stuckBeat(beatMs, millis(), BOARD_REV);
  if (stuck == Beat::Count) {
    rp2040.wdt_reset();
    return;
  }
  watchdog_hw->scratch[WDT_SCRATCH] = resetMark(ResetCause::Watchdog, stuck);
  wdtStopped = true;
}

ResetCause resetCause() { return lastCause; }
uint8_t resetStreak() { return streak; }
void clearResetStreak() {
  streak = 0;
  watchdog_hw->scratch[WDT_SCRATCH_STREAK] = streakMark(0);
}
Beat resetBeat() { return lastBeat; }

uint32_t stackFreeBytes(Beat b) {
  if ((uint8_t)b >= (uint8_t)Beat::Count || taskHandles[(uint8_t)b] == nullptr) return 0;
  return uxTaskGetStackHighWaterMark(taskHandles[(uint8_t)b]) * sizeof(StackType_t);
}
uint32_t faultPc() { return lastFaultPc; }

void init() {
  readResetReason();

  stateQueue          = xQueueCreate(1, sizeof(SharedControlState));
  batteryStateQueue   = xQueueCreate(1, sizeof(BatteryState));
  ioStateQueue        = xQueueCreate(1, sizeof(IoState));
  readingsQueue       = xQueueCreate(1, sizeof(ReadingsState));
  clockQueue          = xQueueCreate(1, sizeof(ClockState));
  settingsStateQueue  = xQueueCreate(1, sizeof(SettingsState));
  settingsUpdateQueue = xQueueCreate(2, sizeof(SettingsUpdate));
  settingsLock        = xSemaphoreCreateMutex();
  wifiUpdateQueue     = xQueueCreate(2, sizeof(WifiUpdate));
  learnedUpdateQueue  = xQueueCreate(2, sizeof(LearnedUpdate));
  learnedResetQueue   = xQueueCreate(1, sizeof(bool));
  clockSetQueue       = xQueueCreate(2, sizeof(ClockSet));
  socOverrideQueue    = xQueueCreate(2, sizeof(SocOverride));
  socPersistQueue     = xQueueCreate(2, sizeof(SocPersistRequest));
  socLoadQueue        = xQueueCreate(1, sizeof(SocPersistRequest));
  logRequestQueue     = xQueueCreate(8, sizeof(PendingLogEvent));
  logCmdQueue         = xQueueCreate(2, sizeof(LogCmd));
  logDumpLineQueue    = xQueueCreate(4, sizeof(LogDumpEntry));
  logJsonQueue        = xQueueCreate(4, sizeof(LogDumpEntry));
  portalActiveQueue   = xQueueCreate(1, sizeof(bool));
  firmwareAlarmQueue  = xQueueCreate(1, sizeof(bool));
  faultPendingQueue   = xQueueCreate(1, sizeof(bool));
  faultAckQueue       = xQueueCreate(1, sizeof(bool));
  chimeHeardQueue     = xQueueCreate(4, sizeof(Chime));
  noticeFactsQueue    = xQueueCreate(1, sizeof(NoticeFacts));
  noticeAnswerQueue   = xQueueCreate(4, sizeof(uint8_t));
  logCriticalQueue    = xQueueCreate(1, sizeof(bool));
  logClearGateQueue   = xQueueCreate(1, sizeof(LogClearGate));
  chirpQueue          = xQueueCreate(6, sizeof(ChirpRequest));
  muteCmdQueue        = xQueueCreate(8, sizeof(MuteCmd));
  muteStateQueue      = xQueueCreate(1, sizeof(MuteState));
  handoffQueue        = xQueueCreate(1, sizeof(bool));
  handoffDoneQueue    = xQueueCreate(1, sizeof(HandoffResult));
  portalCmdQueue      = xQueueCreate(2, sizeof(bool));
  serialEventQueue    = xQueueCreate(8, sizeof(SerialEvent));
  logClearResultQueue = xQueueCreate(1, sizeof(LogClearResult));
  diagQueue           = xQueueCreate(32, sizeof(DiagNote));
  diagSerialQueue     = xQueueCreate(16, sizeof(DiagDumpLine));
  diagPortalQueue     = xQueueCreate(16, sizeof(DiagDumpLine));

  bool portalActive = false;
  xQueueOverwrite(portalActiveQueue, &portalActive);
  bool noAlarm = false;
  xQueueOverwrite(firmwareAlarmQueue, &noAlarm);
  bool critical = true;                 // until FlashLogTask has read the log
  xQueueOverwrite(logCriticalQueue, &critical);
  LogClearGate gate = LogClearGate::Idle;
  xQueueOverwrite(logClearGateQueue, &gate);
  MuteState noMutes;
  xQueueOverwrite(muteStateQueue, &noMutes);

  LogClearResult noClear = {0, false};
  xQueueOverwrite(logClearResultQueue, &noClear);

  xTaskCreate(ChargeControlTask, "Charge",    1024, nullptr, 5, &taskHandles[(uint8_t)Beat::Charge]);
  xTaskCreate(BatteryTask,       "Battery",   1024, nullptr, 4, &taskHandles[(uint8_t)Beat::Battery]);
  xTaskCreate(PortalTask,        "Portal",    4096, nullptr, 3, &taskHandles[(uint8_t)Beat::Portal]);
  xTaskCreate(SerialCmdTask,     "SerialCmd", 3072, nullptr, 2, &taskHandles[(uint8_t)Beat::Serial]);
  xTaskCreate(FlashLogTask,      "FlashLog",  2048, nullptr, 1, &taskHandles[(uint8_t)Beat::FlashLog]);
  if (BOARD_REV == 2) xTaskCreate(PortsTask, "Ports", 2048, nullptr, 2, &taskHandles[(uint8_t)Beat::Ports]);
}

}
