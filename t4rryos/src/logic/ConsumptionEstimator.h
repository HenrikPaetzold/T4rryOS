#pragma once

#include <Arduino.h>

#include "../Settings.h"

// True: a day was recorded.
bool accumulateConsumption(LearnedState& l, float deltaAh, uint32_t unixDay);

bool learnedSaveDue(bool dirty, bool socSaved, const LearnedState& l, const LearnedState& stored);
