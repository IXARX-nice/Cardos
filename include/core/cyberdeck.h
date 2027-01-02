#pragma once
#include <Arduino.h>
#include <vector>

// =============================================================================
// CardOS ADV v2.1.0 (Cyberdeck Update) — Services cooperatifs du noyau
// =============================================================================

struct PcapSsidStat {
  char ssid[33];
  int8_t rssi;
  uint32_t seen;
};

namespace PassivePcap {
  bool start(bool hopChannels = true);
  void stop();
  void tick();
  bool running();
  bool hopEnabled();
  void setHop(bool on);
  uint8_t currentChannel();
  uint32_t packetCount();
  uint32_t bytesWritten();
  uint32_t fileIndex();
  String currentFile();
  std::vector<PcapSsidStat> topSsids();
}

namespace DnsSinkhole {
  bool start();
  void stop();
  void tick();
  bool running();
  uint32_t blockedCount();
  uint32_t allowedCount();
  size_t ruleCount();
  String lastDomain();
  void reloadRules();
}

namespace ThermalMgr {
  void setAutoThrottle(bool on);
  bool autoThrottle();
  bool throttled();
  float dieTempC();
  int estimatedMw();
  void tick();
}

namespace LoadoutMgr {
  std::vector<String> list();
  bool exportLoadout(const String& name, String& outErr);
  bool importLoadout(const String& name, String& outErr);
}

namespace OtaVerify {
  // Retourne le hash SHA-256 hex (64 chars) d'un fichier sur SD (ou "" si erreur)
  String computeSdSha256(const char* path, uint32_t* outSize = nullptr);
}

namespace BgTasks {
  int activeCount();
  void tickAll();
}
