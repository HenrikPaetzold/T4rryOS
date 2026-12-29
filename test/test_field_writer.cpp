#include "../t4rryos/src/logic/FieldWriter.cpp"

#include <cmath>
#include <string>

#include "test_framework.h"

namespace {

void toString(void* ctx, const char* text) { *static_cast<std::string*>(ctx) += text; }

std::string json(void (*fill)(FieldWriter&)) {
  std::string out;
  FieldWriter w(toString, &out, true);
  w.begin();
  fill(w);
  w.end();
  return out;
}

std::string text(void (*fill)(FieldWriter&)) {
  std::string out;
  FieldWriter w(toString, &out, false);
  w.begin();
  fill(w);
  w.end();
  return out;
}

}

int main() {
  CHECK(json([](FieldWriter&) {}) == "{}");
  CHECK(json([](FieldWriter& w) { w.num("a", 62.44f, 1); }) == "{\"a\":62.4}");
  CHECK(json([](FieldWriter& w) {
          w.num("a", 1.0f, 2);
          w.integer("b", -3);
          w.boolean("c", true);
        }) == "{\"a\":1.00,\"b\":-3,\"c\":true}");

  // NaN is null, never "nan".
  CHECK(json([](FieldWriter& w) { w.num("v", NAN, 2); }) == "{\"v\":null}");
  CHECK(json([](FieldWriter& w) { w.null("v"); }) == "{\"v\":null}");

  // No signed zero.
  CHECK(json([](FieldWriter& w) { w.num("i", -0.001f, 2); }) == "{\"i\":0.00}");
  CHECK(json([](FieldWriter& w) { w.num("i", -0.5f, 1); }) == "{\"i\":-0.5}");

  CHECK(json([](FieldWriter& w) { w.text("s", "cold"); }) == "{\"s\":\"cold\"}");
  CHECK(json([](FieldWriter& w) { w.text("s", "a\"b\\c\n"); }) == "{\"s\":\"a\\\"b\\\\c\\u000a\"}");
  // Longer than one escape run (32 bytes)
  CHECK(json([](FieldWriter& w) { w.text("s", "0123456789012345678901234567890123456789"); }) ==
        "{\"s\":\"0123456789012345678901234567890123456789\"}");

  std::string t = text([](FieldWriter& w) {
    w.num("socPercent", 62.4f, 1);
    w.num("tempC", NAN, 1);
    w.boolean("synced", false);
  });
  CHECK(t == "socPercent            62.4\n"
             "tempC                 -\n"
             "synced                false\n");

  CHECK(json([](FieldWriter& w) { w.uinteger("t", 4294967295UL); }) == "{\"t\":4294967295}");

  TEST_MAIN_END();
}
