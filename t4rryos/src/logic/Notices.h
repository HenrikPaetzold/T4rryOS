#pragma once

#include <Arduino.h>

#include "../Settings.h"
#include "ChimePattern.h"

// Notifications on the page, with a few chimes that bring the user there.
// A new one: a row here, a row in portal/js/notices.js, its texts in texts.js.
struct Notice {
  const char* name;
  Chime chime;
  uint8_t chimes;        // 0: silent
  uint16_t everyMin;
  bool (*standing)(const Settings& s, uint32_t nowUnix);   // not asked without a clock
  void (*answer)(Settings& s);                             // stored, so it has to end `standing`
};

bool tripSoon(const Settings& s, uint32_t nowUnix);
bool tripOver(const Settings& s, uint32_t nowUnix);
bool tripEnded(const Settings& s, uint32_t nowUnix);
void tripSoonAnswer(Settings& s);
void tripOverAnswer(Settings& s);

const Notice NOTICES[] = {
  {"tripSoon", Chime::FaultStanding, 3, 30, tripSoon, tripSoonAnswer},
  {"tripOver", Chime::FaultStanding, 3, 30, tripOver, tripOverAnswer},
  {"tripEnded", Chime::FaultStanding, 0, 0, tripEnded, tripOverAnswer},
};
const int NOTICE_COUNT = sizeof(NOTICES) / sizeof(NOTICES[0]);
const size_t NOTICE_NAMES_LEN = 64;

const Notice* noticeByName(const char* name);
bool noticeStanding(const Notice& n, const Settings& s, uint32_t nowUnix);   // 0: no clock
// "tripSoon,tripOver", empty for none
void noticeNames(char (&out)[NOTICE_NAMES_LEN], const Settings& s, uint32_t nowUnix);
bool noticeUses(Chime c);

// RAM only: after a restart an unanswered notice chimes again.
class NoticeChimes {
 public:
  void update(const Settings& s, uint32_t nowUnix);
  // Chime::Count for none. maxMin shortens the interval.
  Chime due(uint32_t nowMs, uint16_t maxMin) const;
  void sent(Chime c, uint32_t nowMs);     // from anywhere: one chime stands for all that use it
  void heard(Chime c);                    // not for a chime held back
  void pressed();
  bool sounding() const;

 private:
  struct State {
    bool standing = false;
    uint8_t left = 0;
    bool sent = false;
    uint32_t lastMs = 0;
  };
  State state_[NOTICE_COUNT];
};
