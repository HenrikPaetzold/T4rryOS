#pragma once

#include <stdint.h>

// CR LF label TAB value; the bytes of a block add up to 0.
class VeDirect {
 public:
  static const uint8_t MAX_FIELDS = 22;

  // True at the end of a valid block; fields stay until the next byte.
  bool feed(uint8_t b);

  // nullptr: no such field
  const char* value(const char* label) const;

 private:
  enum class In : uint8_t { Label, Value, Checksum };

  struct Field {
    char label[9];
    char value[33];
  };

  void restart();
  void append(char* text, uint8_t size, uint8_t b);

  Field fields_[MAX_FIELDS + 1] = {};
  uint8_t count_ = 0;
  uint8_t length_ = 0;
  uint8_t sum_ = 0;
  In in_ = In::Label;
  bool hex_ = false;
  bool done_ = false;
  bool overlong_ = false;
};
