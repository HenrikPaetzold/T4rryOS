#pragma once

#include <Arduino.h>

#include "../Config.h"

// Charging ends these, a press does not.
const uint8_t FAULT_RESERVE = 0x40;
const uint8_t FAULT_CUTOFF  = 0x80;
const uint8_t FAULTS_CHARGE = FAULT_RESERVE | FAULT_CUTOFF;
// Limited by TripReminder.
const uint8_t FAULT_TRIP_SOON = 0x10;
const uint8_t FAULT_TRIP_OVER = 0x20;
const uint8_t FAULTS_TRIP = FAULT_TRIP_SOON | FAULT_TRIP_OVER;

// setMin: feature faults intervalMin
inline uint16_t faultChimeMin(uint8_t due, uint16_t setMin) {
  return (due & FAULTS_TRIP) && setMin > TRIP_INTERVAL_MIN ? TRIP_INTERVAL_MIN : setMin;
}

// One bit per kind. A press silences the other standing ones; new or returning ones sound again.
struct FaultAck {
  uint8_t acked = 0;
  uint8_t last = 0;

  uint8_t due(uint8_t standing) {
    acked &= standing;
    return standing & ~acked;
  }
  // True when a kind is due that was not at the last call.
  bool joined(uint8_t due) {
    bool fresh = (due & ~last) != 0;
    last = due;
    return fresh;
  }
  void ack(uint8_t standing) { acked |= standing & ~FAULTS_CHARGE; }
};
