#include "../t4rryos/src/logic/Watchdog.cpp"

#include <cstring>

#include "test_framework.h"

int main() {
  const uint32_t S = 1000UL;

  {
    volatile uint32_t last[(uint8_t)Beat::Count] = {};
    CHECK(stuckBeat(last, 30 * S, 1) == Beat::Count);
    CHECK(stuckBeat(last, 61 * S, 1) == Beat::Charge);
    for (auto& v : last) v = 60 * S;
    CHECK(stuckBeat(last, 100 * S, 1) == Beat::Count);
    last[(uint8_t)Beat::Ports] = 0;             // never runs on hardware1
    CHECK(stuckBeat(last, 100 * S, 1) == Beat::Count);
    CHECK(stuckBeat(last, 100 * S, 2) == Beat::Ports);
  }

  {
    volatile uint32_t last[(uint8_t)Beat::Count] = {};
    for (auto& v : last) v = 450 * S;
    last[(uint8_t)Beat::Portal] = 400 * S;
    CHECK(stuckBeat(last, 461 * S, 1) == Beat::Portal);
    CHECK(stuckBeat(last, 459 * S, 1) == Beat::Count);
    for (uint8_t i = 0; i < (uint8_t)Beat::Count; i++) {
      CHECK(beatLimitMs((Beat)i) >= 3 * TICK_CHARGE_IDLE_MS);   // idle ticks
      CHECK(beatLimitMs((Beat)i) >= 3 * 15 * S);                 // restart handoff
      CHECK(beatLimitMs((Beat)i) > WDT_FEED_MS);
    }
    CHECK(WDT_TIMEOUT_MS > 2 * WDT_FEED_MS && WDT_TIMEOUT_MS <= 16000);   // RP2350 maximum
  }

  // millis() wrap.
  {
    volatile uint32_t last[(uint8_t)Beat::Count] = {};
    for (auto& v : last) v = 0xFFFFF000UL;
    CHECK(stuckBeat(last, 0x00001000UL, 1) == Beat::Count);
    // The other core beat after millis() was read.
    for (auto& v : last) v = 500 * S;
    last[(uint8_t)Beat::Serial] = 500 * S + 1;
    CHECK(stuckBeat(last, 500 * S, 1) == Beat::Count);
  }

  CHECK(strcmp(beatName(Beat::Portal), "Portal") == 0);
  CHECK(beatFromTaskName("SerialCmd") == Beat::Serial);
  CHECK(beatFromTaskName("Ports") == Beat::Ports);
  CHECK(beatFromTaskName("IDLE0") == Beat::Count);
  CHECK(beatFromTaskName(nullptr) == Beat::Count);

  {
    Beat b;
    for (uint8_t i = 0; i < (uint8_t)Beat::Count; i++) {
      CHECK(resolveResetCause(ResetCause::Watchdog, resetMark(ResetCause::Watchdog, (Beat)i), b) ==
            ResetCause::Watchdog && b == (Beat)i);
    }
    // loop() hung, or a fault before its handler wrote.
    CHECK(resolveResetCause(ResetCause::Watchdog, 0, b) == ResetCause::Watchdog && b == Beat::Count);
    CHECK(resolveResetCause(ResetCause::Watchdog, 0x6ab73121, b) == ResetCause::Watchdog && b == Beat::Count);
    CHECK(resolveResetCause(ResetCause::Watchdog, resetMark(ResetCause::Crash, Beat::Portal), b) ==
          ResetCause::Watchdog && b == Beat::Count);
  }

  {
    Beat b;
    CHECK(resolveResetCause(ResetCause::Restart, resetMark(ResetCause::Crash, Beat::Portal), b) ==
          ResetCause::Crash && b == Beat::Portal);
    CHECK(resolveResetCause(ResetCause::Restart, resetMark(ResetCause::StackOverflow, Beat::Battery), b) ==
          ResetCause::StackOverflow && b == Beat::Battery);
    CHECK(resolveResetCause(ResetCause::Restart, resetMark(ResetCause::OutOfMemory, Beat::Count), b) ==
          ResetCause::OutOfMemory && b == Beat::Count);
    CHECK(resolveResetCause(ResetCause::Restart, 0, b) == ResetCause::Restart && b == Beat::Count);
    // A power-up clears the register.
    CHECK(resolveResetCause(ResetCause::Power, resetMark(ResetCause::Crash, Beat::Portal), b) ==
          ResetCause::Power && b == Beat::Count);
    CHECK(resolveResetCause(ResetCause::Restart, resetMark(ResetCause::Watchdog, Beat::Portal), b) ==
          ResetCause::Restart);
    CHECK(resolveResetCause(ResetCause::Brownout, 0, b) == ResetCause::Brownout);
  }

  // Abnormal resets only.
  {
    EventCategory c;
    CHECK(resetLogCategory(ResetCause::Watchdog, Beat::Charge, c) && c == EventCategory::WatchdogCharge);
    CHECK(resetLogCategory(ResetCause::Watchdog, Beat::FlashLog, c) && c == EventCategory::WatchdogFlashLog);
    CHECK(resetLogCategory(ResetCause::Watchdog, Beat::Ports, c) && c == EventCategory::WatchdogPorts);
    CHECK(resetLogCategory(ResetCause::Watchdog, Beat::Count, c) && c == EventCategory::Watchdog);
    CHECK(resetLogCategory(ResetCause::Crash, Beat::Portal, c) && c == EventCategory::Crash);
    CHECK(resetLogCategory(ResetCause::StackOverflow, Beat::Count, c) && c == EventCategory::StackOverflow);
    CHECK(resetLogCategory(ResetCause::OutOfMemory, Beat::Count, c) && c == EventCategory::OutOfMemory);
    CHECK(resetLogCategory(ResetCause::Brownout, Beat::Count, c) && c == EventCategory::Brownout);
    CHECK(!resetLogCategory(ResetCause::Power, Beat::Count, c));
    CHECK(!resetLogCategory(ResetCause::Restart, Beat::Count, c));
    CHECK(!resetLogCategory(ResetCause::RunPin, Beat::Count, c));
    for (uint8_t i = 0; i < (uint8_t)ResetCause::Count; i++) CHECK(strlen(resetCauseName((ResetCause)i)) > 0);
  }

  CHECK(strcmp(categoryGroup(EventCategory::SensorError), "hardware") == 0);
  CHECK(strcmp(categoryGroup(EventCategory::Brownout), "hardware") == 0);
  CHECK(strcmp(categoryGroup(EventCategory::ColdBlock), "battery") == 0);
  CHECK(strcmp(categoryGroup(EventCategory::ChargeWhileBlocked), "battery") == 0);
  for (uint8_t i = 0; i < (uint8_t)ResetCause::Count; i++) {
    EventCategory c;
    if (resetLogCategory((ResetCause)i, Beat::Portal, c) && (ResetCause)i != ResetCause::Brownout) {
      CHECK(strcmp(categoryGroup(c), "firmware") == 0);
    }
  }

  for (int i = 0; i < 256; i++) CHECK(isResetEvent((EventCategory)i) == (i >= 8 && i <= 19));

  CHECK(programReset(ResetCause::Crash) && programReset(ResetCause::Watchdog));
  CHECK(!programReset(ResetCause::Brownout) && !programReset(ResetCause::Restart));
  CHECK(streakFromScratch(streakMark(2)) == 2 && streakFromScratch(0) == 0 && streakFromScratch(0x12345602) == 0);
  CHECK(!firmwareAlarmDue(2, 2) && firmwareAlarmDue(3, 0) && firmwareAlarmDue(0, 3));
  CHECK(countsForFirmwareAlarm(EventCategory::Crash) && countsForFirmwareAlarm(EventCategory::WatchdogPortal));
  CHECK(!countsForFirmwareAlarm(EventCategory::FirmwareAlarmAck));
  CHECK(!countsForFirmwareAlarm(EventCategory::Brownout) && !countsForFirmwareAlarm(EventCategory::SensorError));
  CHECK(strcmp(categoryGroup(EventCategory::FirmwareAlarmAck), "firmware") == 0);

  // Once an hour.
  {
    const uint32_t T0 = 1700000000UL;
    EventCategory c = EventCategory::Crash;
    CHECK(resetWorthLogging(c, false, EventCategory::Crash, 0, T0, true));        // empty log
    CHECK(!resetWorthLogging(c, true, EventCategory::Crash, T0, T0 + 600, true));
    CHECK(resetWorthLogging(c, true, EventCategory::Crash, T0, T0 + 3600, true));
    CHECK(resetWorthLogging(c, true, EventCategory::ColdBlock, T0, T0 + 60, true));
    CHECK(!resetWorthLogging(c, true, EventCategory::Crash, 0, 0, false));         // no clock: once
    CHECK(!resetWorthLogging(c, true, EventCategory::Crash, T0, 0, false));
  }

  // 1875 is ours, 0x1000 the power-up value.
  CHECK(inaKeptPower(true, 1875, 1875));                       // ran on
  CHECK(!inaKeptPower(true, INA228_SHUNT_CAL_POR, 1875));      // was unpowered
  CHECK(!inaKeptPower(true, 3750, 1875));                      // another calibration
  CHECK(!inaKeptPower(false, 1875, 1875));                     // bus error
  CHECK(!inaKeptPower(true, INA228_SHUNT_CAL_POR, INA228_SHUNT_CAL_POR));

  CHECK(counterContinues(SocSave::Handoff, true, true));
  CHECK(counterContinues(SocSave::Register, true, true));
  CHECK(!counterContinues(SocSave::Register, true, false));    // INA228 unpowered
  CHECK(!counterContinues(SocSave::Handoff, true, false));     // even right after a handoff
  CHECK(!counterContinues(SocSave::Plain, true, true));        // no register stored
  CHECK(!counterContinues(SocSave::Register, false, true));    // a boot in between

  TEST_MAIN_END();
}
