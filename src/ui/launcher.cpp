#include "ui/launcher.h"
#include "apps/apps.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/audio.h"
#include <math.h>

void buildAppRegistry(std::vector<AppDef>& out) {
  out = {
    {"Fichiers",  "F",  0x8AB4F8, createFilesApp},    // bleu Pixel
    {"Notes",     "N",  0xFDD663, createNotesApp},    // jaune
    {"Calculatrice","=",0x81C995, createCalcApp},     // vert
    {"Horloge",   "H",  0xF28B82, createClockApp},    // rouge doux
    {"Wi-Fi",     "W",  0x6FD3A7, createWifiApp},
    {"Reseau",    "#",  0xA8C7FA, createNetToolsApp},
    {"Bluetooth", "B",  0x5F97F6, createBleApp},
    {"Securite",  "S",  0xFF8A80, createPentestApp},
    {"InfraRouge","IR", 0xFFAB91, createIrApp},
    {"Audio",     "A",  0xC4B5FD, createAudioApp},
    {"GPIO/I2C",  "G",  0x80CBC4, createGpioApp},
    {"E-Book",    "E",  0xBCAAA4, createEbookApp},
    {"Snake",     "Sn", 0xA5D6A7, createSnakeApp},
    {"Tetris",    "T",  0xCE93D8, createTetrisApp},
    {"Flappy",    "Fl", 0xFFF59D, createFlappyApp},
    {"2048",      "48", 0xFFCC80, createGame2048App},
    {"CHIP-8",    "C8", 0xB0BEC5, createChip8App},
    {"Parametres","*",  0xB0BEC5, createSettingsApp},
  };
}

int Launcher::update(const InputState& in) {
  int n = (int)_apps.size();
  int perPage = PER_PAGE;
  int pages = (n + perPage - 1) / perPage;
  if (in.pRight && _sel % COLS < COLS - 1 && _sel + 1 < n) { _sel++; AudioFX::click(); }
  if (in.pLeft && _sel % COLS > 0) { _sel--; AudioFX::click(); }
  if (in.pDown && _sel + COLS < n) { _sel += COLS; AudioFX::click(); }
  if (in.pUp && _sel - COLS >= 0) { _sel -= COLS; AudioFX::click(); }
  int targetPage = _sel / perPage;
  if (in.pTab) { // page suivante directe
    int np = (targetPage + 1) % pages;
    _sel = np * perPage;
    AudioFX::click();
  }
  if (_sel >= n) _sel = n - 1;
  (void)pages;
  if (in.pEnter) {
    AudioFX::ok();
    return _sel;
  }
  return -1;
}

void Launcher::draw() {
  const Theme& t = th();
  int n = (int)_apps.size();
  int page = _sel / PER_PAGE;
  int pages = (n + PER_PAGE - 1) / PER_PAGE;
  // Animation de transition de page (glissement horizontal)
  float targetOff = -(float)page * scrW();
  _pageOff += (targetOff - _pageOff) * 0.22f;
  if (fabsf(targetOff - _pageOff) < 0.6f) _pageOff = targetOff;

  // Fond avec halos accent (degrade simule par deux ellipses teintees)
  CANVAS->fillScreen(t.bg);
  CANVAS->fillEllipse(215, -25, 90, 60, mixColor(t.accent, t.bg, 0.78f));
  CANVAS->fillEllipse(20, 150, 80, 55, mixColor(t.secondary, t.bg, 0.82f));

  CANVAS->setTextFont(&fonts::FreeSans9pt7b);
  CANVAS->setTextColor(t.text);
  CANVAS->setTextDatum(top_left);
  CANVAS->drawString("CardOS", 10, CONTENT_Y + 2);
  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextColor(t.sub);
  char pg[16];
  snprintf(pg, sizeof(pg), "%d/%d", page + 1, pages);
  CANVAS->setTextDatum(top_right);
  CANVAS->drawString(pg, scrW() - 10, CONTENT_Y + 6);
  CANVAS->setTextDatum(top_left);

  int tileW = 52, tileH = 40, gapX = 6, gapY = 8;
  int gridW = COLS * tileW + (COLS - 1) * gapX;
  int x0 = (scrW() - gridW) / 2;
  int y0 = CONTENT_Y + 20;
  for (int p = 0; p < pages; p++) {
    float pageSlide = (p - page + (targetOff - _pageOff) / scrW());
    int baseX = x0 + (int)(pageSlide * scrW());
    for (int i = 0; i < PER_PAGE; i++) {
      int idx = p * PER_PAGE + i;
      if (idx >= n) break;
      int cx = baseX + (i % COLS) * (tileW + gapX);
      int cy = y0 + (i / COLS) * (tileH + gapY);
      if (cx + tileW < 0 || cx > scrW()) continue;
      bool sel = idx == _sel;
      const AppDef& a = _apps[idx];
      uint32_t tileCol = sel ? a.color : mixColor(a.color, t.surface, 0.55f);
      if (sel) {
        CANVAS->fillRoundRect(cx - 3, cy - 3, tileW + 6, tileH + 6, 16, mixColor(a.color, t.bg, 0.55f));
      }
      CANVAS->fillRoundRect(cx, cy, tileW, tileH, 13, tileCol);
      CANVAS->fillCircle(cx + 12, cy + 10, 14, mixColor(tileCol, 0xFFFFFF, 0.18f));
      CANVAS->setTextFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(0x101418);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString(a.glyph, cx + tileW / 2, cy + 15);
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      // Libelle tronque a 8 caracteres
      String nm = a.name;
      if (nm.length() > 9) nm = nm.substring(0, 8) + ".";
      CANVAS->drawString(nm, cx + tileW / 2, cy + tileH - 7);
      CANVAS->setTextDatum(top_left);
    }
  }
  // Points de pagination
  int dotY = scrH() - 8;
  for (int p = 0; p < pages; p++) {
    int dx = scrW() / 2 + (p - (pages - 1) / 2) * 12;
    if (p == page) CANVAS->fillCircle(dx, dotY, 3, t.accent);
    else CANVAS->fillCircle(dx, dotY, 2, t.surfaceHigh);
  }
  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextColor(t.sub);
  CANVAS->setTextDatum(bottom_center);
  CANVAS->drawString(SYS.dateStr(), scrW() / 2, scrH() - 13);
  CANVAS->setTextDatum(top_left);
}
