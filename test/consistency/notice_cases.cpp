// One case per line on stdin, from run.py: tripDays tripEndUnix nowUnix poweredOn unplugShore
// Out: the notices, then tripDays, tripEndUnix and both facts once all are answered.

#include "../../t4rryos/src/logic/Notices.cpp"

#include <cstdio>

int main() {
  int days, on, shore;
  unsigned end, now;
  while (std::scanf("%d %u %u %d %d", &days, &end, &now, &on, &shore) == 5) {
    Settings s;
    s.tripDays = days;
    s.tripEndUnix = end;
    NoticeFacts f;
    f.nowUnix = now;
    f.poweredOn = on;
    f.unplugShore = shore;
    char names[NOTICE_NAMES_LEN];
    noticeNames(names, s, f);
    for (const Notice& n : NOTICES) {
      if (noticeStanding(n, s, f)) n.answer(s, f);
    }
    std::printf("%s|%d|%lu|%d%d\n", names, s.tripDays, (unsigned long)s.tripEndUnix, f.poweredOn, f.unplugShore);
  }
  return 0;
}
