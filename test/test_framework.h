#pragma once

#include <cstdio>

inline int g_failures = 0;

#define CHECK(cond) \
  do { \
    if (!(cond)) { \
      g_failures++; \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
  } while (0)

#define TEST_MAIN_END() return g_failures == 0 ? 0 : 1
