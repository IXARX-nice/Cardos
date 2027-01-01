#pragma once
#include <Arduino.h>
#include <vector>

struct OtaDownloadedBin {
  String name;
  uint32_t size;
};

// Gestionnaire OTA GitHub Releases -> /cardos/ota/cardos-adv-<ver>.bin (M5Launcher)
// Conserve TOUTES les versions telechargees pour permettre le rollback depuis M5Launcher.
class OtaManager {
public:
  bool checking() const { return _checking; }
  bool downloading() const { return _downloading; }
  bool hasUpdate() const { return _hasUpdate; }
  bool checkedOnce() const { return _checkedOnce; }
  const String& latestTag() const { return _latestTag; }
  const String& lastErr() const { return _err; }
  const String& lastSavedPath() const { return _savedPath; }
  float progress() const { return _progress; }
  uint32_t expectedSize() const { return _expectedSize; }
  uint32_t downloadedBytes() const { return _dlBytes; }

  void checkAsync();
  void startDownloadAsync();
  void cancel();
  void tick(); // notifications toast legeres depuis main loop

  std::vector<OtaDownloadedBin> listDownloaded() const;
  bool deleteDownloaded(const String& name);

private:
  volatile bool _checking = false;
  volatile bool _downloading = false;
  volatile bool _cancel = false;
  volatile bool _hasUpdate = false;
  volatile bool _checkedOnce = false;
  volatile bool _notifyReady = false;
  volatile bool _dlDoneOk = false;
  volatile uint32_t _expectedSize = 0;
  volatile uint32_t _dlBytes = 0;
  volatile float _progress = 0.0f;
  String _latestTag;
  String _dlUrl;
  String _expectedSha256; // hex sans prefixe "sha256:"
  String _err;
  String _savedPath;

  static void checkTaskEntry(void* arg);
  static void dlTaskEntry(void* arg);
  void runCheck();
  void runDownload();
};

extern OtaManager OTA_MGR;
