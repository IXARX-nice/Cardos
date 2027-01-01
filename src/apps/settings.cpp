#include "apps/apps.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/wifi_mgr.h"
#include "core/storage.h"
#include "core/audio.h"
#include "ui/submenu.h"
#include <WiFi.h>
#include <LittleFS.h>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <time.h>
#include <stdio.h>
#include <vector>

// =============================================================================
// Parametres Material You 3 (v1.5)
// - UNE seule section Wi-Fi unifiee (Etat / Scanner / Reseaux connus)
//   stockee reellement sur SD dans /cardos/system/wifi.txt
// - Theme + Style M3 + Extraction couleur dynamique du fond BMP
// - Sous-vue Appareils BT (scan BLE)
// - URL Store, Veille HUD, Auto-dim, NTP, Heure manuelle, A propos
// =============================================================================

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
  const char* title() const override { return "Parametres"; }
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
    _menu.configure("OS", "Reglages", _items, NITEMS);
    _menu.setSel(0);
  }

  void onExit() override {
    _prompt.active = false;
  }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      if (_prompt.update(in)) {
        if (!_prompt.cancelled) {
          if (_promptMode == 0) applyTimeInput();
          else if (_promptMode == 1) applyStoreUrl();
          else if (_promptMode == 2) applyWifiPass();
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
          toast(ok ? "LittleFS formate" : "Echec format");
          _confirmFormat = false;
          if (ok) AudioFX::ok(); else AudioFX::err();
        } else {
          _confirmFormat = true;
          toast("f encore = formater LittleFS", 2500);
        }
      }
      draw();
      return;
    }

    if (_page == 2) {
      updateWifiHub(in);
      draw();
      return;
    }

    if (_page == 3) {
      updateBtPage(in);
      draw();
      return;
    }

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
      if (r.itemIdx <= 5) adjust(r.itemIdx, 1);
      else activate(r.itemIdx);
      rebuildItems();
    }
    draw();
  }

private:
  static constexpr int NITEMS = 18;
  SubMenu _menu;
  SubMenuItem _items[NITEMS];
  char _valBuf[NITEMS][28];
  TextPrompt _prompt;
  uint8_t _promptMode = 0; // 0=heure, 1=store URL, 2=wifi password
  String _pendingWifiSsid;
  int _page = 0; // 0=menu, 1=about, 2=wifi hub, 3=bt devices
  int _wifiTab = 0; // 0=Etat, 1=Scanner, 2=Connus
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
      it.name = dev.haveName() ? String(dev.getName().c_str()) : String("(sans nom)");
      it.addr = String(dev.getAddress().toString().c_str());
      it.rssi = dev.getRSSI();
      _btList.push_back(it);
    }
    scan->clearResults();
    BLEDevice::deinit(false);
    _btScanning = false;
    _subSel = 0;
    _subScroll = 0;
    toast(String(_btList.size()) + " appareils BLE", 1200);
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
          case 0: // Wi-Fi ON/OFF
            WIFI_MGR.setEnabled(!WIFI_MGR.isEnabled());
            toast(WIFI_MGR.isEnabled() ? "Wi-Fi active" : "Wi-Fi coupe", 1000);
            AudioFX::click();
            break;
          case 1: // Auto-boot
            SYS.setWifiAutoBoot(!SYS.s.wifiAutoBoot);
            toast(SYS.s.wifiAutoBoot ? "Auto-boot ON" : "Auto-boot OFF", 1000);
            AudioFX::click();
            break;
          case 2: // Scanner
            if (!WIFI_MGR.isEnabled()) WIFI_MGR.setEnabled(true);
            WIFI_MGR.startScan();
            _wifiTab = 1; _subSel = 0; _subScroll = 0;
            AudioFX::tabSwitch();
            break;
          case 3: // Reconnecter meilleur connu
            if (!WIFI_MGR.isEnabled()) WIFI_MGR.setEnabled(true);
            WIFI_MGR.loadSaved();
            if (WIFI_MGR.saved().empty()) { toast("Aucun reseau connu", 1200); AudioFX::err(); }
            else { WIFI_MGR.connectBestSaved(); toast("Connexion auto...", 1100); AudioFX::ok(); }
            break;
          case 4: // Deconnecter
            WIFI_MGR.disconnect(true);
            toast("Deconnecte", 1000);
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
            toast("Connexion " + sn.ssid, 1200);
            AudioFX::ok();
          } else if (savedPw.length() > 0) {
            WIFI_MGR.connect(sn.ssid, savedPw, true);
            toast("Connexion " + sn.ssid, 1200);
            AudioFX::ok();
          } else {
            _pendingWifiSsid = sn.ssid;
            _promptMode = 2;
            _prompt.open("Mot de passe: " + sn.ssid, "", true, 64);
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
          toast("Connexion " + sn.ssid, 1200);
          AudioFX::ok();
        }
        if (in.pDel || in.pBackspace || in.pressed('x')) {
          String ssid = saved[(size_t)_subSel].ssid;
          WIFI_MGR.forgetNetwork(ssid);
          if (_subSel >= (int)WIFI_MGR.saved().size() && _subSel > 0) _subSel--;
          toast("Oublie: " + ssid, 1100);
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
    toast(savedOk ? ("Sauve & conn. " + _pendingWifiSsid) : "Err ecriture SD wifi.txt", 1600);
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
    snprintf(_valBuf[0], 28, "%s", SYS.theme().name);
    snprintf(_valBuf[1], 28, "%s", M3_STYLE_NAMES[SYS.s.m3Style % 5]);
    snprintf(_valBuf[2], 28, "%d%%", (int)(SYS.s.brightness * 100 / 255));
    snprintf(_valBuf[3], 28, "%d%%", (int)(SYS.s.volume * 100 / 255));
    if (SYS.s.dimTimeoutSec == 0) snprintf(_valBuf[4], 28, "OFF");
    else snprintf(_valBuf[4], 28, "%us", (unsigned)SYS.s.dimTimeoutSec);
    if (SYS.s.wallpaperPath.length() == 0) snprintf(_valBuf[5], 28, "Theme");
    else {
      String bn = baseName(SYS.s.wallpaperPath);
      if (bn.length() > 13) bn = bn.substring(0, 12) + ".";
      snprintf(_valBuf[5], 28, "%s", bn.c_str());
    }
    snprintf(_valBuf[6], 28, "%s", SYS.s.wallDynamicColor ? "ON" : "OFF");
    snprintf(_valBuf[7], 28, "%s", SYS.s.hudScreensaver ? "ON" : "OFF");
    snprintf(_valBuf[8], 28, "%s", SYS.s.silent ? "ON" : "OFF");
    if (WIFI_MGR.isConnected()) {
      String s = WiFi.SSID();
      if (s.length() > 12) s = s.substring(0, 11) + ".";
      snprintf(_valBuf[9], 28, "%s", s.c_str());
    } else if (WIFI_MGR.isEnabled()) {
      snprintf(_valBuf[9], 28, "ON (%u)", (unsigned)WIFI_MGR.saved().size());
    } else {
      snprintf(_valBuf[9], 28, "OFF");
    }
    snprintf(_valBuf[10], 28, "%s", SYS.s.btOn ? "ON" : "OFF");
    snprintf(_valBuf[11], 28, "%u", (unsigned)_btList.size());
    snprintf(_valBuf[12], 28, "%s", SYS.s.kbdLock ? "ON" : "OFF");
    snprintf(_valBuf[13], 28, "%s", SYS.clockValid() ? SYS.timeStr().c_str() : "Sync");
    snprintf(_valBuf[14], 28, "HHMM");
    snprintf(_valBuf[15], 28, "%s", SYS.s.storeUrl.length() ? "Perso" : "GitHub");
    snprintf(_valBuf[16], 28, CARDOS_VERSION);
    snprintf(_valBuf[17], 28, "Reboot");

    _items[0]  = {"Theme",        "Palette seed M3",                  "< >", _valBuf[0],  3, false, 0.f, th().primary};
    _items[1]  = {"Style M3",     "Tonal Spot / Vibrant\nExpressive", "< >", _valBuf[1],  3, false, 0.f, th().secondary};
    _items[2]  = {"Luminosite",   "Retroeclairage ecran",             "< >", _valBuf[2],  2, false, SYS.s.brightness / 255.f, 0};
    _items[3]  = {"Volume HP",    "Haut-parleur ES8311",              "< >", _valBuf[3],  2, false, SYS.s.volume / 255.f, 0};
    _items[4]  = {"Auto-dim",     "Mise en veille 10-30s",            "< >", _valBuf[4],  3, false, 0.f, 0};
    _items[5]  = {"Fond ecran",   "BMP 240x135 sur SD",               "< >", _valBuf[5],  3, false, 0.f, 0};
    _items[6]  = {"Couleur fond", "Palette auto depuis\nle fond BMP", "ENT", _valBuf[6],  1, SYS.s.wallDynamicColor, 0.f, 0};
    _items[7]  = {"Veille HUD",   "Horloge AMOLED\nquand dim actif",  "ENT", _valBuf[7],  1, SYS.s.hudScreensaver, 0.f, 0};
    _items[8]  = {"Silencieux",   "Coupe les sons UI",                "ENT", _valBuf[8],  1, SYS.s.silent, 0.f, 0};
    _items[9]  = {"Wi-Fi",        "Etat, Scan, Boot &\nReseaux SD",   "ENT", _valBuf[9],  3, false, 0.f, th().primary};
    _items[10] = {"Bluetooth",    "Etat BLE global",                  "ENT", _valBuf[10], 1, SYS.s.btOn, 0.f, 0};
    _items[11] = {"Appareils BT", "Scanner appareils\nBLE proches",   "ENT", _valBuf[11], 3, false, 0.f, 0};
    _items[12] = {"Verrou clav.", "Bloque hors G0",                   "ENT", _valBuf[12], 1, SYS.s.kbdLock, 0.f, 0};
    _items[13] = {"Sync NTP",     "Heure via Internet",               "ENT", _valBuf[13], 0, false, 0.f, 0};
    _items[14] = {"Heure man.",   "Reglage HHMM local",               "ENT", _valBuf[14], 0, false, 0.f, 0};
    _items[15] = {"URL Store",    "Catalogue index.json\n(vide=Git)", "ENT", _valBuf[15], 0, false, 0.f, th().primary};
    _items[16] = {"A propos",     "SoC, Flash, Heap, SD",             "ENT", _valBuf[16], 3, false, 0.f, 0};
    _items[17] = {"Redemarrer",   "Sauve NVS et reboot",              "ENT", _valBuf[17], 0, false, 0.f, th().amber};
    _menu.setItems(_items, NITEMS);
  }

  void adjust(int i, int dir) {
    switch (i) {
      case 0: {
        int v = ((int)SYS.s.theme + dir + THEME_COUNT) % THEME_COUNT;
        SYS.s.theme = (uint8_t)v;
        SYS.rebuildTheme();
        SYS.save();
        toast(SYS.theme().name, 900);
        break;
      }
      case 1: {
        int v = ((int)SYS.s.m3Style + dir + 5) % 5;
        SYS.setM3Style((uint8_t)v);
        toast(M3_STYLE_NAMES[v], 900);
        break;
      }
      case 2: {
        int v = (int)SYS.s.brightness + dir * 16;
        if (v < 10) v = 10; if (v > 255) v = 255;
        SYS.setBrightness((uint8_t)v);
        break;
      }
      case 3: {
        int v = (int)SYS.s.volume + dir * 16;
        if (v < 0) v = 0; if (v > 255) v = 255;
        SYS.setVolume((uint8_t)v);
        break;
      }
      case 4: {
        SYS.setDimTimeout(stepDim(SYS.s.dimTimeoutSec, dir));
        char buf[24];
        if (SYS.s.dimTimeoutSec == 0) snprintf(buf, sizeof(buf), "Auto-dim OFF");
        else snprintf(buf, sizeof(buf), "Auto-dim %us", (unsigned)SYS.s.dimTimeoutSec);
        toast(buf, 1000);
        break;
      }
      case 5: {
        if (_walls.empty()) break;
        _wallIdx = (_wallIdx + dir + (int)_walls.size()) % (int)_walls.size();
        SYS.setWallpaper(_walls[_wallIdx]);
        toast(_wallIdx == 0 ? "Fond: theme" : String("Fond: ") + baseName(_walls[_wallIdx]), 1100);
        break;
      }
      default: break;
    }
  }

  void applyTimeInput() {
    String v = _prompt.value;
    v.replace(":", "");
    if (v.length() < 3) { toast("Format HHMM requis"); AudioFX::err(); return; }
    int h, m;
    if (v.length() == 3) { h = v[0] - '0'; m = (v[1] - '0') * 10 + (v[2] - '0'); }
    else { h = (v[0] - '0') * 10 + (v[1] - '0'); m = (v[2] - '0') * 10 + (v[3] - '0'); }
    if (h < 0 || h > 23 || m < 0 || m > 59) { toast("Heure invalide"); AudioFX::err(); return; }
    if (SYS.setClock(h, m)) { toast("Heure: " + SYS.timeStr()); AudioFX::ok(); }
    else { toast("Echec reglage"); AudioFX::err(); }
  }

  void applyStoreUrl() {
    String u = _prompt.value;
    u.trim();
    SYS.setStoreUrl(u);
    toast(u.length() == 0 ? "Store: GitHub defaut" : "URL Store enregistree", 1400);
    AudioFX::ok();
  }

  void activate(int i) {
    switch (i) {
      case 6:  SYS.setWallDynamicColor(!SYS.s.wallDynamicColor); toast(SYS.s.wallDynamicColor ? "Palette dynamique ON" : "Palette fixe"); break;
      case 7:  SYS.setHudScreensaver(!SYS.s.hudScreensaver); toast(SYS.s.hudScreensaver ? "Veille HUD ON" : "Veille HUD OFF"); break;
      case 8:  SYS.setSilent(!SYS.s.silent); break;
      case 9:  _page = 2; _wifiTab = 0; _subSel = 0; _subScroll = 0; WIFI_MGR.loadSaved(); break;
      case 10: SYS.setBt(!SYS.s.btOn); toast(SYS.s.btOn ? "BT ON" : "BT OFF"); break;
      case 11: _page = 3; _subSel = 0; _subScroll = 0; if (_btList.empty()) runBtQuickScan(); break;
      case 12: SYS.s.kbdLock = !SYS.s.kbdLock; SYS.save(); break;
      case 13:
        if (!WIFI_MGR.isEnabled()) WIFI_MGR.setEnabled(true);
        toast("Sync NTP...");
        if (SYS.syncNtp()) { toast("Heure: " + SYS.timeStr()); AudioFX::ok(); }
        else { toast("NTP impossible"); AudioFX::err(); }
        break;
      case 14: _promptMode = 0; _prompt.open("Heure manuelle (HHMM)", SYS.clockValid() ? SYS.timeStr() : "1200", false, 5); break;
      case 15: _promptMode = 1; _prompt.open("URL index.json (vide=defaut)", SYS.s.storeUrl, false, 160); break;
      case 16: _page = 1; break;
      case 17: SYS.reboot(); break;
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
      {"SoC", String(ESP.getChipModel()) + " @" + String((int)ESP.getCpuFreqMHz()) + "MHz"},
      {"Flash", STO.fmtSize(ESP.getFlashChipSize())},
      {"Heap", STO.fmtSize(ESP.getFreeHeap())},
      {"SD", STO.sdOk ? STO.fmtSize(STO.freeBytes(STO.fsByIndex(0))) : "absente"},
      {"Batterie", String(SYS.batteryLevel()) + "%"},
      {"Theme", String(SYS.theme().name) + " / " + M3_STYLE_NAMES[SYS.s.m3Style % 5]},
    };
    int y = CONTENT_Y + 10;
    for (auto& l : lines) {
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(l.k, 14, y);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(top_right);
      char vbuf[36];
      truncateText(l.v.c_str(), 145, vbuf, sizeof(vbuf));
      CANVAS->drawString(vbuf, scrW() - 14, y);
      CANVAS->setTextDatum(top_left);
      y += 12;
    }
    drawFooterBar("ESC/ENT:Retour  f(x2):Format LFS");
  }

  void drawWifiHub() {
    const Theme& t = th();
    clearBg();
    static const char* const TABS[3] = {"Etat", "Scanner", "Connus"};
    drawTabBar(TABS, 3, _wifiTab, CONTENT_Y + 1);
    int y0 = CONTENT_Y + 20;

    if (_wifiTab == 0) {
      // Carte etat rapide (compacte : laisse afficher les 5 actions sans scroll)
      cardOutlined(6, y0, scrW() - 12, 16, t.surfaceContainer,
                   WIFI_MGR.isConnected() ? t.ok : t.outlineVariant, 6);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(WIFI_MGR.isConnected() ? t.ok : t.text);
      String stLine = WIFI_MGR.isConnected()
        ? (String("OK: ") + WiFi.SSID() + "  " + WiFi.localIP().toString())
        : (String("Etat: ") + WIFI_MGR.statusLabel());
      char sbuf[48];
      truncateText(stLine.c_str(), scrW() - 24, sbuf, sizeof(sbuf));
      CANVAS->drawString(sbuf, 12, y0 + 4);

      // 5 actions propres (5 * 12 = 60 px, tient entierement au-dessus du footer!)
      std::vector<String> rows = {
        String("Wi-Fi: ") + (WIFI_MGR.isEnabled() ? "ACTIVE" : "COUPE"),
        String("Auto-boot: ") + (SYS.s.wifiAutoBoot ? "ON" : "OFF"),
        "Scanner les reseaux 2.4GHz",
        String("Reconnecter (") + WIFI_MGR.saved().size() + " connus)",
        "Deconnecter maintenant"
      };
      _subScroll = drawMenuList(6, y0 + 18, scrW() - 12, 12, rows, _subSel, _subScroll, t.primaryContainer, 14);
      drawFooterBar("ENT:Action  Tab:Onglet  ESC:Retour");
    } else if (_wifiTab == 1) {
      if (WIFI_MGR.isScanning()) {
        cardOutlined(16, y0 + 18, scrW() - 32, 42, t.surfaceContainer, t.primary, Shape::CARD);
        CANVAS->setFont(&fonts::Font0);
        CANVAS->setTextColor(t.primary);
        CANVAS->setTextDatum(middle_center);
        CANVAS->drawString("Scan Wi-Fi en cours...", scrW() / 2, y0 + 39);
        CANVAS->setTextDatum(top_left);
      } else {
        const auto& list = WIFI_MGR.scanned();
        if (list.empty()) {
          cardOutlined(12, y0 + 18, scrW() - 24, 42, t.surfaceContainer, t.outlineVariant, Shape::CARD);
          CANVAS->setFont(&fonts::Font0);
          CANVAS->setTextColor(t.sub);
          CANVAS->setTextDatum(middle_center);
          CANVAS->drawString("Aucun reseau — r pour scanner", scrW() / 2, y0 + 39);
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
      drawFooterBar("ENT:Conn  r:Scan  Tab:Onglet");
    } else {
      const auto& saved = WIFI_MGR.saved();
      if (saved.empty()) {
        cardOutlined(12, y0 + 18, scrW() - 24, 42, t.surfaceContainer, t.outlineVariant, Shape::CARD);
        CANVAS->setFont(&fonts::Font0);
        CANVAS->setTextColor(t.sub);
        CANVAS->setTextDatum(middle_center);
        CANVAS->drawString("Aucun reseau sauve sur SD", scrW() / 2, y0 + 39);
        CANVAS->setTextDatum(top_left);
      } else {
        std::vector<String> labels;
        for (size_t i = 0; i < saved.size(); i++) {
          bool cur = WIFI_MGR.isConnected() && WiFi.SSID() == saved[i].ssid;
          labels.push_back((cur ? "[OK] " : "") + saved[i].ssid);
        }
        _subScroll = drawMenuList(6, y0, scrW() - 12, 13, labels, _subSel, _subScroll, t.primaryContainer, 14);
      }
      drawFooterBar("ENT:Conn  DEL/x:Oublier  Tab:Onglet");
    }
  }

  void drawBtPage() {
    const Theme& t = th();
    clearBg();
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.secondary);
    CANVAS->drawString(_btScanning ? "Scan BLE en cours..." : "Appareils Bluetooth (BLE)", 8, CONTENT_Y + 2);
    if (_btList.empty()) {
      cardOutlined(10, CONTENT_Y + 24, scrW() - 20, 52, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(_btScanning ? "Recherche (3s)..." : "r = Scanner BLE", scrW() / 2, CONTENT_Y + 50);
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
    drawFooterBar("r:Scanner  ESC:Retour");
  }

  void draw() {
    if (_page == 1) drawAbout();
    else if (_page == 2) drawWifiHub();
    else if (_page == 3) drawBtPage();
    else _menu.draw();
  }
};

AppBase* createSettingsApp() { return new SettingsApp(); }
