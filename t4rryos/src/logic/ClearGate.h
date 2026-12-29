#pragma once

#include <Arduino.h>

// Critical entries in the log: `presses` presses within the window; a hold spoils it.

struct ClearWait {
  uint32_t doneBefore = 0;
  uint32_t sinceMs = 0;
};

enum class ClearPoll : uint8_t { Pending, Ok, Failed, Timeout };

ClearPoll clearPoll(const ClearWait& w, uint32_t done, bool ok, uint32_t now, uint32_t timeoutMs);

enum class LogClearGate : uint8_t { Idle, Waiting, Done, Failed, Clearing };

const char* gateName(LogClearGate g);

class ClearGate {
 public:
  enum class Event : uint8_t { None, Start, Done, Failed };

  LogClearGate state() const { return state_; }
  bool wipe() const { return wipe_; }
  bool busy() const { return state_ == LogClearGate::Waiting || state_ == LogClearGate::Clearing; }

  bool arm(bool wipe, uint32_t now, uint32_t windowMs);
  bool started(bool wipe, const ClearWait& w);
  void failed() { state_ = LogClearGate::Failed; }

  Event tick(uint32_t now, bool press, bool hold, uint8_t presses,
             uint32_t done, bool ok, uint32_t timeoutMs);

 private:
  LogClearGate state_ = LogClearGate::Idle;
  bool wipe_ = false;
  uint32_t until_ = 0;
  uint8_t presses_ = 0;
  bool spoiled_ = false;
  ClearWait wait_;
};
