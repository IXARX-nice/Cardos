#include "ui/quickmenu.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/audio.h"
#include "core/storage.h"
#include <WiFi.h>
#include <stdio.h>

void QuickMenu::ensureAnimInit() {
  if (_animInit) return;
  _pillY.stiffness = 360.f;
  _pillY.damping = 31.f;
  _animInit = true;
}

void QuickMenu::open() {
  ensureAnimInit();
  active = true;
  _slide.open();
  resetInputEdges();
  AudioFX::ok();
}

void QuickMenu::close() {
  if (!active && !_slide.isOpen()) return;
  active = false;
  _slide.close();
  resetInputEdges();
}

void QuickMenu::toggle() {
  if (active) {
    close();
    AudioFX::back();
  } else {
    open();
  }
}

void QuickMenu::tickAnim(float dt) {
  ensureAnimInit();
  _slide.update(dt);
  _pillY.update(dt);
}

static const char* ITEMS[] = {
  "Luminosite", "Volume", "Wi-Fi", "Bluetooth", "Silencieux",
  "Lampe torche", "Verrou clavier", "Capture BMP",
  "Accueil (Home)", "Mise en veille", "Redemarrer",
};
static constexpr int NITEMS = 11;

static void fmtState(int i, char* out, size_t cap) {
  switch (i) {
    case 0: snprintf(out, cap, "%d%%", (int)(SYS.s.brightness * 100 / 255)); break;
    case 1: snprintf(out, cap, "%d%%", (int)(SYS.s.volume * 100 / 255)); break;
    case 2:
      if (WiFi.status() == WL_CONNECTED) {
        IPAddress ip = WiFi.localIP();
        snprintf(out, cap, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
      } else {
        snprintf(out, cap, SYS.s.wifiOn ? "ON" : "OFF");
      }
      break;
    case 3: snprintf(out, cap, "%s", SYS.s.btOn ? "ON" : "OFF"); break;
    case 4: snprintf(out, cap, "%s", SYS.s.silent ? "ON" : "OFF"); break;
    case 5: snprintf(out, cap, "%s", SYS.s.torch ? "ON" : "OFF"); break;
    case 6: snprintf(out, cap, "%s", SYS.s.kbdLock ? "ON" : "OFF"); break;
    case 7: snprintf(out, cap, "%s", STO.sdOk ? "SD OK" : "SD KO"); break;
    case 8: snprintf(out, cap, "ESC"); break;
    case 9: snprintf(out, cap, "DEEP"); break;
    case 10: snprintf(out, cap, "RST"); break;
    default: out[0] = '\0'; break;
  }
}

static bool isToggleItem(int i) { return i >= 2 && i <= 6; }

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

QuickAction QuickMenu::update(const InputState& in) {
  ensureAnimInit();
  tickAnim(in.dt);
  if (!active) return QuickAction::None;

  if (in.pUp && _sel > 0) { _sel--; AudioFX::navTick(); }
  if (in.pDown && _sel < NITEMS - 1) { _sel++; AudioFX::navTick(); }
  if (in.pLeft || in.pRight) {
    int d = in.pRight ? 1 : -1;
    if (_sel == 0) {
      int v = (int)SYS.s.brightness + d * 16;
      if (v < 10) v = 10; if (v > 255) v = 255;
      SYS.setBrightness((uint8_t)v);
      AudioFX::navTick();
    } else if (_sel == 1) {
      int v = (int)SYS.s.volume + d * 16;
      if (v < 0) v = 0; if (v > 255) v = 255;
      SYS.setVolume((uint8_t)v);
      AudioFX::navTick();
    }
  }
  if (in.pTab) {
    // Tab dans G0 : saute rapidement entre blocs (Reglages -> Actions systeme)
    _sel = (_sel < 7) ? 7 : 0;
    AudioFX::tabSwitch();
  }
  if (in.pEnter || in.pSpace) {
    switch (_sel) {
      case 0: { int v = (int)SYS.s.brightness - 32; if (v < 10) v = 255; SYS.setBrightness((uint8_t)v); AudioFX::ok(); break; }
      case 1: { int v = (int)SYS.s.volume + 32; if (v > 255) v = 0; SYS.setVolume((uint8_t)v); AudioFX::ok(); break; }
      case 2: SYS.setWifi(!SYS.s.wifiOn); toast(SYS.s.wifiOn ? "Wi-Fi active" : "Wi-Fi desactive"); AudioFX::ok(); break;
      case 3: SYS.setBt(!SYS.s.btOn); toast(SYS.s.btOn ? "Bluetooth active" : "Bluetooth desactive"); AudioFX::ok(); break;
      case 4: SYS.setSilent(!SYS.s.silent); toast(SYS.s.silent ? "Mode silencieux" : "Son active"); AudioFX::ok(); break;
      case 5: SYS.s.torch = !SYS.s.torch; SYS.applyBrightness(); toast(SYS.s.torch ? "Torche ON" : "Torche OFF"); AudioFX::ok(); break;
      case 6: SYS.s.kbdLock = !SYS.s.kbdLock; SYS.save(); toast(SYS.s.kbdLock ? "Clavier verrouille" : "Clavier deverrouille"); AudioFX::ok(); break;
      case 7: AudioFX::ok(); close(); return QuickAction::Screenshot;
      case 8: AudioFX::ok(); close(); return QuickAction::Home;
      case 9: AudioFX::ok(); close(); return QuickAction::Sleep;
      case 10: AudioFX::ok(); close(); return QuickAction::Reboot;
      default: break;
    }
  }
  if (in.pEsc) {
    close();
    AudioFX::back();
  }
  return QuickAction::None;
}

void QuickMenu::draw() {
  if (!_slide.isVisible()) return;
  ensureAnimInit();
  const Theme& t = th();
  float e = _slide.eased();
  int w = scrW() - 12, h = 112;
  int x = 6;
  int yRest = 12;
  int y = (int)(-h + e * (float)(yRest + h));

  // Sheet Material You + console Bruce (zero heap alloc)
  CANVAS->fillRoundRect(x, y, w, h, Shape::SHEET, t.surfaceContainerLow);
  CANVAS->drawRoundRect(x, y, w, h, Shape::SHEET, t.primary);
  // Barre accent superieure
  CANVAS->fillRoundRect(x + (w - 34) / 2, y + 3, 34, 2, 1, t.primary);

  // Header telemetrie compact
  int hdrY = y + 8;
  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextDatum(top_left);
  CANVAS->setTextColor(t.primary);
  CANVAS->drawString("CTRL G0", x + 10, hdrY);

  int lvl = SYS.batteryLevel();
  if (lvl < 0) lvl = 0;
  char info[48];
  snprintf(info, sizeof(info), "BAT %d%%  RAM %uK", lvl, (unsigned)(ESP.getFreeHeap() / 1024));
  CANVAS->setTextColor(t.sub);
  CANVAS->setTextDatum(top_right);
  CANVAS->drawString(info, x + w - 10, hdrY);
  CANVAS->setTextDatum(top_left);
  CANVAS->drawFastHLine(x + 4, y + 20, w - 8, t.outlineVariant);

  // Liste scrollable avec pill glissante + scrollbar
  int listY = y + 23;
  int rows = 4;
  int itemH = 18;
  if (_sel < _scroll) _scroll = _sel;
  if (_sel >= _scroll + rows) _scroll = _sel - rows + 1;
  int maxScroll = NITEMS - rows;
  if (_scroll > maxScroll) _scroll = maxScroll;
  if (_scroll < 0) _scroll = 0;

  float targetY = (float)(listY + (_sel - _scroll) * itemH);
  if (fabsf(_pillY.value - targetY) > itemH * 4) _pillY.snap(targetY);
  else _pillY.setTarget(targetY);

  int innerW = w - 18;
  CANVAS->setClipRect(x + 2, listY, w - 4, rows * itemH);
  int py = (int)(_pillY.value + 0.5f);
  CANVAS->fillRoundRect(x + 6, py, innerW, itemH - 2, Shape::INNER, t.primaryContainer);
  CANVAS->drawRoundRect(x + 6, py, innerW, itemH - 2, Shape::INNER,
                        mixColor(t.primary, t.primaryContainer, 0.4f));
  CANVAS->fillRoundRect(x + 7, py + 3, 2, itemH - 8, 1, t.primary);

  char sbuf[24];
  for (int r = 0; r < rows; r++) {
    int i = _scroll + r;
    if (i >= NITEMS) break;
    int yy = listY + r * itemH;
    bool sel = (i == _sel);
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(sel ? t.onPrimaryContainer : t.text);
    CANVAS->setTextDatum(middle_left);
    CANVAS->drawString(ITEMS[i], x + 13, yy + (itemH - 2) / 2);

    fmtState(i, sbuf, sizeof(sbuf));
    if (isToggleItem(i)) {
      togglePill(x + 6 + innerW - 28, yy + 2, toggleState(i));
      CANVAS->setTextDatum(middle_right);
      CANVAS->setTextColor(toggleState(i) ? t.ok : t.sub);
      CANVAS->drawString(sbuf, x + 6 + innerW - 33, yy + (itemH - 2) / 2);
    } else if (i == 0 || i == 1) {
      float fr = (i == 0) ? (SYS.s.brightness / 255.f) : (SYS.s.volume / 255.f);
      progressBar(x + 13, yy + itemH - 6, 92, 3, fr, t.primary);
      CANVAS->setTextDatum(middle_right);
      CANVAS->setTextColor(sel ? t.primary : t.sub);
      CANVAS->drawString(sbuf, x + 6 + innerW - 6, yy + (itemH - 2) / 2);
    } else {
      CANVAS->setTextDatum(middle_right);
      CANVAS->setTextColor(sel ? t.primary : t.sub);
      CANVAS->drawString(sbuf, x + 6 + innerW - 6, yy + (itemH - 2) / 2);
    }
  }
  CANVAS->setTextDatum(top_left);
  CANVAS->clearClipRect();

  drawScrollbar(x + w - 7, listY + 1, rows * itemH - 4, NITEMS, rows, _scroll, t.primary);

  // Footer raccourcis
  int fy = y + h - 14;
  CANVAS->drawFastHLine(x + 4, fy - 1, w - 8, t.outlineVariant);
  drawBadge(x + 8, fy + 1, "ENT", t.primaryContainer, t.onPrimaryContainer);
  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextColor(t.sub);
  CANVAS->drawString("Action", x + 34, fy + 1);
  drawBadge(x + 76, fy + 1, "< >", t.surfaceContainerHighest, t.sub);
  CANVAS->drawString("Regl.", x + 100, fy + 1);
  drawBadge(x + 136, fy + 1, "G0/ESC", t.surfaceContainerHighest, t.sub);
  CANVAS->drawString("Fermer", x + 178, fy + 1);
}
