#include "FieldWriter.h"

#include <cmath>
#include <cstdio>
#include <cstring>

void FieldWriter::begin() {
  first_ = true;
  if (json_) put("{");
}

void FieldWriter::end() {
  if (json_) put("}");
}

void FieldWriter::key(const char* k) {
  if (json_) {
    if (!first_) put(",");
    put("\"");
    put(k);
    put("\":");
  } else {
    char pad[FIELD_TEXT_KEY_WIDTH + 1];
    int n = FIELD_TEXT_KEY_WIDTH - (int)strlen(k);
    if (n < 1) n = 1;
    memset(pad, ' ', n);
    pad[n] = '\0';
    put(k);
    put(pad);
  }
  first_ = false;
}

void FieldWriter::num(const char* k, float v, int digits) {
  if (std::isnan(v)) {
    null(k);
    return;
  }
  char buf[24];
  snprintf(buf, sizeof(buf), "%.*f", digits, (double)v);
  // "-0.0" to "0.0"
  if (buf[0] == '-' && strspn(buf + 1, "0.") == strlen(buf + 1)) memmove(buf, buf + 1, strlen(buf));
  key(k);
  put(buf);
  if (!json_) put("\n");
}

void FieldWriter::integer(const char* k, long v) {
  char buf[24];
  snprintf(buf, sizeof(buf), "%ld", v);
  key(k);
  put(buf);
  if (!json_) put("\n");
}

void FieldWriter::uinteger(const char* k, unsigned long v) {
  char buf[24];
  snprintf(buf, sizeof(buf), "%lu", v);
  key(k);
  put(buf);
  if (!json_) put("\n");
}

void FieldWriter::boolean(const char* k, bool v) {
  key(k);
  put(v ? "true" : "false");
  if (!json_) put("\n");
}

void FieldWriter::null(const char* k) {
  key(k);
  put(json_ ? "null" : "-\n");
}

void FieldWriter::text(const char* k, const char* v) {
  key(k);
  if (!json_) {
    put(v);
    put("\n");
    return;
  }
  put("\"");
  char run[33];
  size_t n = 0;
  auto flush = [&]() {
    if (n) {
      run[n] = '\0';
      put(run);
      n = 0;
    }
  };
  for (const char* p = v; *p; p++) {
    unsigned char c = (unsigned char)*p;
    if (c == '"' || c == '\\' || c < 0x20) {
      flush();
      char esc[8];
      if (c == '"' || c == '\\') snprintf(esc, sizeof(esc), "\\%c", c);
      else snprintf(esc, sizeof(esc), "\\u%04x", c);
      put(esc);
      continue;
    }
    run[n++] = (char)c;
    if (n == sizeof(run) - 1) flush();
  }
  flush();
  put("\"");
}
