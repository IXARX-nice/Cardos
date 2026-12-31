#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include "core/system.h"
#include "core/storage.h"
#include <WiFi.h>
#include <LittleFS.h>
#include <esp_system.h>
#include <time.h>

// Centre de configuration : theme Material You, luminosite/volume, radios,
// horloge (NTP/manuelle), infos systeme, redemarrage, veille, formatage LFS.
class SettingsApp : public AppBase {
public:
  const char* title() const override { return "Parametres"; }
  bool wantsEsc() const override { return _page == 0 && !_prompt.active; }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      if (_prompt.update(in) && !_prompt.cancelled) applyTimeInput();
      _prompt.draw();
      return;
    }
    if (_page != 0) {
      if (in.pEsc || in.pEnter) _page = 0;
      draw();
      return;
    }
    updateList(in);
    draw();
  }

private:
  int _sel = 0, _scroll = 0;
  int _page = 0; // 0 liste 1 a propos 2 stockage
  bool _confirmFormat = false;
  TextPrompt _prompt;

  static constexpr int NITEMS = 12;

  String itemLabel(int i) {
    switch (i) {
      case 0: return "Theme";
      case 1: return "Luminosite";
      case 2: return "Volume";
      case 3: return "Mode silencieux";
      case 4: return "Wi-Fi";
      case 5: return "Bluetooth";
      case 6: return "Verrouillage clavier";
      case 7: return "Synchroniser l'heure (NTP)";
      case 8: return "Regler l'heure manuellement";
      case 9: return "Informations systeme";
      case 10: return "Redemarrer";
      case 11: return "Mise en veille profonde";
      default: return "";
    }
  }
  String itemValue(int i) {
    switch (i) {
      case 0: return SYS.theme().name;
      case 1: return String(SYS.s.brightness * 100 / 255) + "%";
      case 2: return String(SYS.s.volume * 100 / 255) + "%";
      case 3: return SYS.s.silent ? "ON" : "OFF";
      case 4: return SYS.s.wifiOn ? (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "active") : "OFF";
      case 5: return SYS.s.btOn ? "ON" : "OFF";
      case 6: return SYS.s.kbdLock ? "ON" : "OFF";
      case 7: return SYS.clockValid() ? SYS.timeStr() : "non synchronisee";
      case 8: return SYS.timeStr();
      default: return "";
    }
  }
  bool isToggle(int i) { return i >= 3 && i <= 6; }
  bool toggleState(int i) {
    switch (i) {
      case 3: return SYS.s.silent;
      case 4: return SYS.s.wifiOn;
      case 5: return SYS.s.btOn;
      case 6: return SYS.s.kbdLock;
      default: return false;
    }
  }

  void adjust(int i, int dir) {
    switch (i) {
      case 0: {
        int v = (int)SYS.s.theme + dir;
        if (v < 0) v = THEME_COUNT - 1;
        if (v >= THEME_COUNT) v = 0;
        SYS.s.theme = (uint8_t)v;
        SYS.save();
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
    if (SYS.setClock(h, m)) { toast("Heure reglee: " + SYS.timeStr()); AudioFX::ok(); }
    else { toast("Echec reglages"); AudioFX::err(); }
  }

  void activate(int i) {
    switch (i) {
      case 3: SYS.setSilent(!SYS.s.silent); break;
      case 4: SYS.setWifi(!SYS.s.wifiOn); toast(SYS.s.wifiOn ? "Wi-Fi active" : "Wi-Fi desactive"); break;
      case 5: SYS.setBt(!SYS.s.btOn); toast(SYS.s.btOn ? "Bluetooth active" : "Bluetooth desactive"); break;
      case 6: SYS.s.kbdLock = !SYS.s.kbdLock; SYS.save(); break;
      case 7: {
        if (!SYS.s.wifiOn) SYS.setWifi(true);
        toast("Synchronisation NTP...");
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

  void updateList(const InputState& in) {
    if (in.pDown && _sel < NITEMS - 1) { _sel++; _confirmFormat = false; AudioFX::click(); }
    if (in.pUp && _sel > 0) { _sel--; _confirmFormat = false; AudioFX::click(); }
    if (in.pLeft) { adjust(_sel, -1); AudioFX::click(); }
    if (in.pRight) { adjust(_sel, 1); AudioFX::click(); }
    if (in.pEnter) {
      if (_sel == 1 || _sel == 2) adjust(_sel, 1);
      else { activate(_sel); AudioFX::ok(); }
    }
    // Formatage LittleFS : touche 'f' deux fois (garde-fou)
    if (in.pressed('f')) {
      if (!_confirmFormat) { _confirmFormat = true; toast("f = confirmer FORMATAGE LittleFS"); }
      else {
        LittleFS.end();
        bool ok = LittleFS.begin(true);
        ok = ok && LittleFS.begin(false);
        toast(ok ? "LittleFS formate" : "Echec formatage");
        AudioFX::notify();
        _confirmFormat = false;
        STO.lfsOk = ok;
      }
    }
  }

  void drawList() {
    const Theme& t = th();
    int y0 = CONTENT_Y + 2;
    int itemH = 13;
    int rows = (scrH() - y0 - 12) / itemH;
    if (_sel < _scroll) _scroll = _sel;
    if (_sel >= _scroll + rows) _scroll = _sel - rows + 1;
    CANVAS->setTextFont(&fonts::Font2);
    for (int r = 0; r < rows; r++) {
      int i = _scroll + r;
      if (i >= NITEMS) break;
      int y = y0 + r * itemH;
      bool sel = i == _sel;
      if (sel) CANVAS->fillRoundRect(4, y, scrW() - 8, itemH - 2, 7, t.accentSoft);
      CANVAS->setTextColor(sel ? t.accent : t.text);
      CANVAS->setTextDatum(top_left);
      CANVAS->drawString(itemLabel(i), 9, y + 3);
      CANVAS->setTextColor(t.sub);
      CANVAS->setTextDatum(top_right);
      if (isToggle(i)) {
        CANVAS->drawString(itemValue(i), scrW() - 40, y + 3);
        CANVAS->setTextDatum(top_left);
        togglePill(scrW() - 34, y + 1, toggleState(i));
      } else {
        CANVAS->drawString(itemValue(i), scrW() - 9, y + 3);
      }
      CANVAS->setTextDatum(top_left);
      if (i == 1 || i == 2) {
        float fr = i == 1 ? SYS.s.brightness / 255.f : SYS.s.volume / 255.f;
        progressBar(9, y + itemH - 3, 70, 3, fr, t.accent);
      }
    }
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(bottom_left);
    CANVAS->drawString("Gauche/Droite/Entree  f=Formater LFS (x2)", 6, scrH() - 2);
    CANVAS->setTextDatum(top_left);
  }

  void drawAbout() {
    const Theme& t = th();
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.text);
    CANVAS->setTextDatum(top_left);
    uint64_t flash = ESP.getFlashChipSize();
    uint64_t sdTot = STO.sdOk ? STO.totalBytes(STO.fsByIndex(0)) : 0;
    uint64_t sdFree = STO.sdOk ? STO.freeBytes(STO.fsByIndex(0)) : 0;
    struct Line { const char* k; String v; };
    Line lines[] = {
      {"Version", CARDOS_NAME " " CARDOS_VERSION},
      {"SoC", String(ESP.getChipModel()) + " @" + String((int)ESP.getCpuFreqMHz()) + " MHz"},
      {"Flash", STO.fmtSize(flash)},
      {"PSRAM", STO.fmtSize(ESP.getPsramSize()) + " (ADV = 0)"},
      {"Heap libre", STO.fmtSize(ESP.getFreeHeap())},
      {"SD", STO.sdOk ? (STO.fmtSize(sdFree) + " / " + STO.fmtSize(sdTot)) : "absente"},
      {"LittleFS", STO.fmtSize(STO.freeBytes(STO.fsByIndex(1))) + " libre"},
      {"Batterie", String(SYS.batteryLevel()) + " % — " + String(SYS.batteryVoltageMv()) + " mV"},
      {"Theme", SYS.theme().name},
      {"Horloge", SYS.dateStr() + " " + SYS.timeStr()},
    };
    int y = CONTENT_Y + 6;
    for (auto& l : lines) {
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(l.k, 10, y);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(top_right);
      CANVAS->drawString(l.v, scrW() - 10, y);
      CANVAS->setTextDatum(top_left);
      y += 11;
    }
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("Esc = retour", 10, scrH() - 11);
  }

  void draw() {
    if (_page == 1) drawAbout();
    else drawList();
  }
};

AppBase* createSettingsApp() { return new SettingsApp(); }
