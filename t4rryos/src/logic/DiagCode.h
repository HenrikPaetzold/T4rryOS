#pragma once

#include <Arduino.h>

#include "EventCategory.h"

// First digit: 1 INA228, 2 temperature and supply, 3 flash, 4 clock, 5 firmware,
// 6 portal and console, 7 connectors, 9 info. Append only; listed in documentation.md.
enum class DiagCode : uint16_t {
  InaRead        = 101,
  InaLost        = 102,
  InaConfig      = 103,
  CounterStart   = 104,
  StepRejected   = 105,
  SocFile        = 106,
  DriftSample    = 107,
  DriftCharged   = 108,
  DriftFit       = 109,
  FullSync       = 110,
  OcvCheck       = 111,
  OcvReinit      = 112,
  SocImplausible = 113,
  SocSet         = 114,
  BatteryLow     = 115,
  SocUnsynced    = 116,
  SocClamped     = 117,
  BpWarning      = 118,
  CurrentHigh    = 119,
  InaChip        = 120,

  TempRead       = 201,
  SensorError    = 202,
  HighTemp       = 203,
  ColdBlock      = 204,
  ChargeWhileBlocked = 210,
  BypassClosed   = 211,
  ChargeOutput   = 212,
  Brownout       = 230,

  FsWrite        = 301,
  FsRead         = 302,
  FsMount        = 303,
  FsFull         = 304,

  RtcRead        = 401,
  RtcMissing     = 402,
  RtcWrite       = 403,
  ClockJump      = 404,
  RtcChip        = 405,

  Watchdog       = 501,
  Crash          = 502,
  StackLow       = 503,
  HeapLow        = 504,
  QueueFull      = 505,
  SlowLoop       = 506,
  StackOverflow  = 507,
  OutOfMemory    = 508,
  FirmwareAlarm  = 511,

  ApFailed       = 601,
  MdnsFailed     = 602,
  DumpTimeout    = 603,
  PinWrong       = 604,
  HandoffFailed  = 605,

  CanChip        = 701,
  IoOutput       = 702,
  IoOverload     = 703,
  IoNoLoad       = 704,
  AdaptersOff    = 705,

  Boot           = 901,
  LogCleared     = 902,
  ClockSet       = 903,
  Health         = 904,
  RestartPlanned = 905,
  FactoryReset   = 906,
  FirmwareAlarmAck = 907,
  LearnedForgotten = 908,
  DiagTableFull  = 909,
};

enum class DiagSeverity : uint8_t { Info = 0, Warn, Fault };

struct DiagCodeInfo {
  DiagCode code;
  const char* name;
  DiagSeverity severity;
  const char* a;
  const char* b;
};

extern const DiagCodeInfo DIAG_CODES[];
extern const int DIAG_CODE_COUNT;

// nullptr when unknown
const DiagCodeInfo* diagInfo(uint16_t code);
const char* diagSeverityName(DiagSeverity s);

DiagCode diagCodeFor(EventCategory c);

enum class DiagFile : uint8_t {
  Soc = 1, Config, Wifi, LogRecord, LogMeta, DiagRing, DiagSummary,
};

enum class DiagQueue : uint8_t {
  Diag = 1, LogRequest, SocPersist, LearnedUpdate, Chirp, SerialEvent,
};
