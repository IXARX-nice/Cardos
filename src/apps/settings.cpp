#include "apps/apps.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/storage.h"
#include "core/audio.h"
#include "ui/submenu.h"
#include <WiFi.h>
#include <LittleFS.h>
#include <time.h>
#include <stdio.h>
#include <vector>

// Centre de configuration sur SubMenu split-pane instantane (zero lag).
class SettingsApp : public AppBase {
public:
  const char* title() const override { return "Parametres"; }
  bool wantsEsc() const override { return _page == 0 && !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    _page = 0;
    _confirmFormat = false;
    reloadWallpapers();
    _menu.setEmbedded(true);
    _menu.setSplitWidth(122);
    syncItems();
    _menu.configure("OS", "Reglages", _items, NITEMS);
    _menu.setSel(0);
  }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      bool done = _prompt.update(in);
      draw();
      if (done) {
        if (!_prompt.cancelled) { if (_promptMode == 1) applyStoreUrl(); else applyTimeInput(); }
      } else {
        _prompt.draw();
      }
      return;
    }

    if (_page != 0) {
      if (in.pEsc || in.pEnter) {
        _page = 0;
        AudioFX::back();
      }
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
      if (r.itemIdx == 0 || r.itemIdx == 1 || r.itemIdx == 2 || r.itemIdx == 3 || r.itemIdx == 4)
        adjust(r.itemIdx, 1);
      else activate(r.itemIdx);
    }
    syncItems();
    draw();
  }

private:
  static constexpr int NITEMS = 16;
  int _page = 0;
  int _promptMode = 0; // 0=heure, 1=store URL
  bool _confirmFormat = false;
  TextPrompt _prompt;
  SubMenu _menu;
  SubMenuItem _items[NITEMS];
  char _valBuf[NITEMS][28];
  std::vector<String> _walls;
  int _wallIdx = 0;

  void reloadWallpapers() {
    _walls.clear();
    _walls.push_back(""); // 0 = Aucun (theme Material You)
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
    idx = (idx + dir + 6) % 6;
    return vals[idx];
  }

  void syncItems() {
    snprintf(_valBuf[0], 28, "%s", SYS.theme().name);
    snprintf(_valBuf[1], 28, "%d%%", (int)(SYS.s.brightness * 100 / 255));
    snprintf(_valBuf[2], 28, "%d%%", (int)(SYS.s.volume * 100 / 255));
    if (SYS.s.dimTimeoutSec == 0) snprintf(_valBuf[3], 28, "OFF");
    else snprintf(_valBuf[3], 28, "%us", (unsigned)SYS.s.dimTimeoutSec);
    if (SYS.s.wallpaperPath.length() == 0) snprintf(_valBuf[4], 28, "Theme");
    else snprintf(_valBuf[4], 28, "%s", baseName(SYS.s.wallpaperPath));
    snprintf(_valBuf[5], 28, "%s", SYS.s.silent ? "ON" : "OFF");
    if (SYS.s.wifiOn && WiFi.status() == WL_CONNECTED) {
      IPAddress ip = WiFi.localIP();
      snprintf(_valBuf[6], 28, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    } else {
      snprintf(_valBuf[6], 28, SYS.s.wifiOn ? "Active" : "OFF");
    }
    snprintf(_valBuf[7], 28, "%s", SYS.s.wifiAutoBoot ? "ON" : "OFF");
    snprintf(_valBuf[8], 28, "%s", SYS.s.btOn ? "ON" : "OFF");
    snprintf(_valBuf[9], 28, "%s", SYS.s.kbdLock ? "ON" : "OFF");
    String ts = SYS.timeStr();
    snprintf(_valBuf[10], 28, "%s", SYS.clockValid() ? ts.c_str() : "Non sync");
    snprintf(_valBuf[11], 28, "%s", ts.c_str());
    snprintf(_valBuf[12], 28, "ESP32-S3");
    snprintf(_valBuf[13], 28, "Reset");
    snprintf(_valBuf[14], 28, "Veille");
    snprintf(_valBuf[15], 28, "%s", SYS.s.storeUrl.length() > 0 ? "Custom" : "GitHub");

    _items[0]  = {"Theme",        "5 palettes Material\nYou derivees",    "< >", _valBuf[0],  2, false, (float)(SYS.s.theme + 1) / (float)THEME_COUNT, 0};
    _items[1]  = {"Luminosite",   "Retro-eclairage ST7789",               "< >", _valBuf[1],  2, false, SYS.s.brightness / 255.f, 0};
    _items[2]  = {"Volume",       "Codec audio ES8311",                   "< >", _valBuf[2],  2, false, SYS.s.volume / 255.f, 0};
    _items[3]  = {"Auto-dim",     "Baisse ecran inactif\n(OFF ou 10-30s)","< >", _valBuf[3],  2, false, SYS.s.dimTimeoutSec / 30.f, 0};
    _items[4]  = {"Fond d'ecran", "BMP 24bpp depuis\n/cardos/wallpapers", "< >", _valBuf[4],  2, false, _walls.size() > 1 ? ((float)_wallIdx / (float)(_walls.size() - 1)) : 0.f, 0};
    _items[5]  = {"Silencieux",   "Coupe les effets UI",                  "ENT", _valBuf[5],  1, SYS.s.silent, 0.f, 0};
    _items[6]  = {"Wi-Fi",        "Radio STA 2.4 GHz",                    "ENT", _valBuf[6],  1, SYS.s.wifiOn, 0.f, 0};
    _items[7]  = {"Wi-Fi boot",   "Active + reconnecte\nau demarrage",    "ENT", _valBuf[7],  1, SYS.s.wifiAutoBoot, 0.f, 0};
    _items[8]  = {"Bluetooth",    "Flag BLE global",                      "ENT", _valBuf[8],  1, SYS.s.btOn, 0.f, 0};
    _items[9]  = {"Verrou clav.", "Bloque touches hors G0",               "ENT", _valBuf[9],  1, SYS.s.kbdLock, 0.f, 0};
    _items[10] = {"Sync NTP",     "Heure via Internet",                   "ENT", _valBuf[10], 0, false, 0.f, 0};
    _items[11] = {"Heure man.",   "Reglage HHMM local",                   "ENT", _valBuf[11], 0, false, 0.f, 0};
    _items[12] = {"A propos",     "SoC, Flash, Heap, SD",                 "ENT", _valBuf[12], 3, false, 0.f, 0};
    _items[13] = {"Redemarrer",   "Sauve NVS et reboot",                  "ENT", _valBuf[13], 0, false, 0.f, th().amber};
    _items[14] = {"Veille prof.", "Reveil bouton G0",                     "ENT", _valBuf[14], 0, false, 0.f, th().danger};
    _items[15] = {"URL Store",    "Catalogue index.json\n(vide = GitHub)",    "ENT", _valBuf[15], 0, false, 0.f, th().primary};
    _menu.setItems(_items, NITEMS);
  }

  void adjust(int i, int dir) {
    switch (i) {
      case 0: {
        int v = (int)SYS.s.theme + dir;
        if (v < 0) v = THEME_COUNT - 1;
        if (v >= THEME_COUNT) v = 0;
        SYS.s.theme = (uint8_t)v;
        SYS.save();
        toast(SYS.theme().name, 900);
        break;
      }
      case 1: {
        int v = (int)SYS.s.brightness + dir * 16;
        if (v < 10) v = 10; if (v > 255) v = 255;
        SYS.setBrightness((uint8_t)v);
        break;
      }
      case 2: {
        int v = (int)SYS.s.volume + dir * 16;
        if (v < 0) v = 0; if (v > 255) v = 255;
        SYS.setVolume((uint8_t)v);
        break;
      }
      case 3: {
        SYS.setDimTimeout(stepDim(SYS.s.dimTimeoutSec, dir));
        char buf[24];
        if (SYS.s.dimTimeoutSec == 0) snprintf(buf, sizeof(buf), "Auto-dim OFF");
        else snprintf(buf, sizeof(buf), "Auto-dim %us", (unsigned)SYS.s.dimTimeoutSec);
        toast(buf, 1000);
        break;
      }
      case 4: {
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
      case 5: SYS.setSilent(!SYS.s.silent); break;
      case 6: SYS.setWifi(!SYS.s.wifiOn); toast(SYS.s.wifiOn ? "Wi-Fi ON" : "Wi-Fi OFF"); break;
      case 7: SYS.setWifiAutoBoot(!SYS.s.wifiAutoBoot); toast(SYS.s.wifiAutoBoot ? "Wi-Fi au boot ON" : "Wi-Fi au boot OFF"); break;
      case 8: SYS.setBt(!SYS.s.btOn); toast(SYS.s.btOn ? "BT ON" : "BT OFF"); break;
      case 9: SYS.s.kbdLock = !SYS.s.kbdLock; SYS.save(); break;
      case 10: {
        if (!SYS.s.wifiOn) SYS.setWifi(true);
        toast("Sync NTP...");
        if (SYS.syncNtp()) { toast("Heure: " + SYS.timeStr()); AudioFX::ok(); }
        else { toast("NTP impossible (Wi-Fi ?)"); AudioFX::err(); }
        break;
      }
      case 11: _promptMode = 0; _prompt.open("Heure manuelle (HHMM)", SYS.clockValid() ? SYS.timeStr() : "1200", false, 5); break;
      case 12: _page = 1; break;
      case 13: SYS.reboot(); break;
      case 14: SYS.deepSleep(); break;
      case 15: _promptMode = 1; _prompt.open("URL index.json (vide=defaut)", SYS.s.storeUrl, false, 160); break;
      default: break;
    }
  }

  void drawAbout() {
    const Theme& t = th();
    cardOutlined(6, CONTENT_Y + 3, scrW() - 12, scrH() - CONTENT_Y - 17,
                 t.surfaceContainer, t.outlineVariant, Shape::CARD);
    CANVAS->setFont(&fonts::Font2);
    uint64_t flash = ESP.getFlashChipSize();
    uint64_t sdTot = STO.sdOk ? STO.totalBytes(STO.fsByIndex(0)) : 0;
    uint64_t sdFree = STO.sdOk ? STO.freeBytes(STO.fsByIndex(0)) : 0;
    struct Line { const char* k; String v; };
    Line lines[] = {
      {"OS", CARDOS_NAME " " CARDOS_VERSION},
      {"SoC", String(ESP.getChipModel()) + " @" + String((int)ESP.getCpuFreqMHz()) + "MHz"},
      {"Flash", STO.fmtSize(flash)},
      {"PSRAM", STO.fmtSize(ESP.getPsramSize()) + " (ADV=0)"},
      {"Heap", STO.fmtSize(ESP.getFreeHeap())},
      {"SD", STO.sdOk ? (STO.fmtSize(sdFree) + "/" + STO.fmtSize(sdTot)) : "absente"},
      {"LittleFS", STO.fmtSize(STO.freeBytes(STO.fsByIndex(1))) + " libre"},
      {"Batterie", String(SYS.batteryLevel()) + "% (" + String(SYS.batteryVoltageMv()) + "mV)"},
      {"Theme", SYS.theme().name},
    };
    int y = CONTENT_Y + 7;
    for (auto& l : lines) {
      CANVAS->setTextColor(t.sub);
      CANVAS->setTextDatum(top_left);
      CANVAS->drawString(l.k, 12, y);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(top_right);
      char vbuf[36];
      truncateText(l.v.c_str(), 145, vbuf, sizeof(vbuf));
      CANVAS->drawString(vbuf, scrW() - 12, y);
      y += 10;
    }
    CANVAS->setTextDatum(top_left);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("ESC / ENT = retour  f(x2)=Format LFS", 8, scrH() - 11);
  }

  void draw() {
    if (_page == 1) drawAbout();
    else _menu.draw();
  }
};

AppBase* createSettingsApp() { return new SettingsApp(); }
