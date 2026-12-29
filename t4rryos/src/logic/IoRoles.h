#pragma once

#include <Arduino.h>
#include <math.h>

#include "ChargeLogic.h"

// Names as in t4rryos.conf.
enum class IoRole : uint8_t { None, ChargeOther, ChargeEngine, Loads, Alarm, Voltage, Contact, Count };
const char* ioRoleName(IoRole r);

const uint8_t IO_COUNT = 4;

enum class IoFault : uint8_t { None, Overload, NoLoad };
const char* ioFaultName(IoFault f);

struct IoDemand {
  bool charge = false;     // temperature and storage target
  bool ignition = false;
  bool loads = false;
  bool alarm = false;      // the critical alarm, unmuted
};

struct IoPortState {
  IoRole role = IoRole::None;
  bool on = false;
  bool high = false;       // terminal at 12 V
  float volts = NAN;       // NAN: digital input
  IoFault fault = IoFault::None;
  uint32_t waitMs = 0;
};

class IoPort {
 public:
  explicit IoPort(IoRole role) { s_.role = role; }

  // Before drive(): the level belongs to the last output state.
  void readVolts(float v);
  void readLevel(bool high);

  bool drive(const IoDemand& d, bool forced, uint32_t now, unsigned long minOffMs);

  bool output() const { return s_.role != IoRole::Voltage && s_.role != IoRole::Contact; }
  const IoPortState& state() const { return s_; }

 private:
  IoPortState s_;
  OutputGuardState guard_;
  IoFault seen_ = IoFault::None;
};
