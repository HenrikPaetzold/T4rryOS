#include <cstring>
#include <string>

#include "../t4rryos/src/adapters/victron.cpp"
#include "../t4rryos/src/logic/VeDirect.cpp"

#include "test_framework.h"

// CR LF label TAB value, then the checksum
static std::string block(std::initializer_list<std::pair<const char*, const char*>> fields) {
  std::string s;
  for (const auto& f : fields) s += std::string("\r\n") + f.first + "\t" + f.second;
  s += "\r\nChecksum\t";
  uint8_t sum = 0;
  for (char c : s) sum += (uint8_t)c;
  s += (char)(uint8_t)(0 - sum);
  return s;
}

static int feed(VeDirect& p, const std::string& s) {
  int n = 0;
  for (char c : s) n += p.feed((uint8_t)c);
  return n;
}

static void receive(Readings& out, const std::string& s, uint32_t ms) {
  out.now(ms);
  for (char c : s) victronAdapter.onByte(0, (uint8_t)c, ms, out);
}

static bool near(float a, float b) { return fabsf(a - b) < 0.0005f; }

int main() {
  const std::string mppt = block({{"PID", "0xA053"}, {"V", "13240"}, {"I", "6400"}, {"PPV", "87"},
                                  {"CS", "3"}, {"ERR", "0"}, {"H20", "42"}});
  {
    VeDirect p;
    CHECK(feed(p, mppt) == 1);
    CHECK(p.value("PPV") && strcmp(p.value("PPV"), "87") == 0);
    CHECK(p.value("SOC") == nullptr);
    CHECK(feed(p, mppt + mppt) == 2);
  }
  for (size_t i = 0; i < mppt.size(); i++) {
    VeDirect p;
    std::string bad = mppt;
    bad[i] ^= 0x01;
    CHECK(feed(p, bad) == 0);
    CHECK(feed(p, mppt + mppt) >= 1);
  }
  for (size_t i = 1; i < mppt.size(); i++) {
    VeDirect p;
    CHECK(feed(p, mppt.substr(i) + mppt + mppt) >= 1);
    CHECK(p.value("PPV") && strcmp(p.value("PPV"), "87") == 0);
    VeDirect q;
    CHECK(feed(q, mppt.substr(0, i) + mppt + mppt) >= 1);
  }
  // HEX message anywhere but before the checksum byte
  for (size_t i = 0; i + 1 < mppt.size(); i++) {
    VeDirect p;
    CHECK(feed(p, mppt.substr(0, i) + ":A0102000543\n" + mppt.substr(i)) == 1);
    CHECK(p.value("H20") && strcmp(p.value("H20"), "42") == 0);
  }
  // Checksum byte that looks like something else
  {
    int seen = 0;
    for (int n = 0; n < 256; n++) {
      std::string v = std::to_string(n);
      std::string s = block({{"V", v.c_str()}, {"SER#", v.c_str()}});
      if (strchr(":\r\n\t", s.back()) && s.back()) seen++;
      VeDirect p;
      CHECK(feed(p, s + mppt) == 2);
    }
    CHECK(seen > 0);
  }
  // Too long: dropped, nothing overwritten
  {
    VeDirect p;
    CHECK(feed(p, block({{"V", std::string(40, '1').c_str()}})) == 0);
    CHECK(feed(p, block({{"TOOLONGLABEL", "1"}})) == 0);
    std::string many;
    for (int i = 0; i < 300; i++) many += "\r\nV\t1";
    CHECK(feed(p, many) == 0);
    CHECK(feed(p, mppt + mppt) >= 1);
  }

  // Readings.
  {
    Readings r;
    for (uint8_t i = 0; i < READINGS_MAX; i++) CHECK(isnan(r.value(i)));
    receive(r, mppt, 1000);
    CHECK(r.value(0) == 87.0f && near(r.value(2), 13.24f) && near(r.value(3), 6.4f) && near(r.value(7), 0.42f));
    CHECK(strcmp(readingText(kReadings[CS], r.value(CS)), "Bulk") == 0);
    CHECK(readingText(kReadings[0], 87.0f) == nullptr);
    CHECK(isnan(r.value(4)) && isnan(r.value(ERR)));
    r.now(1000 + READING_STALE_MS - 1);
    CHECK(r.value(0) == 87.0f);
    r.now(1000 + READING_STALE_MS);
    CHECK(isnan(r.value(0)));

    receive(r, block({{"CS", "2"}, {"ERR", "18"}}), 20000);
    CHECK(r.value(ERR) == 18.0f && strcmp(readingText(kReadings[CS], r.value(CS)), "Fehler") == 0);
    receive(r, block({{"CS", "252"}, {"ERR", "0"}}), 21000);
    CHECK(isnan(r.value(ERR)) && strcmp(readingText(kReadings[CS], r.value(CS)), "extern") == 0);
    receive(r, block({{"CS", "77"}}), 22000);
    CHECK(isnan(r.value(CS)));
  }
  // Two blocks, "---" while unknown
  {
    Readings r;
    receive(r, block({{"V", "13310"}, {"I", "-4200"}, {"P", "-56"}, {"SOC", "876"}}), 1000);
    receive(r, block({{"H1", "-55432"}, {"H2", "0"}}), 1500);
    CHECK(near(r.value(3), -4.2f) && near(r.value(4), 87.6f) && r.value(1) == -56.0f);
    receive(r, block({{"SOC", "---"}}), 2000);
    CHECK(isnan(r.value(4)) && near(r.value(3), -4.2f));
  }
  {
    Readings r;
    r.set(READINGS_MAX, 1.0f);
    r.set(0, 1.0f);
    r.clear(0);
    CHECK(isnan(r.value(0)));
    CHECK(readingText(kReadings[CS], 200.0f) == nullptr && readingText(kReadings[CS], NAN) == nullptr);
  }

  TEST_MAIN_END();
}
