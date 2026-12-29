#include "ChimePattern.h"

#include <cctype>

namespace {

ChimePulses make(const bool* lengths, uint8_t count) {
  ChimePulses p;
  p.count = count;
  for (uint8_t i = 0; i < count && i < CHIME_MAX_PULSES; i++) p.isLong[i] = lengths[i];
  return p;
}

const bool kS[]   = {false};
const bool kSS[]  = {false, false};
const bool kSSS[] = {false, false, false};
const bool kL[]   = {true};
const bool kLL[]  = {true, true};
const bool kLLL[] = {true, true, true};
const bool kLSL[] = {true, false, true};
const bool kSSL[] = {false, false, true};
const bool kLS[]  = {true, false};
const bool kSLS[] = {false, true, false};
const bool kLSSL[] = {true, false, false, true};

}

ChimePulses chimePattern(Chime c) {
  switch (c) {
    case Chime::PortalUp:       return make(kS, 1);
    case Chime::Accepted:       return make(kSS, 2);
    case Chime::Failed:         return make(kL, 1);
    case Chime::PortalDown:     return make(kLL, 2);
    case Chime::PinReset:       return make(kSSS, 3);
    case Chime::ApFailed:       return make(kLSL, 3);
    case Chime::BypassSafe:     return make(kSSL, 3);
    case Chime::BypassCritical: return make(kLLL, 3);
    case Chime::FaultStanding:  return make(kLS, 2);
    case Chime::Hello:          return make(kSLS, 3);
    case Chime::FirmwareAlarm:  return make(kLSSL, 4);
    default:                    return ChimePulses();
  }
}

namespace {

const char* const kChimeNames[] = {
  "portalUp", "accepted", "failed", "portalDown", "pinReset",
  "apFailed", "bypassSafe", "bypassCritical", "faultStanding", "hello", "firmwareAlarm",
};
static_assert(sizeof(kChimeNames) / sizeof(kChimeNames[0]) == (size_t)Chime::Count,
              "every chime needs a name");

bool equalsNoCase(const char* a, const char* b) {
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    a++;
    b++;
  }
  return *a == *b;
}

}

uint8_t chimePriority(Chime c) {
  switch (c) {
    case Chime::BypassCritical: return 1;
    case Chime::FirmwareAlarm:  return 2;
    case Chime::BypassSafe:
    case Chime::FaultStanding:  return 3;
    default:                    return 4;
  }
}

const char* chimeName(Chime c) {
  return (uint8_t)c < (uint8_t)Chime::Count ? kChimeNames[(uint8_t)c] : "";
}

bool chimeFromName(const char* name, Chime& out) {
  for (uint8_t i = 0; i < (uint8_t)Chime::Count; i++) {
    if (equalsNoCase(name, kChimeNames[i])) {
      out = (Chime)i;
      return true;
    }
  }
  return false;
}
