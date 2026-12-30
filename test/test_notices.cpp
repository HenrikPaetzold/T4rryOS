#include "../t4rryos/src/logic/ChimePattern.cpp"
#include "../t4rryos/src/logic/Notices.cpp"

#include <string>

#include "test_framework.h"

namespace {

const uint32_t T0 = 1800000000UL;
const uint32_t MIN = 60000UL;

Settings trip(int days, uint32_t end) {
  Settings s;
  s.tripDays = days;
  s.tripEndUnix = end;
  return s;
}

NoticeFacts at(uint32_t now) {
  NoticeFacts f;
  f.nowUnix = now;
  return f;
}

std::string names(const Settings& s, const NoticeFacts& f) {
  char out[NOTICE_NAMES_LEN];
  noticeNames(out, s, f);
  return out;
}
std::string names(const Settings& s, uint32_t now) { return names(s, at(now)); }

// Chimes within the minutes, one tick each.
int run(NoticeChimes& c, uint32_t& ms, int minutes, bool heldBack = false, uint16_t maxMin = 60) {
  int n = 0;
  for (int i = 0; i < minutes; i++, ms += MIN) {
    Chime due = c.due(ms, maxMin);
    if (due == Chime::Count) continue;
    n++;
    c.sent(due, ms);
    if (!heldBack) c.heard(due);
  }
  return n;
}

}

int main() {
  {
    Settings s = trip(3, T0 + 3 * SECONDS_PER_DAY);
    uint32_t end = s.tripEndUnix;
    CHECK(names(s, T0) == "");
    CHECK(names(s, end - SECONDS_PER_DAY - 1) == "");
    CHECK(names(s, end - SECONDS_PER_DAY) == "tripSoon");
    CHECK(names(s, end - 1) == "tripSoon");
    CHECK(names(s, end) == "tripOver");
    CHECK(names(s, end + 200 * SECONDS_PER_DAY) == "tripOver");
    // + 1 day
    s.tripEndUnix += SECONDS_PER_DAY;
    CHECK(names(s, end - 100) == "");
  }
  // Ended by hand; planned for one day; no clock now or at the start.
  CHECK(names(trip(0, 0), T0) == "");
  CHECK(names(trip(1, T0 + 100), T0) == "");
  CHECK(names(trip(1, T0), T0) == "tripOver");
  CHECK(names(trip(3, T0), 0) == "");
  CHECK(names(trip(3, 0), T0) == "");

  // An answer ends its notice for good; the end still reports.
  for (const Notice& n : NOTICES) {
    CHECK(noticeByName(n.name) == &n);
    CHECK(chimePattern(n.chime).count > 0 && noticeUses(n.chime));
    CHECK(n.chimes == 0 || n.everyMin > 0);
  }
  CHECK(noticeByName("none") == nullptr);
  CHECK(!noticeUses(Chime::PortalUp));
  {
    Settings s = trip(3, T0 + 3600);
    NoticeFacts facts;
    noticeByName("tripSoon")->answer(s, facts);
    CHECK(names(s, T0) == "" && s.tripEndUnix == T0 + 3600);
    CHECK(names(s, T0 + 3600) == "tripOver");
    noticeByName("tripOver")->answer(s, facts);
    CHECK(names(s, T0 + 3600) == "" && s.tripDays == 0);
    // Ended by hand: stands without a chime until answered.
    s = trip(0, T0);
    CHECK(names(s, T0) == "tripEnded" && names(s, 0) == "");
    NoticeChimes c;
    c.update(s, at(T0));
    CHECK(c.due(0, 60) == Chime::Count && !c.sounding());
    noticeByName("tripEnded")->answer(s, facts);
    CHECK(names(s, T0) == "");
  }

  // Power on without a running trip, also with one that ended before: one notice, not two.
  {
    NoticeFacts f = at(T0);
    f.poweredOn = true;
    CHECK(names(trip(0, 0), f) == "poweredOn");
    CHECK(names(trip(3, T0 + 5 * SECONDS_PER_DAY), f) == "");
    CHECK(names(trip(3, T0 + 3600), f) == "tripSoon");
    CHECK(names(trip(3, 0), f) == "");                  // set without a clock
    for (Settings s : {trip(3, T0 - 100), trip(0, T0 - 100)}) {
      NoticeFacts g = f;
      CHECK(names(s, g) == "poweredOn");
      noticeByName("poweredOn")->answer(s, g);
      CHECK(names(s, g) == "" && !g.poweredOn && s.tripDays == 0 && s.tripEndUnix == 0);
    }
    f.unplugShore = true;
    CHECK(names(trip(0, 0), f) == "poweredOn,unplugShore");
    Settings s = trip(3, T0 - 100);
    f.poweredOn = false;
    CHECK(names(s, f) == "unplugShore,tripOver");
    noticeByName("unplugShore")->answer(s, f);
    CHECK(names(s, f) == "tripOver");
    f = NoticeFacts();
    f.poweredOn = f.unplugShore = true;
    CHECK(names(trip(0, 0), f) == "");                  // no clock

    size_t all = 0;
    for (const Notice& n : NOTICES) all += strlen(n.name) + 1;
    CHECK(all <= NOTICE_NAMES_LEN);
  }

  const Settings soon = trip(3, T0 + 3600);
  const Settings over = trip(3, T0);
  {
    NoticeChimes c;
    uint32_t ms = 0;
    CHECK(c.due(ms, 60) == Chime::Count && !c.sounding());
    c.update(soon, at(T0));
    CHECK(c.sounding());
    CHECK(run(c, ms, 30) == 1);
    CHECK(run(c, ms, 30) == 1);
    CHECK(run(c, ms, 300) == 1);
    c.update(soon, at(T0));
    CHECK(run(c, ms, 300) == 0 && !c.sounding());
    // The next notice counts anew.
    c.update(over, at(T0));
    CHECK(run(c, ms, 300) == 3);
  }
  {
    // Held back does not count.
    NoticeChimes c;
    uint32_t ms = 0;
    c.update(over, at(T0));
    CHECK(run(c, ms, 120, true) == 4);
    CHECK(run(c, ms, 300) == 3);
  }
  {
    // A press ends this notice, not the next.
    NoticeChimes c;
    uint32_t ms = 0;
    c.update(soon, at(T0));
    CHECK(run(c, ms, 1) == 1);
    c.pressed();
    c.update(soon, at(T0));
    CHECK(run(c, ms, 300) == 0 && !c.sounding());
    c.update(over, at(T0));
    CHECK(run(c, ms, 1) == 1);
  }
  {
    // A standing fault's chime counts as the notice's own, not one from before it.
    NoticeChimes c;
    uint32_t ms = 1000;
    c.update(over, at(T0));
    c.heard(Chime::FaultStanding);
    c.sent(Chime::FaultStanding, ms);
    CHECK(c.due(ms, 60) == Chime::Count);
    c.heard(Chime::FaultStanding);
    c.sent(Chime::PortalUp, ms + MIN);
    c.heard(Chime::PortalUp);
    CHECK(run(c, ms, 300) == 2);
  }
  {
    // feature faults intervalMin 1
    NoticeChimes c;
    uint32_t ms = 0;
    c.update(over, at(T0));
    CHECK(run(c, ms, 3, false, 1) == 3);
  }
  TEST_MAIN_END();
}
