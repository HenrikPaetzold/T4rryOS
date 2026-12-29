#pragma once

#include <Arduino.h>

#include "../Config.h"
#include "DiagCode.h"


const int16_t DIAG_NONE16 = INT16_MIN;
const uint16_t DIAG_NO_VOLTAGE = 0xFFFF;

#pragma pack(push, 1)
struct DiagRecord {
  uint32_t seq;          // 0 = empty
  uint32_t unixTime;     // 0 without a clock
  uint32_t uptimeS;
  uint16_t bootId;
  uint16_t code;
  int32_t  a;
  int32_t  b;
  int16_t  socPermille;  // 0.1 %
  uint16_t voltageMv;
  int16_t  currentCa;    // 0.01 A, positive = into the battery
  int16_t  tempCc;       // 0.01 C
};

struct DiagSummaryRow {
  uint16_t code;         // 0 = free
  uint16_t firstBoot;
  uint16_t lastBoot;
  uint32_t count;
  uint32_t firstUnix;
  uint32_t lastUnix;
  int32_t  minA;
  int32_t  maxA;
  int32_t  lastA;
  int32_t  sumA;         // saturates
};

struct DiagBuild {
  uint16_t firstBoot;
  char     revision[46];
};

struct DiagSummary {
  uint32_t magic;
  DiagSummaryRow rows[DIAG_SUMMARY_ROWS];
  DiagBuild builds[DIAG_BUILDS];
};
#pragma pack(pop)

const uint32_t DIAG_RECORD_MAGIC = 0x44524331;    // 'DRC1'
const uint32_t DIAG_SUMMARY_MAGIC = 0x44534D31;   // 'DSM1'

struct DiagBudget {
  uint8_t  detailed[DIAG_SUMMARY_ROWS];
  uint32_t lastDetailS[DIAG_SUMMARY_ROWS];
};

struct DiagCount {
  bool detail;
  bool rowAdded;
  uint16_t code;
  int32_t a;
};

void diagSummaryClear(DiagSummary& s);
void diagBudgetClear(DiagBudget& b);

DiagCount diagCount(DiagSummary& s, DiagBudget& b, uint16_t code, int32_t a,
                    uint32_t unixTime, uint16_t bootId, uint32_t uptimeS);

bool diagNoteBuild(DiagSummary& s, const char* revision, uint16_t bootId);

inline int diagSegment(uint32_t seq) {
  return (int)(((seq - 1) / DIAG_SEGMENT_RECORDS) % DIAG_SEGMENTS);
}
inline int diagSlot(uint32_t seq) { return (int)((seq - 1) % DIAG_SEGMENT_RECORDS); }

// 0 when none.
uint32_t diagLastSeq(const DiagRecord* records, int count);

void diagCsvHeader(char* buf, size_t size, const char* revision, uint16_t bootId,
                   uint32_t unixTime, uint32_t uptimeS, uint32_t records);
void diagCsvBuild(char* buf, size_t size, const DiagBuild& b);
void diagCsvRow(char* buf, size_t size, const DiagSummaryRow& r);
void diagCsvRecord(char* buf, size_t size, const DiagRecord& r);

extern const char* const DIAG_CSV_COLUMNS[3];
