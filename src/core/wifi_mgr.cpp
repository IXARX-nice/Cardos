#include "core/ota_mgr.h"
#include "core/wifi_mgr.h"
#include "core/i18n.h"
#include "core/storage.h"
#include "core/system.h"
#include "core/ui.h"
#include "core/audio.h"
#include "config.h"
#include <time.h>

WifiManager WIFI_MGR;

static const char* WIFI_FILE = DIR_SYSTEM "/wifi.txt";

void WifiManager::begin() {
  loadSaved();
  autoReconnect = SYS.s.wifiAutoBoot;
  if (SYS.s.wifiAutoBoot) {
    setEnabled(true);
    if (!_saved.empty()) {
      _savedTryIdx = (int)_saved.size() - 1;
      connectBestSaved();
    }
  } else {
    _enabled = false;
    _state = WifiState::Off;
  }
}

void WifiManager::setEnabled(bool on) {
  _enabled = on;
  SYS.s.wifiOn = on;
  if (on) {
    _manualDisconnect = false;
    _retryCount = 0;
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false); // gere proprement par notre backoff
    _state = (WiFi.status() == WL_CONNECTED) ? WifiState::Connected : WifiState::Idle;
  } else {
    cancelScan();
    _connecting = false;
    _manualDisconnect = true;
    _ntpStarted = false;
    _activeSsid = "";
    _lastErr = "";
    _retryCount = 0;
    _nextRetryMs = 0;
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    _state = WifiState::Off;
  }
}

void WifiManager::loadSaved() {
  _saved.clear();
  if (!STO.sdOk) return;
  fs::FS* fs = STO.fsByIndex(0);
  if (!fs || !fs->exists(WIFI_FILE)) return;
  String raw = STO.readFile(fs, WIFI_FILE, 8192);
  int start = 0;
  while (start < (int)raw.length()) {
    int nl = raw.indexOf('\n', start);
    String line = (nl < 0) ? raw.substring(start) : raw.substring(start, nl);
    line.replace("\r", "");
    int tab = line.indexOf('\t');
    if (tab > 0) {
      SavedNet sn;
      sn.ssid = line.substring(0, tab);
      sn.pass = line.substring(tab + 1);
      sn.ssid.trim();
      if (sn.ssid.length() > 0) _saved.push_back(sn);
    }
    if (nl < 0) break;
    start = nl + 1;
  }
}

bool WifiManager::persistSaved() {
  if (!STO.sdOk) return false;
  fs::FS* fs = STO.fsByIndex(0);
  if (!fs) return false;
  STO.ensureParentDirs(fs, WIFI_FILE);
  String out;
  for (size_t i = 0; i < _saved.size(); i++) {
    out += _saved[i].ssid + "\t" + _saved[i].pass + "\n";
  }
  File f = fs->open(WIFI_FILE, FILE_WRITE);
  if (!f) return false;
  size_t w = out.length() > 0 ? f.write((const uint8_t*)out.c_str(), out.length()) : 0;
  f.flush();
  f.close();
  return (w == out.length());
}

bool WifiManager::saveNetwork(const String& ssid, const String& pass) {
  if (ssid.length() == 0) return false;
  // Place le reseau le plus recent en fin de liste (prioritaire)
  for (size_t i = 0; i < _saved.size(); i++) {
    if (_saved[i].ssid == ssid) {
      _saved.erase(_saved.begin() + (int)i);
      break;
    }
  }
  SavedNet sn;
  sn.ssid = ssid;
  sn.pass = pass;
  _saved.push_back(sn);
  if (_saved.size() > 16) _saved.erase(_saved.begin());
  return persistSaved();
}

bool WifiManager::forgetNetwork(const String& ssid) {
  for (size_t i = 0; i < _saved.size(); i++) {
    if (_saved[i].ssid == ssid) {
      _saved.erase(_saved.begin() + (int)i);
      persistSaved();
      if (_activeSsid == ssid && isConnected()) disconnect(true);
      return true;
    }
  }
  return false;
}

String WifiManager::passwordFor(const String& ssid) const {
  for (size_t i = 0; i < _saved.size(); i++) {
    if (_saved[i].ssid == ssid) return _saved[i].pass;
  }
  return "";
}

bool WifiManager::isSaved(const String& ssid) const {
  for (size_t i = 0; i < _saved.size(); i++) {
    if (_saved[i].ssid == ssid) return true;
  }
  return false;
}

bool WifiManager::startScan() {
  if (!_enabled) setEnabled(true);
  if (_scanning) return true;
  WiFi.scanDelete();
  int res = WiFi.scanNetworks(true, false);
  if (res == WIFI_SCAN_FAILED) {
    _lastErr = L3("Scan impossible", "Scan failed", "Scan fallito");
    _state = WifiState::Error;
    return false;
  }
  _scanning = true;
  _scanStartMs = millis();
  _lastErr = "";
  _state = WifiState::Scanning;
  return true;
}

void WifiManager::cancelScan() {
  if (!_scanning) return;
  WiFi.scanDelete();
  _scanning = false;
  updateState();
}

void WifiManager::connect(const String& ssid, const String& pass, bool save) {
  if (ssid.length() == 0) return;
  if (!_enabled) setEnabled(true);
  cancelScan();
  _manualDisconnect = false;
  _pendingSsid = ssid;
  _pendingPass = pass;
  _pendingSave = save;
  _connecting = true;
  _connectStartMs = millis();
  _lastErr = "";
  _ntpStarted = false;
  WiFi.disconnect(false);
  WiFi.begin(ssid.c_str(), pass.length() ? pass.c_str() : nullptr);
  _state = WifiState::Connecting;
}

void WifiManager::disconnect(bool disableAutoReconnect) {
  if (disableAutoReconnect) _manualDisconnect = true;
  _connecting = false;
  _activeSsid = "";
  _ntpStarted = false;
  _nextRetryMs = 0;
  WiFi.disconnect(true);
  updateState();
}

void WifiManager::connectBestSaved() {
  if (_saved.empty()) return;
  if (_savedTryIdx < 0 || _savedTryIdx >= (int)_saved.size()) {
    _savedTryIdx = (int)_saved.size() - 1;
  }
  const SavedNet& sn = _saved[(size_t)_savedTryIdx];
  connect(sn.ssid, sn.pass, false);
}

uint32_t WifiManager::backoffMs() const {
  if (_retryCount == 0) return 5000u;
  if (_retryCount == 1) return 10000u;
  if (_retryCount == 2) return 20000u;
  return 30000u;
}

void WifiManager::scheduleRetry() {
  if (!autoReconnect || !_enabled || _manualDisconnect || _saved.empty()) return;
  _nextRetryMs = millis() + backoffMs();
  if (_retryCount < 20) _retryCount++;
  // Alterne entre les reseaux enregistres
  if (_saved.size() > 1) {
    _savedTryIdx--;
    if (_savedTryIdx < 0) _savedTryIdx = (int)_saved.size() - 1;
  }
}

uint32_t WifiManager::nextRetryInSec() const {
  if (_nextRetryMs == 0 || isConnected() || _connecting) return 0;
  int32_t diff = (int32_t)(_nextRetryMs - millis());
  return diff > 0 ? (uint32_t)((diff + 999) / 1000) : 0;
}

void WifiManager::updateState() {
  if (!_enabled) _state = WifiState::Off;
  else if (_scanning) _state = WifiState::Scanning;
  else if (_connecting) _state = WifiState::Connecting;
  else if (WiFi.status() == WL_CONNECTED) _state = WifiState::Connected;
  else if (_lastErr.length() > 0) _state = WifiState::Error;
  else _state = WifiState::Idle;
}

String WifiManager::statusLabel() const {
  switch (_state) {
    case WifiState::Off:        return L3("Desactive", "Disabled", "Disattivato");
    case WifiState::Idle:       return L3("Pret", "Ready", "Pronto");
    case WifiState::Scanning:   return L3("Scan...", "Scanning...", "Scansione...");
    case WifiState::Connecting: return L3("Connexion...", "Connecting...", "Connessione...");
    case WifiState::Connected:  return _activeSsid.length() ? _activeSsid : WiFi.SSID();
    case WifiState::Error:      return _lastErr.length() ? _lastErr : L3("Erreur", "Error", "Errore");
  }
  return "?";
}

void WifiManager::tick() {
  if (!_enabled) return;

  // 1. Sondage scan asynchrone
  if (_scanning) {
    int n = WiFi.scanComplete();
    if (n != WIFI_SCAN_RUNNING) {
      _scanning = false;
      _scanned.clear();
      if (n > 0) {
        for (int i = 0; i < n; i++) {
          String ssid = WiFi.SSID(i);
          if (ssid.length() == 0) continue;
          int32_t rssi = WiFi.RSSI(i);
          // Deduplication par SSID : garde le signal le plus fort
          bool dup = false;
          for (size_t j = 0; j < _scanned.size(); j++) {
            if (_scanned[j].ssid == ssid) {
              dup = true;
              if (rssi > _scanned[j].rssi) {
                _scanned[j].rssi = rssi;
                _scanned[j].ch = (uint8_t)WiFi.channel(i);
                _scanned[j].enc = (wifi_auth_mode_t)WiFi.encryptionType(i);
              }
              break;
            }
          }
          if (!dup) {
            ScannedNet sn;
            sn.ssid = ssid;
            sn.rssi = rssi;
            sn.ch = (uint8_t)WiFi.channel(i);
            sn.enc = (wifi_auth_mode_t)WiFi.encryptionType(i);
            _scanned.push_back(sn);
          }
        }
        // Tri RSSI decroissant
        for (size_t i = 0; i < _scanned.size(); i++) {
          for (size_t j = i + 1; j < _scanned.size(); j++) {
            if (_scanned[j].rssi > _scanned[i].rssi) {
              ScannedNet tmp = _scanned[i];
              _scanned[i] = _scanned[j];
              _scanned[j] = tmp;
            }
          }
        }
      }
      WiFi.scanDelete();
      updateState();
    } else if (millis() - _scanStartMs > 12000) {
      cancelScan();
      _lastErr = L3("Timeout scan", "Scan timeout", "Timeout scan");
      _state = WifiState::Error;
    }
  }

  // 2. Suivi connexion en cours
  wl_status_t st = WiFi.status();
  if (_connecting) {
    if (st == WL_CONNECTED) {
      _connecting = false;
      _activeSsid = WiFi.SSID();
      _retryCount = 0;
      _nextRetryMs = 0;
      _lastErr = "";
      if (_pendingSave) saveNetwork(_pendingSsid, _pendingPass);
      if (!_ntpStarted) {
        _ntpStarted = true;
        configTime(0, 0, "pool.ntp.org", "time.google.com", "fr.pool.ntp.org");
        SYS.applyTimezone();
        if (!OTA_MGR.checkedOnce()) OTA_MGR.checkAsync();
      }
      toast("Wi-Fi: " + _activeSsid, 1600);
      AudioFX::ok();
      updateState();
    } else if (st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL ||
               millis() - _connectStartMs > 12000) {
      _connecting = false;
      _lastErr = (st == WL_NO_SSID_AVAIL) ? L3("Reseau introuvable", "Network not found", "Rete non trovata") : L3("Echec connexion", "Connect failed", "Connessione fallita");
      _state = WifiState::Error;
      scheduleRetry();
    }
    return;
  }

  // 3. Detection perte de connexion -> reconnexion arriere-plan
  if (st == WL_CONNECTED) {
    if (_activeSsid.length() == 0) _activeSsid = WiFi.SSID();
    _state = _scanning ? WifiState::Scanning : WifiState::Connected;
    return;
  }

  if (_activeSsid.length() > 0) {
    _activeSsid = "";
    _ntpStarted = false;
    scheduleRetry();
  }

  if (!_scanning && autoReconnect && !_manualDisconnect && !_saved.empty()) {
    if (_nextRetryMs == 0) scheduleRetry();
    else if ((int32_t)(millis() - _nextRetryMs) >= 0) {
      _nextRetryMs = 0;
      connectBestSaved();
    }
  }
  updateState();
}
