#pragma once

#include <stdint.h>

#include "Bcd.h"
#include "CivilTime.h"

// NXP data sheet rev. 11.1, tables 4 to 17
const uint8_t PCF8563_REG_COUNT = 9;

const uint8_t PCF8563_TEST1   = 0x80;   // external clock
const uint8_t PCF8563_STOP    = 0x20;   // clock halted
const uint8_t PCF8563_VL      = 0x80;   // supply was too low; set at power-on
const uint8_t PCF8563_CENTURY = 0x80;   // 0 = 20xx

const uint8_t PCF8563_REG_CLKOUT = 0x0D;
const uint8_t PCF8563_CLKOUT_OFF = 0x00;   // FE is set after power-on

// False when the time is lost or the clock halted.
inline bool pcf8563Decode(const uint8_t* r, CivilTime& t) {
  if (r[0] & (PCF8563_TEST1 | PCF8563_STOP)) return false;
  if (r[2] & PCF8563_VL) return false;
  t.second = fromBcd(r[2] & 0x7F);
  t.minute = fromBcd(r[3] & 0x7F);
  t.hour   = fromBcd(r[4] & 0x3F);
  t.day    = fromBcd(r[5] & 0x3F);
  t.month  = fromBcd(r[7] & 0x1F);
  t.year   = 2000 + fromBcd(r[8]) + ((r[7] & PCF8563_CENTURY) ? 100 : 0);
  return true;
}

// False outside 2000-2099.
inline bool pcf8563Encode(const CivilTime& t, uint8_t* r) {
  if (t.year < 2000 || t.year > 2099) return false;
  r[0] = 0;
  r[1] = 0;
  r[2] = toBcd(t.second);
  r[3] = toBcd(t.minute);
  r[4] = toBcd(t.hour);
  r[5] = toBcd(t.day);
  r[6] = 0;
  r[7] = toBcd(t.month);
  r[8] = toBcd((uint8_t)(t.year - 2000));
  return true;
}
