#include <SD.h>
#include "apps/apps.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/i18n.h"
#include "core/wifi_mgr.h"
#include "core/storage.h"
#include "core/ota_mgr.h"
#include "core/cyberdeck.h"
#include "core/logic3.h"
#include "core/extras.h"
#include "core/audio.h"
#include "ui/submenu.h"
#include <WiFi.h>
#include <LittleFS.h>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <time.h>
#include <stdio.h>
#include <vector>

struct BtItem {
  String name;
  String addr;
  int rssi;
};

static uint8_t stepDim(uint8_t cur, int dir) {
  static const uint8_t vals[6] = {0, 10, 15, 20, 25, 30};
  int idx = 0;
  for (int i = 0; i < 6; i++) if (vals[i] == cur) { idx = i; break; }
  idx = (idx + dir + 6) % 6;
  return vals[idx];
}

static String baseName(const String& path) {
  int sl = path.lastIndexOf('/');
  return (sl >= 0) ? path.substring(sl + 1) : path;
}

class SettingsApp : public AppBase {
public:
  const char* title() const override { return tr(StrId::APP_SETTINGS); }
  bool wantsEsc() const override { return !_prompt.active && _page == 0; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    _page = 0;
    _wifiTab = 0;
    _subSel = 0;
    _subScroll = 0;
    _btScanning = false;
    _confirmFormat = false;
    _prompt.active = false;
    _promptMode = 0;
    scanWallpapers();
    _menu.setEmbedded(true);
    _menu.setSplitWidth(122);
    rebuildItems();
    _menu.configure("OS", tr(StrId::SET_TITLE), _items, NITEMS);
    _menu.setSel(0);
  }

  void onExit() override { _prompt.active = false; }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      if (_prompt.update(in)) {
        if (!_prompt.cancelled) {
          if (_promptMode == 0) applyTimeInput();
          else if (_promptMode == 1) applyStoreUrl();
          else if (_promptMode == 2) applyWifiPass();
          else if (_promptMode == 3) applyPinInput();
        }
        rebuildItems();
      }
      draw();
      _prompt.draw();
      return;
    }

    if (_page == 1) {
      if (in.pEsc || in.pEnter || in.pSpace) { _page = 0; AudioFX::back(); }
      if (in.pressed('f')) {
        if (_confirmFormat) {
          bool ok = LittleFS.format();
          toast(ok ? "LittleFS OK" : L3("Err LFS", "LFS Err", "Err LFS"));
          _confirmFormat = false;
          if (ok) AudioFX::ok(); else AudioFX::err();
        } else {
          _confirmFormat = true;
          toast(L3("f x2 = Formater LittleFS", "f x2 = Format LittleFS", "f x2 = Formatta LittleFS"), 2500);
        }
      }
      draw();
      return;
    }

    if (_page == 2) { updateWifiHub(in); draw(); return; }
    if (_page == 3) { updateBtPage(in);  draw(); return; }
    if (_page == 4) { updateOtaPage(in); draw(); return; }
    if (_page == 5) { updateBackupPage(in); draw(); return; }
    if (_page == 6) { updateLogPage(in); draw(); return; }

    rebuildItems();
    SubMenuResult r = _menu.update(in);
    if (r.event == SubMenuEvent::SelectionChanged) {
      _confirmFormat = false;
    } else if (r.event == SubMenuEvent::AdjustedLeft) {
      adjust(r.itemIdx, -1);
      rebuildItems();
    } else if (r.event == SubMenuEvent::AdjustedRight) {
      adjust(r.itemIdx, 1);
      rebuildItems();
    } else if (r.event == SubMenuEvent::ItemActivated) {
      if (r.itemIdx <= 6 || r.itemIdx == 20 || r.itemIdx == 22) adjust(r.itemIdx, 1);
      else activate(r.itemIdx);
      rebuildItems();
    }
    draw();
  }

private:
  static constexpr int NITEMS = 26;
  SubMenu _menu;
  SubMenuItem _items[NITEMS];
  char _valBuf[NITEMS][28];
  TextPrompt _prompt;
  uint8_t _promptMode = 0;
  String _pendingWifiSsid;
  int _page = 0; // 0=menu, 1=about, 2=wifi, 3=bt, 4=ota, 5=backup, 6=log
  std::vector<OtaDownloadedBin> _otaBins;
  int _wifiTab = 0;
  int _subSel = 0, _subScroll = 0;
  bool _confirmFormat = false;
  bool _btScanning = false;
  std::vector<String> _walls;
  int _wallIdx = 0;
  std::vector<BtItem> _btList;

  void scanWallpapers() {
    _walls.clear();
    _walls.push_back("");
    fs::FS* fs = STO.defaultFs();
    if (!fs) return;
    auto list = STO.list(fs, DIR_WALLS);
    for (auto& e : list) {
      if (!e.isDir && STO.hasExt(e.name, ".bmp")) {
        _walls.push_back(String(DIR_WALLS) + "/" + e.name);
      }
    }
    _wallIdx = 0;
    for (size_t i = 0; i < _walls.size(); i++) {
      if (_walls[i] == SYS.s.wallpaperPath) { _wallIdx = (int)i; break; }
    }
  }

  void runBtQuickScan() {
    _btList.clear();
    _btScanning = true;
    draw();
    CANVAS->pushSprite(0, 0);
    if (!BLEDevice::getInitialized()) BLEDevice::init("CardputerADV");
    BLEScan* scan = BLEDevice::getScan();
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);
    BLEScanResults results = scan->start(3, false);
    int n = results.getCount();
    for (int i = 0; i < n && i < 20; i++) {
      BLEAdvertisedDevice dev = results.getDevice(i);
      BtItem it;
      it.name = dev.haveName() ? String(dev.getName().c_str()) : String(L3("(sans nom)", "(no name)", "(senza nome)"));
      it.addr = String(dev.getAddress().toString().c_str());
      it.rssi = dev.getRSSI();
      _btList.push_back(it);
    }
    scan->clearResults();
    BLEDevice::deinit(false);
    _btScanning = false;
    _subSel = 0;
    _subScroll = 0;
    toast(String(_btList.size()) + " BLE", 1200);
  }

  void updateWifiHub(const InputState& in) {
    if (in.pEsc) { _page = 0; AudioFX::back(); return; }
    if (in.pTab) {
      _wifiTab = (_wifiTab + 1) % 3;
      _subSel = 0; _subScroll = 0;
      if (_wifiTab == 1 && WIFI_MGR.isEnabled() && WIFI_MGR.scanned().empty() && !WIFI_MGR.isScanning()) {
        WIFI_MGR.startScan();
      }
      AudioFX::tabSwitch();
      return;
    }
    if (in.pShiftTab) {
      _wifiTab = (_wifiTab + 2) % 3;
      _subSel = 0; _subScroll = 0;
      AudioFX::tabSwitch();
      return;
    }
    if (_wifiTab == 0) {
      const int n = 5;
      if (in.pDown && _subSel < n - 1) { _subSel++; AudioFX::navTick(); }
      if (in.pUp   && _subSel > 0)     { _subSel--; AudioFX::navTick(); }
      if (in.pEnter || in.pSpace) {
        switch (_subSel) {
          case 0:
            WIFI_MGR.setEnabled(!WIFI_MGR.isEnabled());
            toast(WIFI_MGR.isEnabled() ? "Wi-Fi ON" : "Wi-Fi OFF", 1000);
            AudioFX::click();
            break;
          case 1:
            SYS.setWifiAutoBoot(!SYS.s.wifiAutoBoot);
            toast(SYS.s.wifiAutoBoot ? "Auto-boot ON" : "Auto-boot OFF", 1000);
            AudioFX::click();
            break;
          case 2:
            if (!WIFI_MGR.isEnabled()) WIFI_MGR.setEnabled(true);
            WIFI_MGR.startScan();
            _wifiTab = 1; _subSel = 0; _subScroll = 0;
            AudioFX::tabSwitch();
            break;
          case 3:
            if (!WIFI_MGR.isEnabled()) WIFI_MGR.setEnabled(true);
            WIFI_MGR.loadSaved();
            if (WIFI_MGR.saved().empty()) { toast(tr(StrId::WIFI_NONE_SAVED), 1200); AudioFX::err(); }
            else { WIFI_MGR.connectBestSaved(); toast("...", 900); AudioFX::ok(); }
            break;
          case 4:
            WIFI_MGR.disconnect(true);
            toast(tr(StrId::OFFLINE), 1000);
            AudioFX::back();
            break;
        }
      }
    } else if (_wifiTab == 1) {
      if (in.pressed('r')) {
        if (!WIFI_MGR.isEnabled()) WIFI_MGR.setEnabled(true);
        WIFI_MGR.startScan();
        _subSel = 0; _subScroll = 0;
        AudioFX::click();
        return;
      }
      const auto& list = WIFI_MGR.scanned();
      int n = (int)list.size();
      if (n > 0) {
        if (in.pDown && _subSel < n - 1) { _subSel++; AudioFX::navTick(); }
        if (in.pUp   && _subSel > 0)     { _subSel--; AudioFX::navTick(); }
        if (in.pEnter || in.pSpace) {
          const ScannedNet& sn = list[(size_t)_subSel];
          String savedPw = WIFI_MGR.passwordFor(sn.ssid);
          if (sn.enc == WIFI_AUTH_OPEN) {
            WIFI_MGR.connect(sn.ssid, "", true);
            toast(sn.ssid, 1200);
            AudioFX::ok();
          } else if (savedPw.length() > 0) {
            WIFI_MGR.connect(sn.ssid, savedPw, true);
            toast(sn.ssid, 1200);
            AudioFX::ok();
          } else {
            _pendingWifiSsid = sn.ssid;
            _promptMode = 2;
            _prompt.open(String(tr(StrId::WIFI_PASS_PROMPT)) + sn.ssid, "", true, 64);
          }
        }
      }
    } else {
      const auto& saved = WIFI_MGR.saved();
      int n = (int)saved.size();
      if (n > 0) {
        if (in.pDown && _subSel < n - 1) { _subSel++; AudioFX::navTick(); }
        if (in.pUp   && _subSel > 0)     { _subSel--; AudioFX::navTick(); }
        if (in.pEnter || in.pSpace) {
          const SavedNet& sn = saved[(size_t)_subSel];
          if (!WIFI_MGR.isEnabled()) WIFI_MGR.setEnabled(true);
          WIFI_MGR.connect(sn.ssid, sn.pass, false);
          toast(sn.ssid, 1200);
          AudioFX::ok();
        }
        if (in.pDel || in.pBackspace || in.pressed('x')) {
          String ssid = saved[(size_t)_subSel].ssid;
          WIFI_MGR.forgetNetwork(ssid);
          if (_subSel >= (int)WIFI_MGR.saved().size() && _subSel > 0) _subSel--;
          toast(String(L3("Suppr: ", "Del: ", "Rim: ")) + ssid, 1100);
          AudioFX::notify();
        }
      }
    }
  }

  void applyWifiPass() {
    String pw = _prompt.value;
    if (_pendingWifiSsid.length() == 0) return;
    if (!WIFI_MGR.isEnabled()) WIFI_MGR.setEnabled(true);
    bool savedOk = WIFI_MGR.saveNetwork(_pendingWifiSsid, pw);
    WIFI_MGR.connect(_pendingWifiSsid, pw, true);
    toast(savedOk ? _pendingWifiSsid : String(L3("Err SD wifi.txt", "SD wifi.txt err", "Err SD wifi.txt")), 1600);
    if (savedOk) AudioFX::ok(); else AudioFX::err();
  }

  void updateBtPage(const InputState& in) {
    if (in.pEsc) { _page = 0; AudioFX::back(); return; }
    if (in.pressed('r')) { runBtQuickScan(); return; }
    int n = (int)_btList.size();
    if (n > 0) {
      if (in.pDown && _subSel < n - 1) { _subSel++; AudioFX::navTick(); }
      if (in.pUp   && _subSel > 0)     { _subSel--; AudioFX::navTick(); }
    }
  }

  void rebuildItems() {
    snprintf(_valBuf[0], 28, "%s (%s)", langName(SYS.lang()), langCode(SYS.lang()));
    snprintf(_valBuf[1], 28, "%s", SYS.theme().name);
    snprintf(_valBuf[2], 28, "%s", M3_STYLE_NAMES[SYS.s.m3Style % 5]);
    snprintf(_valBuf[3], 28, "%d%%", (int)(SYS.s.brightness * 100 / 255));
    snprintf(_valBuf[4], 28, "%d%%", (int)(SYS.s.volume * 100 / 255));
    if (SYS.s.dimTimeoutSec == 0) snprintf(_valBuf[5], 28, "OFF");
    else snprintf(_valBuf[5], 28, "%us", (unsigned)SYS.s.dimTimeoutSec);
    if (SYS.s.wallpaperPath.length() == 0) snprintf(_valBuf[6], 28, "%s", tr(StrId::SET_THEME));
    else {
      String bn = baseName(SYS.s.wallpaperPath);
      if (bn.length() > 13) bn = bn.substring(0, 12) + ".";
      snprintf(_valBuf[6], 28, "%s", bn.c_str());
    }
    snprintf(_valBuf[7], 28, "%s", SYS.s.wallDynamicColor ? "ON" : "OFF");
    snprintf(_valBuf[8], 28, "%s", SYS.s.hudScreensaver ? "ON" : "OFF");
    snprintf(_valBuf[9], 28, "%s", SYS.s.silent ? "ON" : "OFF");
    if (WIFI_MGR.isConnected()) {
      String s = WiFi.SSID();
      if (s.length() > 12) s = s.substring(0, 11) + ".";
      snprintf(_valBuf[10], 28, "%s", s.c_str());
    } else if (WIFI_MGR.isEnabled()) {
      snprintf(_valBuf[10], 28, "ON (%u)", (unsigned)WIFI_MGR.saved().size());
    } else {
      snprintf(_valBuf[10], 28, "OFF");
    }
    snprintf(_valBuf[11], 28, "%s", SYS.s.btOn ? "ON" : "OFF");
    snprintf(_valBuf[12], 28, "%u", (unsigned)_btList.size());
    snprintf(_valBuf[13], 28, "%s", SYS.s.kbdLock ? "ON" : "OFF");
    snprintf(_valBuf[14], 28, "%s", SYS.clockValid() ? SYS.timeStr().c_str() : L3("Sync", "Sync", "Sincr"));
    snprintf(_valBuf[15], 28, "HHMM");
    snprintf(_valBuf[16], 28, "%s", SYS.s.storeUrl.length() ? "URL" : "GitHub");
    snprintf(_valBuf[17], 28, CARDOS_VERSION);
    snprintf(_valBuf[18], 28, tr(StrId::SET_REBOOT));
    snprintf(_valBuf[19], 28, "%s", OTA_MGR.hasUpdate() ? OTA_MGR.latestTag().c_str() : CARDOS_VERSION);
    const char* pwrNames[3] = {"Eco 80M", "Norm 160M", "Perf 240M"};
    snprintf(_valBuf[20], 28, "%s", pwrNames[SYS.s.powerProfile % 3]);
    snprintf(_valBuf[21], 28, "%s", SYS.s.dnd ? "ON" : "OFF");
    const char* tzNames[6] = {"UTC", "Paris", "London", "NY", "LA", "Tokyo"};
    snprintf(_valBuf[22], 28, "%s", tzNames[SYS.s.tzIndex % 6]);
    snprintf(_valBuf[23], 28, "%s", PinLock::isSet() ? "ON" : "OFF");
    snprintf(_valBuf[24], 28, "JSON");
    snprintf(_valBuf[25], 28, "LOG");

    _items[0]  = {tr(StrId::SET_LANG),     tr(StrId::SET_LANG_DESC),     "< >", _valBuf[0],  3, false, 0.f, th().primary};
    _items[1]  = {tr(StrId::SET_THEME),    tr(StrId::SET_THEME_DESC),    "< >", _valBuf[1],  3, false, 0.f, th().primary};
    _items[2]  = {tr(StrId::SET_STYLE),    tr(StrId::SET_STYLE_DESC),    "< >", _valBuf[2],  3, false, 0.f, th().secondary};
    _items[3]  = {tr(StrId::SET_BRIGHT),   tr(StrId::SET_BRIGHT_DESC),   "< >", _valBuf[3],  2, false, SYS.s.brightness / 255.f, 0};
    _items[4]  = {tr(StrId::SET_VOL),      tr(StrId::SET_VOL_DESC),      "< >", _valBuf[4],  2, false, SYS.s.volume / 255.f, 0};
    _items[5]  = {tr(StrId::SET_DIM),      tr(StrId::SET_DIM_DESC),      "< >", _valBuf[5],  3, false, 0.f, 0};
    _items[6]  = {tr(StrId::SET_WALL),     tr(StrId::SET_WALL_DESC),     "< >", _valBuf[6],  3, false, 0.f, 0};
    _items[7]  = {tr(StrId::SET_WALL_DYN), tr(StrId::SET_WALL_DYN_DESC), "ENT", _valBuf[7],  1, SYS.s.wallDynamicColor, 0.f, 0};
    _items[8]  = {tr(StrId::SET_HUD),      tr(StrId::SET_HUD_DESC),      "ENT", _valBuf[8],  1, SYS.s.hudScreensaver, 0.f, 0};
    _items[9]  = {tr(StrId::SET_SILENT),   tr(StrId::SET_SILENT_DESC),   "ENT", _valBuf[9],  1, SYS.s.silent, 0.f, 0};
    _items[10] = {tr(StrId::SET_WIFI),     tr(StrId::SET_WIFI_DESC),     "ENT", _valBuf[10], 3, false, 0.f, th().primary};
    _items[11] = {tr(StrId::SET_BT),       tr(StrId::SET_BT_DESC),       "ENT", _valBuf[11], 1, SYS.s.btOn, 0.f, 0};
    _items[12] = {tr(StrId::SET_BT_DEV),   tr(StrId::SET_BT_DEV_DESC),   "ENT", _valBuf[12], 3, false, 0.f, 0};
    _items[13] = {tr(StrId::SET_LOCK),     tr(StrId::SET_LOCK_DESC),     "ENT", _valBuf[13], 1, SYS.s.kbdLock, 0.f, 0};
    _items[14] = {tr(StrId::SET_NTP),      tr(StrId::SET_NTP_DESC),      "ENT", _valBuf[14], 0, false, 0.f, 0};
    _items[15] = {tr(StrId::SET_TIME),     tr(StrId::SET_TIME_DESC),     "ENT", _valBuf[15], 0, false, 0.f, 0};
    _items[16] = {tr(StrId::SET_STORE),    tr(StrId::SET_STORE_DESC),    "ENT", _valBuf[16], 0, false, 0.f, th().primary};
    _items[17] = {tr(StrId::SET_ABOUT),    tr(StrId::SET_ABOUT_DESC),    "ENT", _valBuf[17], 3, false, 0.f, 0};
    _items[18] = {tr(StrId::SET_REBOOT),   tr(StrId::SET_REBOOT_DESC),   "ENT", _valBuf[18], 0, false, 0.f, th().amber};
    _items[19] = {L3("Mise a jour OTA", "OTA Update", "Aggiorn. OTA"), L3("GitHub -> /cardos/ota", "GitHub -> /cardos/ota", "GitHub -> /cardos/ota"), "ENT", _valBuf[19], 3, false, 0.f, OTA_MGR.hasUpdate() ? th().amber : th().primary};
    _items[20] = {L3("Profil CPU", "CPU Profile", "Profilo CPU"), L3("80 / 160 / 240 MHz", "80 / 160 / 240 MHz", "80 / 160 / 240 MHz"), "< >", _valBuf[20], 3, false, 0.f, th().ok};
    _items[21] = {L3("Ne pas deranger", "Do Not Disturb", "Non disturbare"), L3("Coupe bips & alarmes", "Mute beeps & alarms", "Silenzia bip/allarmi"), "ENT", _valBuf[21], 1, SYS.s.dnd, 0.f, th().tertiary};
    _items[22] = {L3("Fuseau horaire", "Timezone (DST)", "Fuso orario"), L3("Heure locale auto", "Auto local time DST", "Ora locale DST auto"), "< >", _valBuf[22], 3, false, 0.f, 0};
    _items[23] = {L3("Code PIN", "PIN Lock", "Codice PIN"), L3("4 chiffres au boot", "4-digit boot lock", "Blocco 4 cifre boot"), "ENT", _valBuf[23], 1, PinLock::isSet(), 0.f, th().amber};
    _items[24] = {L3("Sauvegarde", "Backup Config", "Backup Config"), L3("backup.json sur SD", "backup.json on SD", "backup.json su SD"), "ENT", _valBuf[24], 3, false, 0.f, 0};
    _items[25] = {L3("Journal systeme", "Boot / Crash Log", "Log di sistema"), L3("/cardos/system/boot.log", "/cardos/system/boot.log", "/cardos/system/boot.log"), "ENT", _valBuf[25], 3, false, 0.f, 0};
    _menu.configure("OS", tr(StrId::SET_TITLE), _items, NITEMS);
  }

  void adjust(int i, int dir) {
    switch (i) {
      case 0: {
        int v = ((int)SYS.lang() + dir + 3) % 3;
        SYS.setLang((Lang)v, true);
        toast(langName((Lang)v), 1000);
        break;
      }
      case 20: SYS.setPowerProfile((uint8_t)((SYS.s.powerProfile + dir + 3) % 3)); AudioFX::navTick(); break;
      case 22: SYS.setTzIndex((uint8_t)((SYS.s.tzIndex + dir + 6) % 6)); AudioFX::navTick(); break;
      case 1: {
        int v = ((int)SYS.s.theme + dir + THEME_COUNT) % THEME_COUNT;
        SYS.s.theme = (uint8_t)v;
        SYS.rebuildTheme();
        SYS.save();
        toast(SYS.theme().name, 900);
        break;
      }
      case 2: {
        int v = ((int)SYS.s.m3Style + dir + 5) % 5;
        SYS.setM3Style((uint8_t)v);
        toast(M3_STYLE_NAMES[v], 900);
        break;
      }
      case 3: {
        int v = (int)SYS.s.brightness + dir * 16;
        if (v < 10) v = 10; if (v > 255) v = 255;
        SYS.setBrightness((uint8_t)v);
        break;
      }
      case 4: {
        int v = (int)SYS.s.volume + dir * 16;
        if (v < 0) v = 0; if (v > 255) v = 255;
        SYS.setVolume((uint8_t)v);
        break;
      }
      case 5: {
        SYS.setDimTimeout(stepDim(SYS.s.dimTimeoutSec, dir));
        char buf[24];
        if (SYS.s.dimTimeoutSec == 0) snprintf(buf, sizeof(buf), "Auto-dim OFF");
        else snprintf(buf, sizeof(buf), "Auto-dim %us", (unsigned)SYS.s.dimTimeoutSec);
        toast(buf, 1000);
        break;
      }
      case 6: {
        if (_walls.empty()) break;
        _wallIdx = (_wallIdx + dir + (int)_walls.size()) % (int)_walls.size();
        SYS.setWallpaper(_walls[_wallIdx]);
        toast(_wallIdx == 0 ? tr(StrId::SET_THEME) : baseName(_walls[_wallIdx]), 1100);
        break;
      }
      default: break;
    }
  }

  void applyTimeInput() {
    String v = _prompt.value;
    v.replace(":", "");
    if (v.length() < 3) { toast(L3("Format HHMM !", "Use HHMM!", "Formato HHMM!")); AudioFX::err(); return; }
    int h, m;
    if (v.length() == 3) { h = v[0] - '0'; m = (v[1] - '0') * 10 + (v[2] - '0'); }
    else { h = (v[0] - '0') * 10 + (v[1] - '0'); m = (v[2] - '0') * 10 + (v[3] - '0'); }
    if (h < 0 || h > 23 || m < 0 || m > 59) { toast(L3("Format HHMM !", "Use HHMM!", "Formato HHMM!")); AudioFX::err(); return; }
    if (SYS.setClock(h, m)) { toast(SYS.timeStr()); AudioFX::ok(); }
    else { toast(L3("Erreur", "Error", "Errore")); AudioFX::err(); }
  }

  void applyStoreUrl() {
    String u = _prompt.value;
    u.trim();
    SYS.setStoreUrl(u);
    toast(tr(StrId::SAVE), 1200);
    AudioFX::ok();
  }

  void activate(int i) {
    switch (i) {
      case 7:  SYS.setWallDynamicColor(!SYS.s.wallDynamicColor); break;
      case 8:  SYS.setHudScreensaver(!SYS.s.hudScreensaver); break;
      case 9:  SYS.setSilent(!SYS.s.silent); break;
      case 10: _page = 2; _wifiTab = 0; _subSel = 0; _subScroll = 0; WIFI_MGR.loadSaved(); break;
      case 11: SYS.setBt(!SYS.s.btOn); toast(SYS.s.btOn ? "BT ON" : "BT OFF"); break;
      case 12: _page = 3; _subSel = 0; _subScroll = 0; if (_btList.empty()) runBtQuickScan(); break;
      case 13: SYS.s.kbdLock = !SYS.s.kbdLock; SYS.save(); break;
      case 14:
        if (!WIFI_MGR.isEnabled()) WIFI_MGR.setEnabled(true);
        toast(L3("Sync NTP...", "NTP sync...", "Sincr NTP..."));
        if (SYS.syncNtp()) { toast(SYS.timeStr()); AudioFX::ok(); }
        else { toast(L3("Echec NTP", "NTP failed", "NTP fallito")); AudioFX::err(); }
        break;
      case 15: _promptMode = 0; _prompt.open(L3("Heure (HHMM)", "Time (HHMM)", "Ora (HHMM)"), SYS.clockValid() ? SYS.timeStr() : "1200", false, 5); break;
      case 16: _promptMode = 1; _prompt.open("URL index.json", SYS.s.storeUrl, false, 160); break;
      case 17: _page = 1; break;
      case 18: SYS.reboot(); break;
      case 19: _page = 4; _subSel = 0; _subScroll = 0; _otaBins = OTA_MGR.listDownloaded(); break;
      case 21: SYS.setDnd(!SYS.s.dnd); break;
      case 23:
        if (PinLock::isSet()) { PinLock::clearPin(); toast(L3("PIN retire", "PIN cleared", "PIN rimosso")); }
        else { _promptMode = 3; _prompt.open(L3("Nouveau PIN (4 ch.)", "New PIN (4 digits)", "Nuovo PIN (4 cifre)"), "", true, 4); }
        break;
      case 24: _page = 5; break;
      case 25: _page = 6; break;
      default: break;
    }
  }

  void drawAbout() {
    const Theme& t = th();
    clearBg();
    cardOutlined(6, CONTENT_Y + 3, scrW() - 12, scrH() - CONTENT_Y - 17,
                 t.surfaceContainer, t.outlineVariant, Shape::CARD);
    CANVAS->setFont(&fonts::Font0);
    struct Line { const char* k; String v; };
    Line lines[] = {
      {"OS", CARDOS_NAME " " CARDOS_VERSION},
      {L3("Langue", "Lang", "Lingua"), String(langName(SYS.lang()))},
      {"SoC", String(ESP.getChipModel()) + " @" + String((int)ESP.getCpuFreqMHz()) + "MHz"},
      {"Flash", STO.fmtSize(ESP.getFlashChipSize())},
      {"Heap", STO.fmtSize(ESP.getFreeHeap())},
      {"SD", STO.sdOk ? STO.fmtSize(STO.freeBytes(STO.fsByIndex(0))) : "OFF"},
      {L3("Theme", "Theme", "Tema"), String(SYS.theme().name) + " / " + M3_STYLE_NAMES[SYS.s.m3Style % 5]},
    };
    int y = CONTENT_Y + 9;
    for (auto& l : lines) {
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(l.k, 14, y);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(top_right);
      char vbuf[36];
      truncateText(l.v.c_str(), 150, vbuf, sizeof(vbuf));
      CANVAS->drawString(vbuf, scrW() - 14, y);
      CANVAS->setTextDatum(top_left);
      y += 12;
    }
    drawFooterBar(tr(StrId::SET_ABOUT_FOOTER));
  }

  void drawWifiHub() {
    const Theme& t = th();
    clearBg();
    const char* TABS[3] = {tr(StrId::WIFI_TAB_STATE), tr(StrId::WIFI_TAB_SCAN), tr(StrId::WIFI_TAB_SAVED)};
    drawTabBar(TABS, 3, _wifiTab, CONTENT_Y + 1);
    int y0 = CONTENT_Y + 20;

    if (_wifiTab == 0) {
      cardOutlined(6, y0, scrW() - 12, 16, t.surfaceContainer,
                   WIFI_MGR.isConnected() ? t.ok : t.outlineVariant, 6);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(WIFI_MGR.isConnected() ? t.ok : t.text);
      String stLine = WIFI_MGR.isConnected()
        ? (String("OK: ") + WiFi.SSID() + " " + WiFi.localIP().toString())
        : WIFI_MGR.statusLabel();
      char sbuf[48];
      truncateText(stLine.c_str(), scrW() - 24, sbuf, sizeof(sbuf));
      CANVAS->drawString(sbuf, 12, y0 + 4);

      std::vector<String> rows = {
        String("Wi-Fi: ") + (WIFI_MGR.isEnabled() ? tr(StrId::WIFI_ON_LBL) : tr(StrId::WIFI_OFF_LBL)),
        String(tr(StrId::WIFI_AUTOBOOT_LBL)) + (SYS.s.wifiAutoBoot ? "ON" : "OFF"),
        String(tr(StrId::WIFI_SCAN_BTN)),
        String(tr(StrId::WIFI_RECONN_BTN)) + " (" + WIFI_MGR.saved().size() + ")",
        String(tr(StrId::WIFI_DISCONN_BTN))
      };
      _subScroll = drawMenuList(6, y0 + 18, scrW() - 12, 12, rows, _subSel, _subScroll, t.primaryContainer, 14);
      drawFooterBar(tr(StrId::WIFI_FOOTER_STATE));
    } else if (_wifiTab == 1) {
      if (WIFI_MGR.isScanning()) {
        cardOutlined(16, y0 + 18, scrW() - 32, 42, t.surfaceContainer, t.primary, Shape::CARD);
        CANVAS->setFont(&fonts::Font0);
        CANVAS->setTextColor(t.primary);
        CANVAS->setTextDatum(middle_center);
        CANVAS->drawString(tr(StrId::WIFI_SCANNING), scrW() / 2, y0 + 39);
        CANVAS->setTextDatum(top_left);
      } else {
        const auto& list = WIFI_MGR.scanned();
        if (list.empty()) {
          cardOutlined(12, y0 + 18, scrW() - 24, 42, t.surfaceContainer, t.outlineVariant, Shape::CARD);
          CANVAS->setFont(&fonts::Font0);
          CANVAS->setTextColor(t.sub);
          CANVAS->setTextDatum(middle_center);
          CANVAS->drawString(tr(StrId::WIFI_NONE_SCAN), scrW() / 2, y0 + 39);
          CANVAS->setTextDatum(top_left);
        } else {
          std::vector<String> labels;
          for (size_t i = 0; i < list.size(); i++) {
            const ScannedNet& sn = list[i];
            String mark = WIFI_MGR.isSaved(sn.ssid) ? "* " : (sn.enc == WIFI_AUTH_OPEN ? "o " : "# ");
            char rb[16];
            snprintf(rb, sizeof(rb), " %ddB", (int)sn.rssi);
            labels.push_back(mark + sn.ssid + rb);
          }
          _subScroll = drawMenuList(6, y0, scrW() - 12, 13, labels, _subSel, _subScroll, t.primaryContainer, 14);
        }
      }
      drawFooterBar(tr(StrId::WIFI_FOOTER_SCAN));
    } else {
      const auto& saved = WIFI_MGR.saved();
      if (saved.empty()) {
        cardOutlined(12, y0 + 18, scrW() - 24, 42, t.surfaceContainer, t.outlineVariant, Shape::CARD);
        CANVAS->setFont(&fonts::Font0);
        CANVAS->setTextColor(t.sub);
        CANVAS->setTextDatum(middle_center);
        CANVAS->drawString(tr(StrId::WIFI_NONE_SAVED), scrW() / 2, y0 + 39);
        CANVAS->setTextDatum(top_left);
      } else {
        std::vector<String> labels;
        for (size_t i = 0; i < saved.size(); i++) {
          bool cur = WIFI_MGR.isConnected() && WiFi.SSID() == saved[i].ssid;
          labels.push_back((cur ? "[OK] " : "") + saved[i].ssid);
        }
        _subScroll = drawMenuList(6, y0, scrW() - 12, 13, labels, _subSel, _subScroll, t.primaryContainer, 14);
      }
      drawFooterBar(tr(StrId::WIFI_FOOTER_SAVED));
    }
  }

  void drawBtPage() {
    const Theme& t = th();
    clearBg();
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.secondary);
    CANVAS->drawString(_btScanning ? tr(StrId::BT_SCANNING) : tr(StrId::BT_TITLE), 8, CONTENT_Y + 2);
    if (_btList.empty()) {
      cardOutlined(10, CONTENT_Y + 24, scrW() - 20, 52, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(_btScanning ? tr(StrId::BT_SCANNING) : tr(StrId::BT_EMPTY), scrW() / 2, CONTENT_Y + 50);
      CANVAS->setTextDatum(top_left);
    } else {
      std::vector<String> labels;
      for (size_t i = 0; i < _btList.size(); i++) {
        char buf[48];
        snprintf(buf, sizeof(buf), "%s  %ddBm", _btList[i].name.c_str(), _btList[i].rssi);
        labels.push_back(buf);
      }
      _subScroll = drawMenuList(6, CONTENT_Y + 18, scrW() - 12, 14, labels, _subSel, _subScroll, t.secondaryContainer, 14);
    }
    drawFooterBar(tr(StrId::BT_FOOTER));
  }

  void applyPinInput() {
    String v = _prompt.value; v.trim();
    bool ok = (v.length() == 4);
    for (size_t i = 0; i < v.length(); i++) if (v[i] < '0' || v[i] > '9') ok = false;
    if (ok && PinLock::setPin(v.c_str())) { toast(L3("PIN active", "PIN enabled", "PIN attivo")); AudioFX::ok(); }
    else { toast(L3("4 chiffres requis", "4 digits required", "4 cifre richieste")); AudioFX::err(); }
  }

  void updateOtaPage(const InputState& in) {
    if (in.pEsc) { if (OTA_MGR.downloading()) OTA_MGR.cancel(); _page = 0; AudioFX::back(); return; }
    if (in.pressed('r')) { OTA_MGR.checkAsync(); AudioFX::click(); }
    if (in.pEnter && !OTA_MGR.downloading()) {
      if (OTA_MGR.hasUpdate()) OTA_MGR.startDownloadAsync();
      else OTA_MGR.checkAsync();
      AudioFX::ok();
    }
    if (in.pressed('v') && !_otaBins.empty() && _subSel < (int)_otaBins.size()) {
      uint32_t sz = 0;
      String fp = String(DIR_OTA) + "/" + _otaBins[_subSel].name;
      String hx = OtaVerify::computeSdSha256(fp.c_str(), &sz);
      bool okSz = CardLogic3::isValidOtaImageSize(sz);
      if (hx.length() == 64 && okSz) {
        toast("OK " + hx.substring(0, 8) + ".." + hx.substring(58), 2600);
        AudioFX::ok();
      } else {
        toast(L3("Image suspecte/taille KO", "Bad image size/hash", "Immagine non valida"), 2400);
        AudioFX::err();
      }
    }
    if (in.pressed('b')) { SYS.reboot(); }
    if (in.pDel && !_otaBins.empty() && _subSel < (int)_otaBins.size()) {
      OTA_MGR.deleteDownloaded(_otaBins[_subSel].name);
      _otaBins = OTA_MGR.listDownloaded();
      if (_subSel >= (int)_otaBins.size() && _subSel > 0) _subSel--;
      toast(L3("Version supprimee", "Version deleted", "Versione rimossa"));
      AudioFX::back();
    }
    if (in.pDown && _subSel + 1 < (int)_otaBins.size()) { _subSel++; AudioFX::navTick(); }
    if (in.pUp && _subSel > 0) { _subSel--; AudioFX::navTick(); }
    if (!OTA_MGR.downloading() && OTA_MGR.progress() >= 0.99f) _otaBins = OTA_MGR.listDownloaded();
  }

  void drawOtaPage() {
    const Theme& t = th();
    clearBg();
    cardOutlined(6, CONTENT_Y + 3, scrW() - 12, 42, t.surfaceContainer, OTA_MGR.hasUpdate() ? t.amber : t.outlineVariant, Shape::CARD);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.text);
    char hdr[40];
    if (OTA_MGR.checking()) snprintf(hdr, sizeof(hdr), "%s", L3("Verification GitHub...", "Checking GitHub...", "Controllo GitHub..."));
    else if (OTA_MGR.downloading()) snprintf(hdr, sizeof(hdr), L3("Telechargement %d%%", "Downloading %d%%", "Scaricamento %d%%"), (int)(OTA_MGR.progress() * 100));
    else if (OTA_MGR.hasUpdate()) snprintf(hdr, sizeof(hdr), L3("Dispo: %s (act. %s)", "New: %s (cur %s)", "Disp: %s (att %s)"), OTA_MGR.latestTag().c_str(), CARDOS_VERSION);
    else snprintf(hdr, sizeof(hdr), L3("Actuelle: v%s", "Current: v%s", "Attuale: v%s"), CARDOS_VERSION);
    CANVAS->drawString(hdr, 12, CONTENT_Y + 8);
    CANVAS->setFont(&fonts::Font0);
    if (OTA_MGR.downloading()) {
      progressBar(12, CONTENT_Y + 26, scrW() - 24, 6, OTA_MGR.progress(), t.primary);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(L3("SHA-256 -> /cardos/ota/", "SHA-256 -> /cardos/ota/", "SHA-256 -> /cardos/ota/"), 12, CONTENT_Y + 34);
    } else if (OTA_MGR.lastErr().length()) {
      CANVAS->setTextColor(t.danger);
      CANVAS->drawString(OTA_MGR.lastErr().c_str(), 12, CONTENT_Y + 28);
    } else {
      CANVAS->setTextColor(t.ok);
      CANVAS->drawString(L3("Archive M5Launcher: /cardos/ota/", "M5Launcher archive: /cardos/ota/", "Archivio M5Launcher: /cardos/ota/"), 12, CONTENT_Y + 28);
    }
    std::vector<String> labels;
    for (auto& b : _otaBins) labels.push_back(b.name + "  " + STO.fmtSize(b.size));
    if (labels.empty()) labels.push_back(L3("(aucun .bin telecharge)", "(no .bin downloaded)", "(nessun .bin scaricato)"));
    _subScroll = drawMenuList(6, CONTENT_Y + 49, scrW() - 12, 12, labels, _subSel, _subScroll, t.primaryContainer, 18);
    drawFooterBar(L3("ENT:MAJ v:SHA r:Chk b:Boot DEL:Sup", "ENT:Upd v:SHA r:Chk b:Boot DEL:Del", "ENT:Agg v:SHA r:Chk b:Boot DEL:Del"));
  }

  void updateBackupPage(const InputState& in) {
    if (in.pEsc) { _page = 0; AudioFX::back(); return; }
    if (in.pEnter || in.pressed('e')) {
      String err;
      if (BackupMgr::exportAll(err)) { toast(L3("backup.json exporte !", "backup.json exported!", "backup.json esportato!")); AudioFX::ok(); }
      else { toast(err); AudioFX::err(); }
    }
    if (in.pressed('i')) {
      String err;
      if (BackupMgr::importAll(err)) { toast(L3("Config restauree !", "Config restored!", "Config ripristinata!")); AudioFX::ok(); }
      else { toast(err); AudioFX::err(); }
    }
  }

  void drawBackupPage() {
    const Theme& t = th();
    clearBg();
    cardOutlined(8, CONTENT_Y + 8, scrW() - 16, 76, t.surfaceContainer, t.outlineVariant, Shape::CARD);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.primary);
    CANVAS->drawString(L3("Sauvegarde / Restauration", "Backup / Restore", "Backup / Ripristino"), 16, CONTENT_Y + 14);
    CANVAS->setFont(&fonts::Font0);
    CANVAS->setTextColor(t.text);
    CANVAS->drawString(FILE_BACKUP, 16, CONTENT_Y + 36);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(L3("Wi-Fi, ordre, favoris, theme, langue", "Wi-Fi, order, favs, theme, lang", "Wi-Fi, ordine, pref, tema, lingua"), 16, CONTENT_Y + 50);
    CANVAS->setTextColor(SD.exists(FILE_BACKUP) ? t.ok : t.amber);
    CANVAS->drawString(SD.exists(FILE_BACKUP) ? L3("Fichier present sur SD", "Backup found on SD", "Backup presente su SD") : L3("Aucune sauvegarde", "No backup yet", "Nessun backup"), 16, CONTENT_Y + 64);
    drawFooterBar(L3("ENT/e:Exporter  i:Importer  ESC:Retour", "ENT/e:Export  i:Import  ESC:Back", "ENT/e:Esporta  i:Importa  ESC:Ind."));
  }

  void updateLogPage(const InputState& in) {
    if (in.pEsc) { _page = 0; AudioFX::back(); return; }
    if (in.pDel) { BootLog::clear(); toast(L3("Journal efface", "Log cleared", "Log pulito")); AudioFX::back(); }
  }

  void drawLogPage() {
    const Theme& t = th();
    clearBg();
    String txt = BootLog::readTail(420);
    CANVAS->setFont(&fonts::Font0);
    CANVAS->setTextColor(t.text);
    int y = CONTENT_Y + 4;
    if (txt.length() == 0) CANVAS->drawString(L3("(journal vide)", "(empty log)", "(log vuoto)"), 8, y);
    else {
      int pos = 0;
      while (pos < (int)txt.length() && y < scrH() - 16) {
        int nl = txt.indexOf('\n', pos);
        String ln = (nl < 0) ? txt.substring(pos) : txt.substring(pos, nl);
        char cb[44];
        truncateText(ln.c_str(), scrW() - 14, cb, sizeof(cb));
        CANVAS->drawString(cb, 6, y);
        y += 10;
        if (nl < 0) break;
        pos = nl + 1;
      }
    }
    drawFooterBar(L3("DEL:Effacer  ESC:Retour", "DEL:Clear  ESC:Back", "DEL:Pulisci  ESC:Indietro"));
  }

  void draw() {
    if (_page == 1) drawAbout();
    else if (_page == 2) drawWifiHub();
    else if (_page == 3) drawBtPage();
    else if (_page == 4) drawOtaPage();
    else if (_page == 5) drawBackupPage();
    else if (_page == 6) drawLogPage();
    else _menu.draw();
  }
};

AppBase* createSettingsApp() { return new SettingsApp(); }
