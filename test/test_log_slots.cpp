#include "../t4rryos/src/logic/LogSlots.h"

#include "test_framework.h"

int main() {
  static bool used[LOG_CAPACITY] = {};
  for (uint32_t id = 0; id < (uint32_t)LOG_CAPACITY; id++) {
    int slot = logSegment(id) * LOG_SEGMENT_RECORDS + logIndex(id);
    CHECK(!used[slot]);
    used[slot] = true;
    CHECK(logSegment(id + LOG_CAPACITY) == logSegment(id));
    CHECK(logIndex(id + LOG_CAPACITY) == logIndex(id));
  }
  CHECK(logSegment(LOG_CAPACITY - 1) == LOG_CAPACITY / LOG_SEGMENT_RECORDS - 1);

  CHECK(isOldLogSlot("07ff.bin"));
  CHECK(isOldLogSlot("0000.bin"));
  CHECK(!isOldLogSlot("meta.bin"));
  CHECK(!isOldLogSlot("s00.bin"));
  CHECK(!isOldLogSlot("07FF.bin"));

  TEST_MAIN_END();
}
