#pragma once

#include "../IpcTypes.h"
#include "DiagLog.h"

// FlashLogTask only. Outside /log, which the clear empties.

const char* const LOG_DIR = "/log";
const char* const META_PATH = "/log/meta.bin";
const char* const SOC_PATH = "/soc.bin";
const char* const CONFIG_PATH = "/config.bin";
const char* const WIFI_PATH = "/wifi.bin";

struct LogMeta {
  uint32_t magic;
  uint32_t nextSeq;
  uint32_t bootCounter;
};
const uint32_t META_MAGIC = 0x4D455432;

#pragma pack(push, 1)
struct SocFile {
  uint32_t magic;
  float    remainingAh;
  uint8_t  synced;
  uint16_t bootId;
  uint32_t unixTime;
  uint8_t  handoff;     // SocSave
  uint8_t  stale;
  double   chargeC;     // raw INA228 register
  uint8_t  driftOpen;
  double   driftNetAh;
  double   driftChargedAh;
  double   driftSeconds;
};
#pragma pack(pop)
const uint32_t SOC_MAGIC = 0x534F4334;    // 'SOC4'

#pragma pack(push, 1)
struct ConfigHeader {
  uint32_t magic;
  uint16_t settingsSize;
  uint16_t learnedSize;
};
#pragma pack(pop)
const uint32_t CONFIG_MAGIC = 0x43464732;  // 'CFG2'

// -1 = not opened.
void noteWrite(DiagFile file, long bytes, size_t expected);

bool readMeta(LogMeta& meta);
void writeMeta(const LogMeta& meta);
bool readSoc(SocFile& out);
void writeSoc(const SocPersistRequest& req, const LogMeta& meta);
// A block is kept if its size matches.
void readConfig(Settings& settings, LearnedState& learned);
void writeConfig(const Settings& settings, const LearnedState& learned);
void readWifi(char* out);
void writeWifi(const char* pass);   // "" removes the file
