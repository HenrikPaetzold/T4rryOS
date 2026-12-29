#include "ClearGate.h"

ClearPoll clearPoll(const ClearWait& w, uint32_t done, bool ok, uint32_t now, uint32_t timeoutMs) {
  if (done != w.doneBefore) return ok ? ClearPoll::Ok : ClearPoll::Failed;
  if (now - w.sinceMs >= timeoutMs) return ClearPoll::Timeout;
  return ClearPoll::Pending;
}

const char* gateName(LogClearGate g) {
  static const char* const kNames[] = {"idle", "waiting", "done", "failed", "clearing"};
  return kNames[(uint8_t)g];
}

bool ClearGate::arm(bool wipe, uint32_t now, uint32_t windowMs) {
  if (busy()) return false;
  state_ = LogClearGate::Waiting;
  wipe_ = wipe;
  until_ = now + windowMs;
  presses_ = 0;
  spoiled_ = false;
  return true;
}

bool ClearGate::started(bool wipe, const ClearWait& w) {
  if (state_ == LogClearGate::Clearing) return false;
  state_ = LogClearGate::Clearing;
  wipe_ = wipe;
  wait_ = w;
  return true;
}

ClearGate::Event ClearGate::tick(uint32_t now, bool press, bool hold, uint8_t presses,
                                 uint32_t done, bool ok, uint32_t timeoutMs) {
  if (state_ == LogClearGate::Waiting) {
    if (press) presses_++;
    if (hold) spoiled_ = true;
    if ((int32_t)(now - until_) < 0) return Event::None;
    if (!spoiled_ && presses_ == presses) return Event::Start;
    state_ = LogClearGate::Failed;
    return Event::Failed;
  }
  if (state_ == LogClearGate::Clearing) {
    ClearPoll p = clearPoll(wait_, done, ok, now, timeoutMs);
    if (p == ClearPoll::Pending) return Event::None;
    state_ = p == ClearPoll::Ok ? LogClearGate::Done : LogClearGate::Failed;
    return p == ClearPoll::Ok ? Event::Done : Event::Failed;
  }
  return Event::None;
}
