#pragma once

#include <Arduino.h>

// Stored on flash: append only.
enum class EventCategory : uint8_t {
  SensorError = 1,
  HighTemp    = 2,
  ColdBlock   = 3,
  BatteryLow  = 4,
  SocUnsynced = 5,
  ChargeWhileBlocked = 6,
  SocImplausible = 7,
  WatchdogCharge   = 8,
  WatchdogBattery  = 9,
  WatchdogPortal   = 10,
  WatchdogSerial   = 11,
  WatchdogFlashLog = 12,
  Watchdog         = 13,   // loop(), or no task known
  Crash            = 14,   // HardFault, panic
  StackOverflow    = 15,
  OutOfMemory      = 16,
  Brownout         = 17,
  FirmwareAlarmAck = 18,
  WatchdogPorts    = 19,
};

// Clearing one needs presses at the device.
inline bool isCriticalEvent(EventCategory c) {
  switch (c) {
    case EventCategory::SensorError:
    case EventCategory::ChargeWhileBlocked:
    case EventCategory::WatchdogCharge:
    case EventCategory::WatchdogBattery:
    case EventCategory::WatchdogPortal:
    case EventCategory::WatchdogSerial:
    case EventCategory::WatchdogFlashLog:
    case EventCategory::WatchdogPorts:
    case EventCategory::Watchdog:
    case EventCategory::Crash:
    case EventCategory::StackOverflow:
    case EventCategory::OutOfMemory:
      return true;
    default:
      return false;
  }
}

inline bool isResetEvent(EventCategory c) {
  return (c >= EventCategory::WatchdogCharge && c <= EventCategory::FirmwareAlarmAck) ||
         c == EventCategory::WatchdogPorts;
}

inline const char* categoryGroup(EventCategory c) {
  switch (c) {
    case EventCategory::SensorError:
    case EventCategory::Brownout:
      return "hardware";
    case EventCategory::WatchdogCharge:
    case EventCategory::WatchdogBattery:
    case EventCategory::WatchdogPortal:
    case EventCategory::WatchdogSerial:
    case EventCategory::WatchdogFlashLog:
    case EventCategory::WatchdogPorts:
    case EventCategory::Watchdog:
    case EventCategory::Crash:
    case EventCategory::StackOverflow:
    case EventCategory::OutOfMemory:
    case EventCategory::FirmwareAlarmAck:
      return "firmware";
    default:
      return "battery";
  }
}
