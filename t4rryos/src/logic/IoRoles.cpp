#include "IoRoles.h"

#include "../Config.h"

const char* ioRoleName(IoRole r) {
  static const char* const kIoRoleNames[] = {"none", "charge_other", "charge_engine", "loads", "alarm", "voltage", "contact"};
  static_assert(sizeof(kIoRoleNames) / sizeof(kIoRoleNames[0]) == (size_t)IoRole::Count, "one name per role");
  return r < IoRole::Count ? kIoRoleNames[(uint8_t)r] : "none";
}

const char* ioFaultName(IoFault f) {
  switch (f) {
    case IoFault::Overload: return "overload";
    case IoFault::NoLoad:   return "noload";
    default:                return "none";
  }
}

void IoPort::readVolts(float v) {
  s_.volts = v;
  readLevel(v >= IO_HIGH_V || (s_.high && v >= IO_LOW_V));
}

void IoPort::readLevel(bool high) {
  s_.high = high;
  IoFault f = IoFault::None;
  if (output() && s_.role != IoRole::None) {
    if (s_.on && high) f = IoFault::Overload;
    else if (!s_.on && !high) f = IoFault::NoLoad;
  }
  if (f == seen_) s_.fault = f;   // twice in a row
  seen_ = f;
}

bool IoPort::drive(const IoDemand& d, bool forced, uint32_t now, unsigned long minOffMs) {
  unsigned long wait = 0;
  bool on = false;
  switch (s_.role) {
    case IoRole::ChargeOther:
      on = guardOutput(guard_, d.charge, now, minOffMs, wait);
      break;
    case IoRole::ChargeEngine:
      on = guardOutput(guard_, d.charge && d.ignition, now, minOffMs, wait);
      break;
    case IoRole::Loads:
      on = d.loads;
      break;
    case IoRole::Alarm:
      on = d.alarm;
      break;
    default:
      break;
  }
  s_.on = on || (forced && output());
  s_.waitMs = wait;
  return s_.on;
}
