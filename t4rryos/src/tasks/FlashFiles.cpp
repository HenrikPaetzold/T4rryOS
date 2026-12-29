#include "FlashFiles.h"

#include <LittleFS.h>

#include "../logic/WifiPassword.h"
#include "DiagLog.h"
#include "EventLog.h"

// Read from the .uf2 by the console.
#pragma pack(push, 1)
struct LayoutStamp {
  char     marker[8];   // no terminator
  uint32_t configMagic;
  uint16_t settingsSize;
  uint16_t learnedSize;
  uint32_t socMagic;
  uint16_t socSize;
  uint32_t logMagic;
  uint16_t logSize;
  uint32_t metaMagic;
  uint16_t metaSize;
  uint32_t diagMagic;
  uint16_t diagSize;
  uint32_t dsumMagic;
  uint16_t dsumSize;
};
#pragma pack(pop)

extern const LayoutStamp T4_LAYOUT_STAMP;
__attribute__((used)) const LayoutStamp T4_LAYOUT_STAMP = {
  {'T', '4', 'L', 'A', 'Y', 'O', 'U', 'T'},
  CONFIG_MAGIC, sizeof(Settings), sizeof(LearnedState),
  SOC_MAGIC, sizeof(SocFile),
  LOG_RECORD_MAGIC, sizeof(LogRecord),
  META_MAGIC, sizeof(LogMeta),
  DIAG_RECORD_MAGIC, sizeof(DiagRecord),
  DIAG_SUMMARY_MAGIC, sizeof(DiagSummary),
};

namespace EventLog {

void layoutText(char* buf, size_t size) {
  // volatile keeps it in the image.
  const volatile LayoutStamp& l = T4_LAYOUT_STAMP;
  snprintf(buf, size, "cfg=%08lx/%u/%u soc=%08lx/%u log=%08lx/%u meta=%08lx/%u "
           "diag=%08lx/%u dsum=%08lx/%u",
           (unsigned long)l.configMagic, (unsigned)l.settingsSize, (unsigned)l.learnedSize,
           (unsigned long)l.socMagic, (unsigned)l.socSize,
           (unsigned long)l.logMagic, (unsigned)l.logSize,
           (unsigned long)l.metaMagic, (unsigned)l.metaSize,
           (unsigned long)l.diagMagic, (unsigned)l.diagSize,
           (unsigned long)l.dsumMagic, (unsigned)l.dsumSize);
}

}

void noteWrite(DiagFile file, long bytes, size_t expected) {
  if (bytes != (long)expected) Diag::note(DiagCode::FsWrite, (int32_t)file, (int32_t)bytes);
}

bool readMeta(LogMeta& meta) {
  File f = LittleFS.open(META_PATH, "r");
  if (!f) return false;
  bool ok = f.readBytes((char*)&meta, sizeof(meta)) == sizeof(meta);
  f.close();
  return ok && meta.magic == META_MAGIC;
}

void writeMeta(const LogMeta& meta) {
  File f = LittleFS.open(META_PATH, "w");
  if (!f) return noteWrite(DiagFile::LogMeta, -1, sizeof(meta));
  noteWrite(DiagFile::LogMeta, f.write((const uint8_t*)&meta, sizeof(meta)), sizeof(meta));
  f.close();
}

bool readSoc(SocFile& out) {
  File f = LittleFS.open(SOC_PATH, "r");
  if (!f) {
    Diag::note(DiagCode::SocFile, 1);
    return false;
  }
  size_t got = f.readBytes((char*)&out, sizeof(out));
  f.close();
  bool ok = got == sizeof(out) && out.magic == SOC_MAGIC &&
            !(isnan(out.remainingAh) || out.remainingAh < 0.0f);
  if (!ok) Diag::note(DiagCode::SocFile, 2, (int32_t)got);
  return ok;
}

void writeSoc(const SocPersistRequest& req, const LogMeta& meta) {
  File f = LittleFS.open(SOC_PATH, "w");
  if (!f) return noteWrite(DiagFile::Soc, -1, sizeof(SocFile));
  SocFile stored;
  stored.magic = SOC_MAGIC;
  stored.remainingAh = req.remainingAh;
  stored.synced = req.synced ? 1 : 0;
  stored.bootId = (uint16_t)meta.bootCounter;
  stored.unixTime = req.unixTime;
  stored.handoff = req.handoff;
  stored.stale = req.unknown ? 2 : req.stale ? 1 : 0;
  stored.chargeC = req.chargeC;
  stored.driftOpen = req.driftOpen ? 1 : 0;
  stored.driftNetAh = req.driftNetAh;
  stored.driftChargedAh = req.driftChargedAh;
  stored.driftSeconds = req.driftSeconds;
  noteWrite(DiagFile::Soc, f.write((const uint8_t*)&stored, sizeof(stored)), sizeof(stored));
  f.close();
}

void readConfig(Settings& settings, LearnedState& learned) {
  File f = LittleFS.open(CONFIG_PATH, "r");
  if (!f) return;

  ConfigHeader h;
  size_t got = f.readBytes((char*)&h, sizeof(h));
  if (got != sizeof(h) || h.magic != CONFIG_MAGIC) {
    f.close();
    Diag::note(DiagCode::FsRead, (int32_t)DiagFile::Config, (int32_t)got);
    return;
  }

  // A short read leaves a half-written struct.
  if (h.settingsSize == sizeof(Settings)) {
    Settings tmp;
    if (f.readBytes((char*)&tmp, sizeof(tmp)) == sizeof(tmp)) {
      settings = tmp;
      clampSettings(settings);
    }
  }

  f.seek(sizeof(h) + h.settingsSize);
  if (h.learnedSize == sizeof(LearnedState)) {
    LearnedState tmp;
    if (f.readBytes((char*)&tmp, sizeof(tmp)) == sizeof(tmp)) learned = tmp;
  }

  f.close();
}

static const uint32_t WIFI_MAGIC = 0x57494631;   // 'WIF1'

void readWifi(char* out) {
  out[0] = '\0';
  File f = LittleFS.open(WIFI_PATH, "r");
  if (!f) return;
  uint32_t magic = 0;
  char tmp[WIFI_PASS_MAX_LEN + 1] = {};
  bool ok = f.readBytes((char*)&magic, sizeof(magic)) == sizeof(magic) && magic == WIFI_MAGIC &&
            f.readBytes(tmp, WIFI_PASS_MAX_LEN) > 0;
  f.close();
  tmp[WIFI_PASS_MAX_LEN] = '\0';
  if (ok && wifiPasswordWellFormed(tmp)) strcpy(out, tmp);
}

void writeWifi(const char* pass) {
  if (pass[0] == '\0') {
    LittleFS.remove(WIFI_PATH);
    return;
  }
  File f = LittleFS.open(WIFI_PATH, "w");
  if (!f) return noteWrite(DiagFile::Wifi, -1, 0);
  char buf[WIFI_PASS_MAX_LEN + 1] = {};
  strncpy(buf, pass, WIFI_PASS_MAX_LEN);
  size_t n = f.write((const uint8_t*)&WIFI_MAGIC, sizeof(WIFI_MAGIC));
  n += f.write((const uint8_t*)buf, WIFI_PASS_MAX_LEN);
  noteWrite(DiagFile::Wifi, n, sizeof(WIFI_MAGIC) + WIFI_PASS_MAX_LEN);
  f.close();
}

void writeConfig(const Settings& settings, const LearnedState& learned) {
  const size_t total = sizeof(ConfigHeader) + sizeof(settings) + sizeof(learned);
  File f = LittleFS.open(CONFIG_PATH, "w");
  if (!f) return noteWrite(DiagFile::Config, -1, total);
  ConfigHeader h;
  h.magic = CONFIG_MAGIC;
  h.settingsSize = sizeof(Settings);
  h.learnedSize = sizeof(LearnedState);
  size_t n = f.write((const uint8_t*)&h, sizeof(h));
  n += f.write((const uint8_t*)&settings, sizeof(settings));
  n += f.write((const uint8_t*)&learned, sizeof(learned));
  noteWrite(DiagFile::Config, n, total);
  f.close();
}

