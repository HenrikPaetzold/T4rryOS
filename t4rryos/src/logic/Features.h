#pragma once

#include <Arduino.h>

#include "../Settings.h"
#include "ChimePattern.h"
#include "FieldWriter.h"

// Mute (RAM), switch (Settings), quiet hours. Critical and Firmware have no switch.

enum class Feature : uint8_t {
  Chimes = 0,
  Acks,
  Bypass,
  Faults,
  Critical,
  Firmware,
  Quiet,
  Portal,
  Count
};

const uint8_t FEATURE_MUTABLE_COUNT = (uint8_t)Feature::Firmware + 1;
const uint32_t MUTE_MAX_MIN = 24UL * 60UL;

const char* featureName(Feature f);
bool featureFromName(const char* name, Feature& out);

Feature featureOfChime(Chime c);

struct MuteEntry {
  bool active = false;
  bool untilBoot = false;
  uint32_t startMs = 0;
  uint32_t durationMs = 0;
};

struct MuteState {
  MuteEntry entry[FEATURE_MUTABLE_COUNT];
};

bool muteActive(const MuteEntry& m, uint32_t nowMs);
uint32_t muteRemainingS(const MuteEntry& m, uint32_t nowMs);

void muteSet(MuteState& s, Feature f, bool untilBoot, uint32_t minutes, uint32_t nowMs);
void muteClear(MuteState& s, Feature f);

bool inQuietHours(int hour, uint8_t fromHour, uint8_t toHour);

// hour -1: no clock
bool chimeAllowed(Chime c, const Features& f, const MuteState& m, uint32_t nowMs, int hour,
                  bool atDevice = false);

// nullptr on success, else the reason
const char* featureSwitch(Features& f, Feature g, bool on);
const char* featureValue(Features& f, Feature g, const char* key, float value);

void writeFeature(FieldWriter& w, Feature g, const Features& f, const MuteState& m, uint32_t nowMs);
