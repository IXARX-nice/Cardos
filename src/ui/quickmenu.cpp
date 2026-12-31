#include "ui/quickmenu.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/audio.h"
#include "core/storage.h"
#include <WiFi.h>

void QuickMenu::toggle() {
  active = !active;
  if (active) AudioFX::ok();
  else AudioFX::back();
}

static const char* ITEMS[] = {
  "Luminosite", "Volume", "Wi-Fi", "Bluetooth", "Silencieux",
  "Lampe torche", "Verrouillage clavier", "Capture d'ecran",
  "Accueil (Launcher)", "Mise en veille", "Redemarrer",
};
static constexpr int NITEMS = 11;

QuickAction QuickMenu::update(const InputState& in) {
  if (!active) return QuickAction::None;
  if (in.pUp && _sel > 0) { _sel--; AudioFX::click(); }
  if (in.pDown && _sel < NITEMS - 1) { _sel++; AudioFX::click(); }
  if (in.pLeft || in.pRight) {
    int d = in.pRight ? 1 : -1;
    if (_sel == 0) {
      int v = (int)SYS.s.brightness + d * 16;
      if (v < 10) v = 10; if (v > 255) v = 255;
      SYS.setBrightness((uint8_t)v);
    } else if (_sel == 1) {
      int v = (int)SYS.s.volume + d * 16;
      if (v < 0) v = 0; if (v > 255) v = 255;
      SYS.setVolume((uint8_t)v);
    }
  }
  if (in.pEnter || in.pSpace) {
    AudioFX::ok();
    switch (_sel) {
      case 0: { int v = (int)SYS.s.brightness - 32; if (v < 10) v = 255; SYS.setBrightness((uint8_t)v); break; }
      case 1: { int v = (int)SYS.s.volume + 32; if (v > 255) v = 0; SYS.setVolume((uint8_t)v); break; }
      case 2: SYS.setWifi(!SYS.s.wifiOn); toast(SYS.s.wifiOn ? "Wi-Fi active" : "Wi-Fi desactive"); break;
      case 3: SYS.setBt(!SYS.s.btOn); toast(SYS.s.btOn ? "Bluetooth active" : "Bluetooth desactive"); break;
      case 4: SYS.setSilent(!SYS.s.silent); toast(SYS.s.silent ? "Mode silencieux" : "Son active"); break;
      case 5: SYS.s.torch = !SYS.s.torch; SYS.applyBrightness(); toast(SYS.s.torch ? "Lampe torche ON" : "Lampe torche OFF"); break;
      case 6: SYS.s.kbdLock = !SYS.s.kbdLock; SYS.save(); toast(SYS.s.kbdLock ? "Clavier verrouille" : "Clavier deverrouille"); break;
      case 7: close(); return QuickAction::Screenshot;
      case 8: close(); return QuickAction::Home;
      case 9: close(); return QuickAction::Sleep;
      case 10: close(); SYS.reboot(); break;
      default: break;
    }
  }
  if (in.pEsc) { close(); AudioFX::back(); }
  return QuickAction::None;
}

static String stateOf(int i) {
  switch (i) {
    case 0: return String(SYS.s.brightness * 100 / 255) + "%";
    case 1: return String(SYS.s.volume * 100 / 255) + "%";
    case 2: return SYS.s.wifiOn ? WiFi.localIP().toString() : "OFF";
    case 3: return SYS.s.btOn ? "ON" : "OFF";
    case 4: return SYS.s.silent ? "ON" : "OFF";
    case 5: return SYS.s.torch ? "ON" : "OFF";
    case 6: return SYS.s.kbdLock ? "ON" : "OFF";
    case 7: return STO.sdOk ? "/screenshots" : "SD KO";
    case 8: return "Esc";
    case 9: return "G0+Entree";
    case 10: return "Reset";
    default: return "";
  }
}
static bool toggleState(int i) {
  switch (i) {
    case 2: return SYS.s.wifiOn;
    case 3: return SYS.s.btOn;
    case 4: return SYS.s.silent;
    case 5: return SYS.s.torch;
    case 6: return SYS.s.kbdLock;
    default: return false;
  }
}

void QuickMenu::draw() {
  if (!active) return;
  const Theme& t = th();
  int w = scrW() - 14, h = 104;
  int x = 7, y = 14;
  // Panneau "glace" opaque (l'alpha/blend est couteux sur sprite 16bpp)
  CANVAS->fillRoundRect(x, y, w, h, 18, mixColor(t.surfaceHigh, t.bg, 0.12f));
  CANVAS->drawRoundRect(x, y, w, h, 18, t.accent);
  CANVAS->setTextFont(&fonts::FreeSans9pt7b);
  CANVAS->setTextColor(t.text);
  CANVAS->setTextDatum(top_left);
  CANVAS->drawString("Centre de controle", x + 10, y + 6);
  int lvl = SYS.batteryLevel();
  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextColor(t.sub);
  char info[48];
  snprintf(info, sizeof(info), "BAT %d%%  Heap %u Ko", lvl < 0 ? 0 : lvl,
           (unsigned)(ESP.getFreeHeap() / 1024));
  CANVAS->setTextDatum(top_right);
  CANVAS->drawString(info, x + w - 10, y + 8);
  CANVAS->setTextDatum(top_left);

  int rows = 4;
  if (_sel < _scroll) _scroll = _sel;
  if (_sel >= _scroll + rows) _scroll = _sel - rows + 1;
  int itemH = (h - 24) / rows;
  for (int r = 0; r < rows; r++) {
    int i = _scroll + r;
    if (i >= NITEMS) break;
    int yy = y + 22 + r * itemH;
    bool sel = i == _sel;
    if (sel) CANVAS->fillRoundRect(x + 6, yy, w - 12, itemH - 3, 9, t.accentSoft);
    CANVAS->setTextFont(&fonts::FreeSans9pt7b);
    CANVAS->setTextColor(sel ? t.accent : t.text);
    CANVAS->setTextDatum(middle_left);
    CANVAS->drawString(ITEMS[i], x + 12, yy + itemH / 2 - 1);
    CANVAS->setTextDatum(middle_right);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(stateOf(i), x + w - 14 - (toggleState(i) || i >= 2 && i <= 6 ? 30 : 0),
                       yy + itemH / 2 - 1);
    CANVAS->setTextDatum(top_left);
    if (i >= 2 && i <= 6) togglePill(x + w - 40, yy + itemH / 2 - 8, toggleState(i));
    if (i == 0 || i == 1) {
      float fr = i == 0 ? SYS.s.brightness / 255.f : SYS.s.volume / 255.f;
      progressBar(x + 12, yy + itemH - 7, 90, 4, fr, t.accent);
    }
  }
}
