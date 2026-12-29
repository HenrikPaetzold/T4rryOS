#pragma once

#include <Arduino.h>


class FieldWriter {
 public:
  using Sink = void (*)(void* ctx, const char* text);

  FieldWriter(Sink sink, void* ctx, bool json) : sink_(sink), ctx_(ctx), json_(json) {}

  bool json() const { return json_; }

  void begin();
  void end();

  void num(const char* key, float v, int digits);     // NAN: null or "-"
  void integer(const char* key, long v);
  void uinteger(const char* key, unsigned long v);
  void boolean(const char* key, bool v);
  void text(const char* key, const char* v);
  void null(const char* key);

 private:
  void key(const char* k);
  void put(const char* s) { sink_(ctx_, s); }

  Sink sink_;
  void* ctx_;
  bool json_;
  bool first_ = true;
};

const int FIELD_TEXT_KEY_WIDTH = 22;
