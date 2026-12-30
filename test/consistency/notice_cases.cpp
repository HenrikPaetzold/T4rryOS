// One case per line on stdin, from run.py: tripDays tripEndUnix nowUnix
// Out: the notices, then tripDays and tripEndUnix once all are answered.

#include "../../t4rryos/src/logic/Notices.cpp"

#include <cstdio>

int main() {
  int days;
  unsigned end, now;
  while (std::scanf("%d %u %u", &days, &end, &now) == 3) {
    Settings s;
    s.tripDays = days;
    s.tripEndUnix = end;
    char names[NOTICE_NAMES_LEN];
    noticeNames(names, s, now);
    for (const Notice& n : NOTICES) {
      if (noticeStanding(n, s, now)) n.answer(s);
    }
    std::printf("%s|%d|%lu\n", names, s.tripDays, (unsigned long)s.tripEndUnix);
  }
  return 0;
}
