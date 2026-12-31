#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include "core/system.h"
#include "core/storage.h"
#include "ui/submenu.h"
#include <WiFi.h>
#include <LittleFS.h>
#include <esp_system.h>
#include <time.h>
#include <stdio.h>

// Centre de configuration sur composant SubMenu split-pane reutilisable.
class SettingsApp : public AppBase {
public:
  const char* title() const override { return "Parametres"; }
  bool wantsEsc() const override { return _page == 0 && !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    _page = 0;
    _confirmFormat = false;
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
        if (!_prompt.cancelled) applyTimeInput();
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

    // Formatage LittleFS : garde-fou 'f' deux fois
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
      if (r.itemIdx == 0 || r.itemIdx == 1 || r.itemIdx == 2) adjust(r.itemIdx, 1);
      else activate(r.itemIdx);
    }
    syncItems();
    draw();
  }

private:
  static constexpr int NITEMS = 12;
  int _page = 0;
  bool _confirmFormat = false;
  TextPrompt _prompt;
  SubMenu _menu;
  SubMenuItem _items[NITEMS];
  char _valBuf[NITEMS][24];

  void syncItems() {
    snprintf(_valBuf[0], 24, "%s", SYS.theme().name);
    snprintf(_valBuf[1], 24, "%d%%", (int)(SYS.s.brightness * 100 / 255));
    snprintf(_valBuf[2], 24, "%d%%", (int)(SYS.s.volume * 100 / 255));
    snprintf(_valBuf[3], 24, "%s", SYS.s.silent ? "ON" : "OFF");
    if (SYS.s.wifiOn && WiFi.status() == WL_CONNECTED) {
      IPAddress ip = WiFi.localIP();
      snprintf(_valBuf[4], 24, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
    } else {
      snprintf(_valBuf[4], 24, SYS.s.wifiOn ? "Active" : "OFF");
    }
    snprintf(_valBuf[5], 24, "%s", SYS.s.btOn ? "ON" : "OFF");
    snprintf(_valBuf[6], 24, "%s", SYS.s.kbdLock ? "ON" : "OFF");
    String ts = SYS.timeStr();
    snprintf(_valBuf[7], 24, "%s", SYS.clockValid() ? ts.c_str() : "Non sync");
    snprintf(_valBuf[8], 24, "%s", ts.c_str());
    snprintf(_valBuf[9], 24, "ESP32-S3");
    snprintf(_valBuf[10], 24, "Reset");
    snprintf(_valBuf[11], 24, "Veille");

    _items[0]  = {"Theme",       "5 palettes Material\nYou derivees", "< >", _valBuf[0], 2, false, (float)(SYS.s.theme + 1) / (float)THEME_COUNT, 0};
    _items[1]  = {"Luminosite",  "Retro-eclairage ST7789",            "< >", _valBuf[1], 2, false, SYS.s.brightness / 255.f, 0};
    _items[2]  = {"Volume",      "Codec audio ES8311",                "< >", _valBuf[2], 2, false, SYS.s.volume / 255.f, 0};
    _items[3]  = {"Silencieux",  "Coupe les effets UI",               "ENT", _valBuf[3], 1, SYS.s.silent, 0.f, 0};
    _items[4]  = {"Wi-Fi",       "Radio STA 2.4 GHz",                 "ENT", _valBuf[4], 1, SYS.s.wifiOn, 0.f, 0};
    _items[5]  = {"Bluetooth",   "Flag BLE global",                   "ENT", _valBuf[5], 1, SYS.s.btOn, 0.f, 0};
    _items[6]  = {"Verrou clav.","Bloque touches hors G0",            "ENT", _valBuf[6], 1, SYS.s.kbdLock, 0.f, 0};
    _items[7]  = {"Sync NTP",    "Heure via Internet",                "ENT", _valBuf[7], 0, false, 0.f, 0};
    _items[8]  = {"Heure man.",  "Reglage HHMM local",                "ENT", _valBuf[8], 0, false, 0.f, 0};
    _items[9]  = {"A propos",    "SoC, Flash, Heap, SD",              "ENT", _valBuf[9], 3, false, 0.f, 0};
    _items[10] = {"Redemarrer",  "Sauve NVS et reboot",               "ENT", _valBuf[10],0, false, 0.f, th().amber};
    _items[11] = {"Veille prof.","Reveil bouton G0",                  "ENT", _valBuf[11],0, false, 0.f, th().danger};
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
        toast(SYS.theme().name, 1000);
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

  void activate(int i) {
    switch (i) {
      case 3: SYS.setSilent(!SYS.s.silent); break;
      case 4: SYS.setWifi(!SYS.s.wifiOn); toast(SYS.s.wifiOn ? "Wi-Fi ON" : "Wi-Fi OFF"); break;
      case 5: SYS.setBt(!SYS.s.btOn); toast(SYS.s.btOn ? "BT ON" : "BT OFF"); break;
      case 6: SYS.s.kbdLock = !SYS.s.kbdLock; SYS.save(); break;
      case 7: {
        if (!SYS.s.wifiOn) SYS.setWifi(true);
        toast("Sync NTP...");
        if (SYS.syncNtp()) { toast("Heure: " + SYS.timeStr()); AudioFX::ok(); }
        else { toast("NTP impossible (Wi-Fi ?)"); AudioFX::err(); }
        break;
      }
      case 8: _prompt.open("Heure manuelle (HHMM)", SYS.clockValid() ? SYS.timeStr() : "1200", false, 5); break;
      case 9: _page = 1; break;
      case 10: SYS.reboot(); break;
      case 11: SYS.deepSleep(); break;
      default: break;
    }
  }

  void drawAbout() {
    const Theme& t = th();
    cardOutlined(6, CONTENT_Y + 3, scrW() - 12, scrH() - CONTENT_Y - 17,
                 t.surfaceContainer, t.outlineVariant, Shape::CARD);
    CANVAS->setTextFont(&fonts::Font2);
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
