// One case per line on stdin, from run.py: tripDays tripEndUnix nowUnix

#include "../../t4rryos/src/logic/TripNotice.h"

#include <cstdio>

int main() {
  int days;
  unsigned end, now;
  while (std::scanf("%d %u %u", &days, &end, &now) == 3) {
    Settings s;
    s.tripDays = days;
    s.tripEndUnix = end;
    std::printf("%s\n", tripNoticeName(tripNotice(s, now)));
  }
  return 0;
}
