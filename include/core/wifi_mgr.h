#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <vector>

// =============================================================================
// CardOS ADV — Gestionnaire Wi-Fi asynchrone & arriere-plan (zero freeze)
// - Liste de reseaux enregistres (/cardos/system/wifi.txt) avec oubli / priorite
// - Reconnexion automatique en arriere-plan avec backoff (5 -> 10 -> 20 -> 30 s)
// - Scan asynchrone avec deduplication par SSID (garde le meilleur RSSI)
// - Synchronisation NTP automatique non-bloquante a la connexion
// =============================================================================

struct SavedNet {
  String ssid;
  String pass;
};

struct ScannedNet {
  String ssid;
  int32_t rssi;
  uint8_t ch;
  wifi_auth_mode_t enc;
};

enum class WifiState : uint8_t {
  Off = 0,
  Idle,
  Scanning,
  Connecting,
  Connected,
  Error
};

class WifiManager {
public:
  void begin();
  void tick(); // appele a chaque loop() — 100% non-bloquant

  void setEnabled(bool on);
  bool isEnabled() const { return _enabled; }
  WifiState state() const { return _state; }
  bool isConnected() const { return WiFi.status() == WL_CONNECTED; }
  bool isScanning() const { return _scanning; }
  bool isConnecting() const { return _connecting; }
  String statusLabel() const;
  String currentSsid() const { return _activeSsid; }
  String lastError() const { return _lastErr; }
  uint32_t scanElapsedMs() const { return _scanning ? (millis() - _scanStartMs) : 0; }
  uint32_t connectElapsedMs() const { return _connecting ? (millis() - _connectStartMs) : 0; }

  // Scan asynchrone
  bool startScan();
  void cancelScan();
  const std::vector<ScannedNet>& scanned() const { return _scanned; }

  // Connexion asynchrone
  void connect(const String& ssid, const String& pass, bool save = true);
  void disconnect(bool disableAutoReconnect = true);
  void connectBestSaved();

  // Reseaux enregistres
  void loadSaved();
  void saveNetwork(const String& ssid, const String& pass);
  bool forgetNetwork(const String& ssid);
  String passwordFor(const String& ssid) const;
  bool isSaved(const String& ssid) const;
  const std::vector<SavedNet>& saved() const { return _saved; }

  // Auto-reconnexion en arriere-plan
  bool autoReconnect = true;
  uint8_t retryCount() const { return _retryCount; }
  uint32_t nextRetryInSec() const;

private:
  bool _enabled = false;
  bool _scanning = false;
  bool _connecting = false;
  bool _manualDisconnect = false;
  bool _ntpStarted = false;
  WifiState _state = WifiState::Off;
  String _activeSsid;
  String _pendingSsid;
  String _pendingPass;
  bool _pendingSave = false;
  String _lastErr;
  uint32_t _scanStartMs = 0;
  uint32_t _connectStartMs = 0;
  uint32_t _nextRetryMs = 0;
  uint8_t _retryCount = 0;
  int _savedTryIdx = 0;
  std::vector<SavedNet> _saved;
  std::vector<ScannedNet> _scanned;

  void persistSaved();
  void updateState();
  void scheduleRetry();
  uint32_t backoffMs() const;
};

extern WifiManager WIFI_MGR;
