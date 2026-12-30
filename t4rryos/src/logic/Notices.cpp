#include "Notices.h"

#include <cstring>

bool tripRunning(const Settings& s, uint32_t nowUnix) {
  return s.tripDays > 0 && (s.tripEndUnix == 0 || nowUnix < s.tripEndUnix);
}

// Takes the place of the end of a trip from before.
bool poweredOn(const Settings& s, const NoticeFacts& f) { return f.poweredOn && !tripRunning(s, f.nowUnix); }
void poweredOnAnswer(Settings& s, NoticeFacts& f) {
  f.poweredOn = false;
  tripOverAnswer(s, f);
}

bool unplugShore(const Settings&, const NoticeFacts& f) { return f.unplugShore; }
void unplugShoreAnswer(Settings&, NoticeFacts& f) { f.unplugShore = false; }

// tripDays 1: planned for one day, or answered within the last.
bool tripSoon(const Settings& s, const NoticeFacts& f) {
  return s.tripDays > 1 && s.tripEndUnix > f.nowUnix && s.tripEndUnix - f.nowUnix <= SECONDS_PER_DAY;
}
void tripSoonAnswer(Settings& s, NoticeFacts&) { s.tripDays = 1; }

bool tripOver(const Settings& s, const NoticeFacts& f) {
  return s.tripDays > 0 && !tripRunning(s, f.nowUnix) && !f.poweredOn;
}
// By hand on the page: actEndTrip keeps the time until the answer.
bool tripEnded(const Settings& s, const NoticeFacts& f) {
  return s.tripDays == 0 && s.tripEndUnix != 0 && !f.poweredOn;
}

void tripOverAnswer(Settings& s, NoticeFacts&) {
  s.tripDays = 0;
  s.tripEndUnix = 0;
}

const Notice* noticeByName(const char* name) {
  for (const Notice& n : NOTICES) {
    if (strcmp(name, n.name) == 0) return &n;
  }
  return nullptr;
}

bool noticeStanding(const Notice& n, const Settings& s, const NoticeFacts& f) {
  return f.nowUnix != 0 && n.standing(s, f);
}

void noticeNames(char (&out)[NOTICE_NAMES_LEN], const Settings& s, const NoticeFacts& f) {
  size_t len = 0;
  out[0] = '\0';
  for (const Notice& n : NOTICES) {
    if (!noticeStanding(n, s, f)) continue;
    size_t need = strlen(n.name) + (len ? 1 : 0);
    if (len + need >= NOTICE_NAMES_LEN) return;
    if (len) out[len++] = ',';
    strcpy(out + len, n.name);
    len = strlen(out);
  }
}

bool noticeUses(Chime c) {
  for (const Notice& n : NOTICES) {
    if (n.chime == c) return true;
  }
  return false;
}

void NoticeChimes::update(const Settings& s, const NoticeFacts& f) {
  for (int i = 0; i < NOTICE_COUNT; i++) {
    bool standing = noticeStanding(NOTICES[i], s, f);
    if (standing == state_[i].standing) continue;
    state_[i] = State();
    state_[i].standing = standing;
    state_[i].left = standing ? NOTICES[i].chimes : 0;
  }
}

Chime NoticeChimes::due(uint32_t nowMs, uint16_t maxMin) const {
  for (int i = 0; i < NOTICE_COUNT; i++) {
    const State& st = state_[i];
    uint16_t every = NOTICES[i].everyMin < maxMin ? NOTICES[i].everyMin : maxMin;
    if (st.left > 0 && (!st.sent || nowMs - st.lastMs >= every * 60000UL)) return NOTICES[i].chime;
  }
  return Chime::Count;
}

void NoticeChimes::sent(Chime c, uint32_t nowMs) {
  for (int i = 0; i < NOTICE_COUNT; i++) {
    if (state_[i].left == 0 || NOTICES[i].chime != c) continue;
    state_[i].sent = true;
    state_[i].lastMs = nowMs;
  }
}

void NoticeChimes::heard(Chime c) {
  for (int i = 0; i < NOTICE_COUNT; i++) {
    if (state_[i].left > 0 && state_[i].sent && NOTICES[i].chime == c) state_[i].left--;
  }
}

void NoticeChimes::pressed() {
  for (State& st : state_) st.left = 0;
}

bool NoticeChimes::sounding() const {
  for (const State& st : state_) {
    if (st.left > 0) return true;
  }
  return false;
}
