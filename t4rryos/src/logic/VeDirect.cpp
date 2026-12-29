#include "VeDirect.h"

#include <cstring>

void VeDirect::restart() {
  count_ = length_ = sum_ = 0;
  in_ = In::Label;
  done_ = overlong_ = false;
}

void VeDirect::append(char* text, uint8_t size, uint8_t b) {
  if (length_ + 1 >= size) {
    overlong_ = true;
    return;
  }
  text[length_++] = (char)b;
  text[length_] = '\0';
}

bool VeDirect::feed(uint8_t b) {
  if (done_) restart();
  // A HEX message may interrupt a block; it is not summed.
  if (hex_) {
    hex_ = b != '\n';
    return false;
  }
  if (b == ':' && in_ != In::Checksum) {
    hex_ = true;
    return false;
  }
  sum_ += b;
  Field& f = fields_[count_];

  if (in_ == In::Checksum) {
    done_ = true;
    if (sum_ == 0 && !overlong_) return true;
    count_ = 0;
    return false;
  }
  if (b == '\r') return false;
  if (b == '\n') {
    if (in_ == In::Value) {
      if (count_ < MAX_FIELDS) count_++;
      else overlong_ = true;
    }
    in_ = In::Label;
    length_ = 0;
    return false;
  }
  if (in_ == In::Value) {
    append(f.value, sizeof(f.value), b);
    return false;
  }
  if (b != '\t') {
    append(f.label, sizeof(f.label), b);
    return false;
  }
  f.label[length_] = '\0';
  f.value[0] = '\0';
  length_ = 0;
  in_ = strcmp(f.label, "Checksum") == 0 ? In::Checksum : In::Value;
  return false;
}

const char* VeDirect::value(const char* label) const {
  for (uint8_t i = 0; i < count_; i++) {
    if (strcmp(fields_[i].label, label) == 0) return fields_[i].value;
  }
  return nullptr;
}
