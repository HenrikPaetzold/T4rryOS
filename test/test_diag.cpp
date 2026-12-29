#include "../t4rryos/src/logic/DiagCode.cpp"
#include "../t4rryos/src/logic/DiagStore.cpp"

#include <cstring>

#include "test_framework.h"

int main() {
  static DiagSummary s;
  static DiagBudget b;

  // Texts must be CSV-safe.
  {
    for (int i = 0; i < DIAG_CODE_COUNT; i++) {
      const DiagCodeInfo& c = DIAG_CODES[i];
      int group = (int)c.code / 100;
      CHECK(group == 1 || group == 2 || group == 3 || group == 4 || group == 5 ||
            group == 6 || group == 7 || group == 9);
      for (int k = i + 1; k < DIAG_CODE_COUNT; k++) CHECK(DIAG_CODES[k].code != c.code);
      const char* texts[] = {c.name, c.a, c.b};
      for (const char* t : texts) CHECK(strchr(t, ',') == nullptr && strchr(t, '"') == nullptr);
      CHECK(diagInfo((uint16_t)c.code) == &c);
    }
    CHECK(diagInfo(999) == nullptr);
    CHECK(DIAG_CODE_COUNT < DIAG_SUMMARY_ROWS);
  }

  // Part of the file layout.
  CHECK(sizeof(DiagRecord) == 32);
  CHECK(DIAG_SEGMENT_RECORDS * sizeof(DiagRecord) == 4096);

  {
    diagSummaryClear(s);
    diagBudgetClear(b);
    int detailed = 0;
    for (int i = 0; i < 100; i++) {
      DiagCount c = diagCount(s, b, 101, i, 0, 1, 10);
      if (c.detail) detailed++;
      CHECK(c.rowAdded == (i == 0));
    }
    CHECK(detailed == DIAG_DETAIL_PER_BOOT);
    CHECK(diagCount(s, b, 101, 5, 0, 1, 10 + DIAG_DETAIL_REPEAT_S).detail);
    CHECK(!diagCount(s, b, 101, 5, 0, 1, 11 + DIAG_DETAIL_REPEAT_S).detail);
    const DiagSummaryRow& r = s.rows[0];
    CHECK(r.code == 101 && r.count == 102);
    CHECK(r.minA == 0 && r.maxA == 99 && r.lastA == 5);
    CHECK(r.sumA == 4950 + 10);
  }

  // DIAG_DETAIL_PER_BOOT, then one per interval
  {
    CHECK(diagCount(s, b, 301, -1, 0, 1, 20).detail);
    diagBudgetClear(b);   // next boot
    CHECK(diagCount(s, b, 101, 1, 0, 2, 0).detail);
  }

  // Counted under DiagTableFull, with the code as a.
  {
    diagSummaryClear(s);
    diagBudgetClear(b);
    for (int i = 0; i < DIAG_SUMMARY_ROWS - 1; i++) diagCount(s, b, 1000 + i, 0, 0, 1, 0);
    DiagCount c = diagCount(s, b, 101, 7, 0, 1, 0);
    CHECK(c.code == (uint16_t)DiagCode::DiagTableFull && c.a == 101);
    CHECK(s.rows[DIAG_SUMMARY_ROWS - 1].code == (uint16_t)DiagCode::DiagTableFull);
    CHECK(diagCount(s, b, 102, 0, 0, 1, 0).code == (uint16_t)DiagCode::DiagTableFull);
    CHECK(s.rows[DIAG_SUMMARY_ROWS - 1].count == 2);
  }

  {
    diagSummaryClear(s);
    diagBudgetClear(b);
    diagCount(s, b, 117, INT32_MAX, 0, 1, 0);
    diagCount(s, b, 117, INT32_MAX, 0, 1, 0);
    CHECK(s.rows[0].sumA == INT32_MAX);
  }

  // The oldest build gives way.
  {
    diagSummaryClear(s);
    CHECK(diagNoteBuild(s, "v1", 1));
    CHECK(!diagNoteBuild(s, "v1", 2));
    for (int i = 0; i < DIAG_BUILDS; i++) {
      char rev[8];
      snprintf(rev, sizeof(rev), "w%d", i);
      CHECK(diagNoteBuild(s, rev, 3 + i));
    }
    for (int i = 0; i < DIAG_BUILDS; i++) CHECK(strcmp(s.builds[i].revision, "v1") != 0);
    CHECK(strcmp(s.builds[DIAG_BUILDS - 1].revision, "w7") == 0);
  }

  {
    CHECK(diagSegment(1) == 0 && diagSlot(1) == 0);
    CHECK(diagSegment(DIAG_SEGMENT_RECORDS + 1) == 1 && diagSlot(DIAG_SEGMENT_RECORDS + 1) == 0);
    CHECK(diagSegment(DIAG_SEGMENTS * DIAG_SEGMENT_RECORDS + 1) == 0);
    DiagRecord seg[3] = {};
    seg[0].seq = 4097;
    seg[1].seq = 4098;
    seg[2].seq = 7;   // not its slot: torn or stale
    CHECK(diagLastSeq(seg, 3) == 4098);
    CHECK(diagLastSeq(seg, 0) == 0);
  }

  // Missing readings are empty fields.
  {
    char line[256];
    DiagRecord r = {};
    r.seq = 3; r.code = 101; r.a = 4; r.b = 2;
    r.socPermille = DIAG_NONE16; r.voltageMv = 13250; r.currentCa = -150; r.tempCc = DIAG_NONE16;
    diagCsvRecord(line, sizeof(line), r);
    CHECK(strcmp(line, "rec,3,0,0,0,101,INA_READ,warn,4,2,,13.250,-1.50,") == 0);

    auto commas = [](const char* t) { int n = 0; for (; *t; t++) n += *t == ','; return n; };
    CHECK(commas(line) == commas(DIAG_CSV_COLUMNS[2]));
    DiagSummaryRow row = {};
    row.code = 105;
    diagCsvRow(line, sizeof(line), row);
    CHECK(commas(line) == commas(DIAG_CSV_COLUMNS[1]));
    DiagBuild bd = {};
    strcpy(bd.revision, "v0.1");
    diagCsvBuild(line, sizeof(line), bd);
    CHECK(commas(line) == commas(DIAG_CSV_COLUMNS[0]));
  }

  {
    for (uint8_t c = 1; c <= (uint8_t)EventCategory::FirmwareAlarmAck; c++) {
      CHECK(diagInfo((uint16_t)diagCodeFor((EventCategory)c)) != nullptr);
    }
  }

  TEST_MAIN_END();
}
