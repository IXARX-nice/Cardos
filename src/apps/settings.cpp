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
// Parametres Material You 3 (SubMenu split-pane + sous-vues dediees)
// - Theme + Style M3 (Tonal Spot, Vibrant, Expressive, Mono, Fruit Salad)
// - Extraction couleur dynamique du fond d'ecran BMP
// - Sous-vue "Wi-Fi connus" (liste, connexion directe, oubli)
// - Sous-vue "Appareils BT" (etat BLE + scan rapide des appareils proches)
// - URL Store, Veille HUD, Auto-dim, NTP, Heure manuelle, A propos
// =============================================================================

struct BtItem {
  String name;
  String addr;
  int rssi;
};

class SettingsApp : public AppBase {
public:
  const char* title() const override { return "Parametres"; }
  bool wantsEsc() const override { return _page == 0 && !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    _page = 0;
    _subSel = 0;
    _subScroll = 0;
    _confirmFormat = false;
    _btScanning = false;
    reloadWallpapers();
    _menu.setEmbedded(true);
    _menu.setSplitWidth(122);
    syncItems();
    _menu.configure("OS", "Reglages", _items, NITEMS);
    _menu.setSel(0);
  }

  void onExit() override {
    stopBtScan();
  }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      bool done = _prompt.update(in);
      draw();
      if (done) {
        if (!_prompt.cancelled) {
          if (_promptMode == 1) applyStoreUrl();
          else applyTimeInput();
        }
      } else {
        _prompt.draw();
      }
      return;
    }

    if (_page == 1) { // A propos
      if (in.pEsc || in.pEnter) { _page = 0; AudioFX::back(); }
      draw();
      return;
    }
    if (_page == 2) { // Wi-Fi enregistres
      updateSavedWifiPage(in);
      draw();
      return;
    }
    if (_page == 3) { // Appareils Bluetooth
      updateBtPage(in);
      draw();
      return;
    }

    if (in.pressed('f')) {
      if (!_confirmFormat) {
        _confirmFormat = true;
        toast("f x2 = FORMAT LittleFS", 2200);
        AudioFX::err();
      } else {
        LittleFS.end();
        bool ok = LittleFS.begin(true);
        toast(ok ? "LittleFS formate" : "Echec formatage");
        AudioFX::notify();
        _confirmFormat = false;
        STO.lfsOk = ok;
      }
    }

    syncItems();
    SubMenuResult r = _menu.update(in);
    if (r.event == SubMenuEvent::SelectionChanged) _confirmFormat = false;
    else if (r.event == SubMenuEvent::AdjustedLeft) adjust(r.itemIdx, -1);
    else if (r.event == SubMenuEvent::AdjustedRight) adjust(r.itemIdx, 1);
    else if (r.event == SubMenuEvent::ItemActivated) {
      if (r.itemIdx <= 5) adjust(r.itemIdx, 1);
      else activate(r.itemIdx);
    }
    syncItems();
    draw();
  }

private:
  static constexpr int NITEMS = 20;
  int _page = 0; // 0=menu, 1=apropos, 2=wifi connus, 3=bt appareils
  int _subSel = 0;
  int _subScroll = 0;
  int _promptMode = 0;
  bool _confirmFormat = false;
  TextPrompt _prompt;
  SubMenu _menu;
  SubMenuItem _items[NITEMS];
  char _valBuf[NITEMS][28];
  std::vector<String> _walls;
  int _wallIdx = 0;

  // BT scan leger
  bool _btScanning = false;
  std::vector<BtItem> _btList;

  void stopBtScan() {
    if (_btScanning) {
      _btScanning = false;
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

  void updateSavedWifiPage(const InputState& in) {
    const auto& saved = WIFI_MGR.saved();
    int n = (int)saved.size();
    if (in.pEsc) { _page = 0; AudioFX::back(); return; }
    if (n == 0) return;
    if (_subSel >= n) _subSel = n - 1;
    if (in.pDown) { _subSel = (_subSel + 1) % n; AudioFX::navTick(); }
    if (in.pUp)   { _subSel = (_subSel - 1 + n) % n; AudioFX::navTick(); }
    if (in.pEnter || in.pSpace) {
      const SavedNet& sn = saved[(size_t)_subSel];
      WIFI_MGR.connect(sn.ssid, sn.pass, false);
      toast("Connexion " + sn.ssid, 1300);
      AudioFX::ok();
    } else if (in.pDel || in.pressed('x')) {
      String ssid = saved[(size_t)_subSel].ssid;
      WIFI_MGR.forgetNetwork(ssid);
      toast("Oublie: " + ssid, 1200);
      AudioFX::back();
      if (_subSel >= (int)WIFI_MGR.saved().size() && _subSel > 0) _subSel--;
    }
  }

  void updateBtPage(const InputState& in) {
    if (in.pEsc) { _page = 0; AudioFX::back(); return; }
    if (in.pressed('r')) {
      if (!SYS.s.btOn) SYS.setBt(true);
      runBtQuickScan();
      return;
    }
    if (in.pEnter && _btList.empty()) {
      if (!SYS.s.btOn) SYS.setBt(true);
      runBtQuickScan();
      return;
    }
    int n = (int)_btList.size();
    if (n > 0) {
      if (in.pDown) { _subSel = (_subSel + 1) % n; AudioFX::navTick(); }
      if (in.pUp)   { _subSel = (_subSel - 1 + n) % n; AudioFX::navTick(); }
    }
  }

  void reloadWallpapers() {
    _walls.clear();
    _walls.push_back("");
    fs::FS* fs = STO.defaultFs();
    if (fs) {
      auto wlist = STO.list(fs, DIR_WALLS);
      for (auto& e : wlist) {
        if (!e.isDir && STO.hasExt(e.name, ".bmp"))
          _walls.push_back(String(DIR_WALLS) + "/" + e.name);
      }
      auto slist = STO.list(fs, DIR_SHOTS);
      for (auto& e : slist) {
        if (!e.isDir && STO.hasExt(e.name, ".bmp"))
          _walls.push_back(String(DIR_SHOTS) + "/" + e.name);
      }
    }
    _wallIdx = 0;
    for (size_t i = 0; i < _walls.size(); i++) {
      if (_walls[i] == SYS.s.wallpaperPath) { _wallIdx = (int)i; break; }
    }
  }

  static const char* baseName(const String& p) {
    int sl = p.lastIndexOf('/');
    return (sl >= 0) ? (p.c_str() + sl + 1) : p.c_str();
  }

  static uint8_t stepDim(uint8_t cur, int dir) {
    static const uint8_t vals[6] = {0, 10, 15, 20, 25, 30};
    int idx = 0;
    for (int i = 0; i < 6; i++) if (vals[i] == cur) idx = i;
    return vals[(idx + dir + 6) % 6];
  }

  void syncItems() {
    snprintf(_valBuf[0], 28, "%s", THEMES[SYS.s.theme % THEME_COUNT].name);
    snprintf(_valBuf[1], 28, "%s", M3_STYLE_NAMES[SYS.s.m3Style % 5]);
    snprintf(_valBuf[2], 28, "%d%%", (int)(SYS.s.brightness * 100 / 255));
    snprintf(_valBuf[3], 28, "%d%%", (int)(SYS.s.volume * 100 / 255));
    if (SYS.s.dimTimeoutSec == 0) snprintf(_valBuf[4], 28, "OFF");
    else snprintf(_valBuf[4], 28, "%us", (unsigned)SYS.s.dimTimeoutSec);
    if (SYS.s.wallpaperPath.length() == 0) snprintf(_valBuf[5], 28, "Theme");
    else snprintf(_valBuf[5], 28, "%s", baseName(SYS.s.wallpaperPath));
    snprintf(_valBuf[6], 28, "%s", SYS.s.wallDynamicColor ? "ON" : "OFF");
    snprintf(_valBuf[7], 28, "%s", SYS.s.hudScreensaver ? "ON" : "OFF");
    snprintf(_valBuf[8], 28, "%s", SYS.s.silent ? "ON" : "OFF");
    if (WIFI_MGR.isConnected()) {
      snprintf(_valBuf[9], 28, "%s", WiFi.localIP().toString().c_str());
    } else {
      snprintf(_valBuf[9], 28, WIFI_MGR.isEnabled() ? "ON" : "OFF");
    }
    snprintf(_valBuf[10], 28, "%s", SYS.s.wifiAutoBoot ? "ON" : "OFF");
    snprintf(_valBuf[11], 28, "%u", (unsigned)WIFI_MGR.saved().size());
    snprintf(_valBuf[12], 28, "%s", SYS.s.btOn ? "ON" : "OFF");
    snprintf(_valBuf[13], 28, "%u", (unsigned)_btList.size());
    snprintf(_valBuf[14], 28, "%s", SYS.s.kbdLock ? "ON" : "OFF");
    String ts = SYS.timeStr();
    snprintf(_valBuf[15], 28, "%s", SYS.clockValid() ? ts.c_str() : "Non sync");
    snprintf(_valBuf[16], 28, "%s", ts.c_str());
    snprintf(_valBuf[17], 28, "%s", SYS.s.storeUrl.length() > 0 ? "Custom" : "GitHub");
    snprintf(_valBuf[18], 28, "ESP32-S3");
    snprintf(_valBuf[19], 28, "Power");

    _items[0]  = {"Theme",        "Couleur seed M3",                  "< >", _valBuf[0],  2, false, (float)(SYS.s.theme + 1) / (float)THEME_COUNT, 0};
    _items[1]  = {"Style M3",     "Algorithme Material\nYou 3",       "< >", _valBuf[1],  2, false, (float)(SYS.s.m3Style + 1) / 5.f, 0};
    _items[2]  = {"Luminosite",   "Retro-eclairage ST7789",           "< >", _valBuf[2],  2, false, SYS.s.brightness / 255.f, 0};
    _items[3]  = {"Volume",       "Codec audio ES8311",               "< >", _valBuf[3],  2, false, SYS.s.volume / 255.f, 0};
    _items[4]  = {"Auto-dim",     "Ecran inactif\n(OFF ou 10-30s)",   "< >", _valBuf[4],  2, false, SYS.s.dimTimeoutSec / 30.f, 0};
    _items[5]  = {"Fond d'ecran", "BMP 24bpp dans\n/cardos/wallpapers","< >", _valBuf[5],  2, false, _walls.size() > 1 ? ((float)_wallIdx / (float)(_walls.size() - 1)) : 0.f, 0};
    _items[6]  = {"Couleur fond", "Palette auto depuis\nle wallpaper", "ENT", _valBuf[6],  1, SYS.s.wallDynamicColor, 0.f, 0};
    _items[7]  = {"Veille HUD",   "Horloge ambiante\nstyle NucleoOS", "ENT", _valBuf[7],  1, SYS.s.hudScreensaver, 0.f, 0};
    _items[8]  = {"Silencieux",   "Coupe les sons UI",                "ENT", _valBuf[8],  1, SYS.s.silent, 0.f, 0};
    _items[9]  = {"Wi-Fi",        "Radio STA unifiee",                "ENT", _valBuf[9],  1, WIFI_MGR.isEnabled(), 0.f, 0};
    _items[10] = {"Wi-Fi boot",   "Connexion auto\nau demarrage",     "ENT", _valBuf[10], 1, SYS.s.wifiAutoBoot, 0.f, 0};
    _items[11] = {"Wi-Fi connus", "Voir / oublier les\nreseaux",      "ENT", _valBuf[11], 3, false, 0.f, 0};
    _items[12] = {"Bluetooth",    "Etat BLE global",                  "ENT", _valBuf[12], 1, SYS.s.btOn, 0.f, 0};
    _items[13] = {"Appareils BT", "Scanner appareils\nBLE proches",   "ENT", _valBuf[13], 3, false, 0.f, 0};
    _items[14] = {"Verrou clav.", "Bloque hors G0",                   "ENT", _valBuf[14], 1, SYS.s.kbdLock, 0.f, 0};
    _items[15] = {"Sync NTP",     "Heure via Internet",               "ENT", _valBuf[15], 0, false, 0.f, 0};
    _items[16] = {"Heure man.",   "Reglage HHMM local",               "ENT", _valBuf[16], 0, false, 0.f, 0};
    _items[17] = {"URL Store",    "Catalogue index.json\n(vide=Git)", "ENT", _valBuf[17], 0, false, 0.f, th().primary};
    _items[18] = {"A propos",     "SoC, Flash, Heap, SD",             "ENT", _valBuf[18], 3, false, 0.f, 0};
    _items[19] = {"Redemarrer",   "Sauve NVS et reboot",              "ENT", _valBuf[19], 0, false, 0.f, th().amber};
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
      case 9:  WIFI_MGR.setEnabled(!WIFI_MGR.isEnabled()); toast(WIFI_MGR.isEnabled() ? "Wi-Fi ON" : "Wi-Fi OFF"); break;
      case 10: SYS.setWifiAutoBoot(!SYS.s.wifiAutoBoot); toast(SYS.s.wifiAutoBoot ? "Wi-Fi au boot ON" : "Wi-Fi au boot OFF"); break;
      case 11: _page = 2; _subSel = 0; _subScroll = 0; break;
      case 12: SYS.setBt(!SYS.s.btOn); toast(SYS.s.btOn ? "BT ON" : "BT OFF"); break;
      case 13: _page = 3; _subSel = 0; _subScroll = 0; if (_btList.empty()) runBtQuickScan(); break;
      case 14: SYS.s.kbdLock = !SYS.s.kbdLock; SYS.save(); break;
      case 15:
        if (!WIFI_MGR.isEnabled()) WIFI_MGR.setEnabled(true);
        toast("Sync NTP...");
        if (SYS.syncNtp()) { toast("Heure: " + SYS.timeStr()); AudioFX::ok(); }
        else { toast("NTP impossible"); AudioFX::err(); }
        break;
      case 16: _promptMode = 0; _prompt.open("Heure manuelle (HHMM)", SYS.clockValid() ? SYS.timeStr() : "1200", false, 5); break;
      case 17: _promptMode = 1; _prompt.open("URL index.json (vide=defaut)", SYS.s.storeUrl, false, 160); break;
      case 18: _page = 1; break;
      case 19: SYS.reboot(); break;
      default: break;
    }
  }

  void drawAbout() {
    const Theme& t = th();
    clearBg();
    cardOutlined(6, CONTENT_Y + 3, scrW() - 12, scrH() - CONTENT_Y - 17,
                 t.surfaceContainer, t.outlineVariant, Shape::CARD);
    CANVAS->setFont(&fonts::Font2);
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
    int y = CONTENT_Y + 8;
    for (auto& l : lines) {
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(l.k, 12, y);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(top_right);
      char vbuf[36];
      truncateText(l.v.c_str(), 145, vbuf, sizeof(vbuf));
      CANVAS->drawString(vbuf, scrW() - 12, y);
      CANVAS->setTextDatum(top_left);
      y += 12;
    }
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("ESC / ENT = retour  f(x2)=Format LFS", 8, scrH() - 11);
  }

  void drawSavedWifi() {
    const Theme& t = th();
    clearBg();
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.primary);
    CANVAS->drawString("Wi-Fi enregistres", 8, CONTENT_Y + 2);
    const auto& saved = WIFI_MGR.saved();
    if (saved.empty()) {
      cardOutlined(10, CONTENT_Y + 24, scrW() - 20, 52, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("Aucun reseau enregistre", scrW() / 2, CONTENT_Y + 50);
      CANVAS->setTextDatum(top_left);
    } else {
      std::vector<String> labels;
      for (size_t i = 0; i < saved.size(); i++) {
        bool cur = WIFI_MGR.isConnected() && WiFi.SSID() == saved[i].ssid;
        labels.push_back((cur ? "[OK] " : "") + saved[i].ssid);
      }
      _subScroll = drawMenuList(6, CONTENT_Y + 18, scrW() - 12, 16, labels, _subSel, _subScroll, t.primaryContainer, 14);
    }
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("ENT=Connecter  Del=Oublier  ESC=Retour", 6, scrH() - 11);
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
      _subScroll = drawMenuList(6, CONTENT_Y + 18, scrW() - 12, 16, labels, _subSel, _subScroll, t.secondaryContainer, 14);
    }
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("r=Scanner  ESC=Retour", 6, scrH() - 11);
  }

  void draw() {
    if (_page == 1) drawAbout();
    else if (_page == 2) drawSavedWifi();
    else if (_page == 3) drawBtPage();
    else _menu.draw();
  }
};

AppBase* createSettingsApp() { return new SettingsApp(); }
