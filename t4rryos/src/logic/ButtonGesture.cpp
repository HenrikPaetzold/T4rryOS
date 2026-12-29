#include "ButtonGesture.h"

namespace {

struct HoldRegistration {
  uint32_t thresholdMs;
  GestureCallback onReach;
  GestureCallback onSuperseded;
  bool reachedThisPress;
};

const int MAX_HOLDS = 8;
HoldRegistration holds[MAX_HOLDS];
int holdCount = 0;

GestureCallback shortPressCallback = nullptr;

bool wasPressed = false;
uint32_t downSince = 0;
int lastReachedIndex = -1;
uint32_t lastEdgeMs = 0;
bool haveEdge = false;

const uint32_t DEBOUNCE_MS = 30;

}

namespace ButtonGesture {

void onShortPress(GestureCallback cb) {
  shortPressCallback = cb;
}

void onHold(uint32_t thresholdMs, GestureCallback onReach, GestureCallback onSuperseded) {
  if (holdCount >= MAX_HOLDS) return;

  int insertAt = holdCount;
  while (insertAt > 0 && holds[insertAt - 1].thresholdMs > thresholdMs) {
    holds[insertAt] = holds[insertAt - 1];
    insertAt--;
  }

  holds[insertAt].thresholdMs = thresholdMs;
  holds[insertAt].onReach = onReach;
  holds[insertAt].onSuperseded = onSuperseded;
  holds[insertAt].reachedThisPress = false;
  holdCount++;
}

void update(bool pressed, uint32_t now) {
  // Debounce.
  if (pressed != wasPressed) {
    if (haveEdge && now - lastEdgeMs < DEBOUNCE_MS) return;
    lastEdgeMs = now;
    haveEdge = true;
  }

  if (pressed && !wasPressed) {
    downSince = now;
    lastReachedIndex = -1;
    for (int i = 0; i < holdCount; i++) holds[i].reachedThisPress = false;
  }

  if (pressed) {
    for (int i = 0; i < holdCount; i++) {
      if (holds[i].reachedThisPress) continue;
      if (now - downSince < holds[i].thresholdMs) continue;

      if (lastReachedIndex >= 0 && holds[lastReachedIndex].onSuperseded) {
        holds[lastReachedIndex].onSuperseded();
      }

      holds[i].reachedThisPress = true;
      if (holds[i].onReach) holds[i].onReach();
      lastReachedIndex = i;
    }
  }

  // On release: a hold is no press.
  if (!pressed && wasPressed && lastReachedIndex < 0 && shortPressCallback) {
    shortPressCallback();
  }

  wasPressed = pressed;
}

}
