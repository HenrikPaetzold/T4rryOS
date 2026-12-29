#pragma once

#include <stdint.h>

inline uint8_t fromBcd(uint8_t v) { return (uint8_t)((v >> 4) * 10 + (v & 0x0F)); }
inline uint8_t toBcd(uint8_t v)   { return (uint8_t)(((v / 10) << 4) | (v % 10)); }
