#include "DiagStore.h"

#include <stdio.h>
#include <string.h>

const char* const DIAG_CSV_COLUMNS[3] = {
  "#build,first_boot,revision",
  ("#code,code,name,severity,count,first_unix,first_boot,last_unix,last_boot,"
   "min_a,max_a,last_a,sum_a,a_means,b_means"),
  "#rec,seq,unix,boot,uptime_s,code,name,severity,a,b,soc_pct,voltage_v,current_a,temp_c",
};

void diagSummaryClear(DiagSummary& s) {
  memset(&s, 0, sizeof(s));
  s.magic = DIAG_SUMMARY_MAGIC;
}

void diagBudgetClear(DiagBudget& b) { memset(&b, 0, sizeof(b)); }

namespace {

int findRow(const DiagSummary& s, uint16_t code) {
  for (int i = 0; i < DIAG_SUMMARY_ROWS; i++) {
    if (s.rows[i].code == code) return i;
  }
  return -1;
}

int32_t saturatingAdd(int32_t x, int32_t y) {
  int64_t r = (int64_t)x + y;
  if (r > INT32_MAX) return INT32_MAX;
  if (r < INT32_MIN) return INT32_MIN;
  return (int32_t)r;
}

}

DiagCount diagCount(DiagSummary& s, DiagBudget& b, uint16_t code, int32_t a,
                    uint32_t unixTime, uint16_t bootId, uint32_t uptimeS) {
  DiagCount out = {false, false, code, a};
  const uint16_t full = (uint16_t)DiagCode::DiagTableFull;

  int i = findRow(s, code);
  if (i < 0) {
    // The last row is for DiagTableFull.
    int limit = code == full ? DIAG_SUMMARY_ROWS : DIAG_SUMMARY_ROWS - 1;
    for (int k = 0; k < limit; k++) {
      if (s.rows[k].code == 0) { i = k; break; }
    }
    if (i < 0 && code != full) {
      return diagCount(s, b, full, (int32_t)code, unixTime, bootId, uptimeS);
    }
    if (i < 0) return out;
    DiagSummaryRow& r = s.rows[i];
    r.code = code;
    r.firstBoot = bootId;
    r.firstUnix = unixTime;
    r.minA = a;
    r.maxA = a;
    out.rowAdded = true;
  }

  DiagSummaryRow& r = s.rows[i];
  if (r.count < UINT32_MAX) r.count++;
  r.lastBoot = bootId;
  r.lastUnix = unixTime;
  if (r.firstUnix == 0) r.firstUnix = unixTime;
  if (a < r.minA) r.minA = a;
  if (a > r.maxA) r.maxA = a;
  r.lastA = a;
  r.sumA = saturatingAdd(r.sumA, a);

  if (b.detailed[i] < DIAG_DETAIL_PER_BOOT) {
    b.detailed[i]++;
    b.lastDetailS[i] = uptimeS;
    out.detail = true;
  } else if (uptimeS - b.lastDetailS[i] >= DIAG_DETAIL_REPEAT_S) {
    b.lastDetailS[i] = uptimeS;
    out.detail = true;
  }
  return out;
}

bool diagNoteBuild(DiagSummary& s, const char* revision, uint16_t bootId) {
  for (int i = 0; i < DIAG_BUILDS; i++) {
    if (s.builds[i].revision[0] != '\0' &&
        strncmp(s.builds[i].revision, revision, sizeof(s.builds[i].revision) - 1) == 0) {
      return false;
    }
  }
  memmove(&s.builds[0], &s.builds[1], sizeof(DiagBuild) * (DIAG_BUILDS - 1));
  DiagBuild& n = s.builds[DIAG_BUILDS - 1];
  memset(&n, 0, sizeof(n));
  n.firstBoot = bootId;
  strncpy(n.revision, revision, sizeof(n.revision) - 1);
  return true;
}

uint32_t diagLastSeq(const DiagRecord* records, int count) {
  uint32_t last = 0;
  for (int i = 0; i < count; i++) {
    uint32_t q = records[i].seq;
    if (q != 0 && diagSlot(q) == i && q > last) last = q;
  }
  return last;
}

void diagCsvHeader(char* buf, size_t size, const char* revision, uint16_t bootId,
                   uint32_t unixTime, uint32_t uptimeS, uint32_t records) {
  snprintf(buf, size, "# t4rry diag,firmware,%s,boot,%u,unix,%lu,uptime_s,%lu,records,%lu,capacity,%d",
           revision, (unsigned)bootId, (unsigned long)unixTime, (unsigned long)uptimeS,
           (unsigned long)records, DIAG_SEGMENTS * DIAG_SEGMENT_RECORDS);
}

void diagCsvBuild(char* buf, size_t size, const DiagBuild& b) {
  char rev[sizeof(b.revision) + 1] = {};
  memcpy(rev, b.revision, sizeof(b.revision));
  snprintf(buf, size, "build,%u,%s", (unsigned)b.firstBoot, rev);
}

void diagCsvRow(char* buf, size_t size, const DiagSummaryRow& r) {
  const DiagCodeInfo* info = diagInfo(r.code);
  snprintf(buf, size, "code,%u,%s,%s,%lu,%lu,%u,%lu,%u,%ld,%ld,%ld,%ld,%s,%s",
           (unsigned)r.code, info ? info->name : "UNKNOWN",
           info ? diagSeverityName(info->severity) : "",
           (unsigned long)r.count, (unsigned long)r.firstUnix, (unsigned)r.firstBoot,
           (unsigned long)r.lastUnix, (unsigned)r.lastBoot,
           (long)r.minA, (long)r.maxA, (long)r.lastA, (long)r.sumA,
           info ? info->a : "", info ? info->b : "");
}

void diagCsvRecord(char* buf, size_t size, const DiagRecord& r) {
  const DiagCodeInfo* info = diagInfo(r.code);
  char soc[12] = "", volt[12] = "", amp[12] = "", temp[12] = "";
  if (r.socPermille != DIAG_NONE16) snprintf(soc, sizeof(soc), "%.1f", r.socPermille / 10.0);
  if (r.voltageMv != DIAG_NO_VOLTAGE) snprintf(volt, sizeof(volt), "%.3f", r.voltageMv / 1000.0);
  if (r.currentCa != DIAG_NONE16) snprintf(amp, sizeof(amp), "%.2f", r.currentCa / 100.0);
  if (r.tempCc != DIAG_NONE16) snprintf(temp, sizeof(temp), "%.2f", r.tempCc / 100.0);
  snprintf(buf, size, "rec,%lu,%lu,%u,%lu,%u,%s,%s,%ld,%ld,%s,%s,%s,%s",
           (unsigned long)r.seq, (unsigned long)r.unixTime, (unsigned)r.bootId,
           (unsigned long)r.uptimeS, (unsigned)r.code, info ? info->name : "UNKNOWN",
           info ? diagSeverityName(info->severity) : "",
           (long)r.a, (long)r.b, soc, volt, amp, temp);
}
