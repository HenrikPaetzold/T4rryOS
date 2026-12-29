#include "../t4rryos/src/logic/ButtonGesture.cpp"

#include "test_framework.h"

namespace {

int shortPressCount = 0;
int reach2sCount = 0;
int reach5sCount = 0;
int superseded2sCount = 0;

void onShortPress() { shortPressCount++; }
void onReach2s() { reach2sCount++; }
void onReach5s() { reach5sCount++; }
void onSuperseded2s() { superseded2sCount++; }

void pressAndHoldUntil(uint32_t downAt, uint32_t upAt) {
  const uint32_t stepMs = 50;
  for (uint32_t now = downAt; now < upAt; now += stepMs) {
    ButtonGesture::update(true, now);
  }
  ButtonGesture::update(false, upAt);
}

}

int main() {
  ButtonGesture::onShortPress(onShortPress);
  ButtonGesture::onHold(2000, onReach2s, onSuperseded2s);
  ButtonGesture::onHold(5000, onReach5s);

  // Short press: on release.
  pressAndHoldUntil(0, 150);
  CHECK(shortPressCount == 1);
  CHECK(reach2sCount == 0);
  CHECK(reach5sCount == 0);
  CHECK(superseded2sCount == 0);

  // A hold is no press.
  pressAndHoldUntil(1000, 4500);
  CHECK(shortPressCount == 1);
  CHECK(reach2sCount == 1);
  CHECK(reach5sCount == 0);
  CHECK(superseded2sCount == 0);

  pressAndHoldUntil(10000, 16000);
  CHECK(shortPressCount == 1);
  CHECK(reach2sCount == 2);
  CHECK(reach5sCount == 1);
  CHECK(superseded2sCount == 1);

  // Contact bounce on release.
  pressAndHoldUntil(20000, 20150);
  CHECK(shortPressCount == 2);
  ButtonGesture::update(true, 20155);      // inside the debounce
  ButtonGesture::update(false, 20160);
  CHECK(shortPressCount == 2);

  pressAndHoldUntil(21000, 21150);
  CHECK(shortPressCount == 3);

  TEST_MAIN_END();
}
