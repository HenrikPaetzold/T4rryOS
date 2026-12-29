#include <cstring>
#include <initializer_list>

#include "../t4rryos/src/logic/ChargeLogic.cpp"
#include "../t4rryos/src/logic/IoRoles.cpp"

#include "test_framework.h"

static const unsigned long kMinOff = 300000;

static IoDemand demand(bool charge, bool ignition) {
  IoDemand d;
  d.charge = charge;
  d.ignition = ignition;
  return d;
}

int main() {
  {
    IoPort p(IoRole::ChargeOther);
    CHECK(!p.state().on);
    CHECK(!p.drive(demand(false, true), false, 1000, kMinOff));
    CHECK(p.drive(demand(true, false), false, 2000, kMinOff));
    CHECK(!p.drive(demand(false, false), false, 3000, kMinOff));
    CHECK(!p.drive(demand(true, false), false, 4000, kMinOff));
    CHECK(p.state().waitMs == kMinOff - 1000);
    CHECK(p.drive(demand(true, false), false, 3000 + kMinOff, kMinOff));
  }
  {
    IoPort p(IoRole::ChargeEngine);
    CHECK(!p.drive(demand(true, false), false, 1000, kMinOff));
    CHECK(!p.drive(demand(false, true), false, 1000, kMinOff));
    CHECK(p.drive(demand(true, true), false, 1000, kMinOff));
  }

  {
    IoPort p(IoRole::Alarm);
    IoDemand d;
    CHECK(!p.drive(d, false, 1000, kMinOff));
    d.alarm = true;
    CHECK(p.drive(d, false, 2000, kMinOff));
    d.alarm = false;
    CHECK(!p.drive(d, false, 3000, kMinOff));
    d.alarm = true;
    CHECK(p.drive(d, false, 4000, kMinOff));
  }

  {
    IoPort p(IoRole::Loads);
    IoDemand d;
    CHECK(!p.drive(d, false, 1000, kMinOff));
    d.loads = true;
    CHECK(p.drive(d, false, 2000, kMinOff));
  }

  for (IoRole r : {IoRole::Voltage, IoRole::Contact}) {
    IoPort p(r);
    CHECK(!p.output());
    CHECK(!p.drive(demand(true, true), true, 1000, kMinOff));
  }
  {
    IoPort p(IoRole::None);
    CHECK(!p.drive(demand(true, true), false, 1000, kMinOff));
    CHECK(p.drive(demand(false, false), true, 1000, kMinOff));
    CHECK(!p.drive(demand(false, false), false, 2000, kMinOff));   // no hold after a forced switch
  }

  // Level with hysteresis.
  {
    IoPort p(IoRole::Voltage);
    p.readVolts(IO_HIGH_V - 0.1f);
    CHECK(!p.state().high);
    p.readVolts(12.6f);
    CHECK(p.state().high && p.state().volts == 12.6f);
    p.readVolts(IO_LOW_V + 0.1f);
    CHECK(p.state().high);
    p.readVolts(0.0f);
    CHECK(!p.state().high && p.state().fault == IoFault::None);
  }

  // A fault needs two readings in a row.
  {
    IoPort p(IoRole::ChargeOther);
    p.readLevel(true);
    p.readLevel(true);
    CHECK(p.state().fault == IoFault::None);
    p.drive(demand(true, false), false, 1000, kMinOff);
    p.readLevel(true);
    CHECK(p.state().fault == IoFault::None);
    p.readLevel(true);
    CHECK(p.state().fault == IoFault::Overload);
    CHECK(p.drive(demand(true, false), false, 2000, kMinOff));     // stays on: the driver limits
    p.readLevel(false);
    p.readLevel(false);
    CHECK(p.state().fault == IoFault::None);
    p.drive(demand(false, false), false, 3000, kMinOff);
    p.readLevel(false);
    p.readLevel(false);
    CHECK(p.state().fault == IoFault::NoLoad);
  }
  {
    IoPort p(IoRole::None);
    p.readLevel(false);
    p.readLevel(false);
    CHECK(p.state().fault == IoFault::None);
  }

  CHECK(strcmp(ioRoleName(IoRole::ChargeEngine), "charge_engine") == 0);
  CHECK(strcmp(ioRoleName(IoRole::Contact), "contact") == 0);

  TEST_MAIN_END();
}
