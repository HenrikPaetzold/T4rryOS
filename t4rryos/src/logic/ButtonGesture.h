#pragma once

#include <Arduino.h>

using GestureCallback = void (*)();

namespace ButtonGesture {
  void onShortPress(GestureCallback cb);
  void onHold(uint32_t thresholdMs, GestureCallback onReach, GestureCallback onSuperseded = nullptr);
  void update(bool pressed, uint32_t now);
}
