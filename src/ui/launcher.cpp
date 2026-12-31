#include "ui/launcher.h"
#include "apps/apps.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/audio.h"
#include <math.h>
#include <stdio.h>

void buildAppRegistry(std::vector<AppDef>& out) {
  out = {
    {"Fichiers",   "F",  0x7AB7FF, createFilesApp},
    {"Notes",      "N",  0xF2C94C, createNotesApp},
    {"Calcul",     "=",  0x6EE7B7, createCalcApp},
    {"Horloge",    "H",  0xFF8E8A, createClockApp},
    {"Wi-Fi",      "W",  0x5CE0A8, createWifiApp},
    {"Reseau",     "#",  0x93C5FD, createNetToolsApp},
    {"Bluetooth",  "B",  0x60A5FA, createBleApp},
    {"Securite",   "S",  0xFF7B72, createPentestApp},
    {"InfraRouge", "IR", 0xFFA782, createIrApp},
    {"Audio",      "A",  0xC4B5FD, createAudioApp},
    {"GPIO/I2C",   "G",  0x5EEAD4, createGpioApp},
    {"E-Book",     "E",  0xD6C2B8, createEbookApp},
    {"Snake",      "Sn", 0x86EFAC, createSnakeApp},
    {"Tetris",     "T",  0xE879F9, createTetrisApp},
    {"Flappy",     "Fl", 0xFDE047, createFlappyApp},
    {"2048",       "48", 0xFDBA74, createGame2048App},
    {"CHIP-8",     "C8", 0x94A3B8, createChip8App},
    {"Parametres", "*",  0xCBD5E1, createSettingsApp},
  };
}

void Launcher::ensureAnimInit() {
  if (_animInit) return;
  _pageSpring.stiffness = 240.f;
  _pageSpring.damping = 26.f;
  _focusX.stiffness = 380.f;
  _focusX.damping = 32.f;
  _focusY.stiffness = 380.f;
  _focusY.damping = 32.f;
  _pageSpring.snap(-(float)_page * scrW());
  _focusX.snap(0.f);
  _focusY.snap(0.f);
  _animInit = true;
}

void Launcher::reset() {
  _sel = 0;
  _page = 0;
  _animInit = false;
  ensureAnimInit();
}

void Launcher::onFocus() {
  ensureAnimInit();
  _pageSpring.snap(-(float)_page * scrW());
}

int Launcher::update(const InputState& in) {
  ensureAnimInit();
  int n = (int)_apps.size();
  if (n <= 0) return -1;
  int pages = (n + PER_PAGE - 1) / PER_PAGE;
  if (_sel < 0) _sel = 0;
  if (_sel >= n) _sel = n - 1;

  int col = (_sel % PER_PAGE) % COLS;
  int row = (_sel % PER_PAGE) / COLS;

  if (in.pRight) {
    if (col < COLS - 1 && _sel + 1 < n) {
      _sel++;
      AudioFX::navTick();
    } else if (_page + 1 < pages) {
      int nextPage = _page + 1;
      int cand = nextPage * PER_PAGE + row * COLS;
      _sel = (cand < n) ? cand : (n - 1);
      AudioFX::tabSwitch();
    }
  }
  if (in.pLeft) {
    if (col > 0) {
      _sel--;
      AudioFX::navTick();
    } else if (_page > 0) {
      int prevPage = _page - 1;
      int cand = prevPage * PER_PAGE + row * COLS + (COLS - 1);
      _sel = (cand < n) ? cand : (prevPage * PER_PAGE);
      AudioFX::tabSwitch();
    }
  }
  if (in.pDown) {
    if (row < ROWS - 1 && _sel + COLS < n) {
      _sel += COLS;
      AudioFX::navTick();
    }
  }
  if (in.pUp) {
    if (row > 0) {
      _sel -= COLS;
      AudioFX::navTick();
    }
  }

  // Regle unique Tab / Shift+Tab = page suivante / precedente du Launcher
  if (in.pTab) {
    int np = (_page + 1) % pages;
    _sel = np * PER_PAGE;
    AudioFX::tabSwitch();
  } else if (in.pShiftTab) {
    int np = (_page - 1 + pages) % pages;
    _sel = np * PER_PAGE;
    AudioFX::tabSwitch();
  }

  if (_sel >= n) _sel = n - 1;
  _page = _sel / PER_PAGE;

  // Mise a jour des ressorts d'animation
  _pageSpring.setTarget(-(float)_page * (float)scrW());
  _pageSpring.update(in.dt);

  const int tileW = 54, tileH = 38, gapX = 5, gapY = 6;
  const int gridW = COLS * tileW + (COLS - 1) * gapX;
  const int x0 = (scrW() - gridW) / 2;
  const int y0 = CONTENT_Y + 18;
  int li = _sel % PER_PAGE;
  _focusX.setTarget((float)(x0 + (li % COLS) * (tileW + gapX)));
  _focusY.setTarget((float)(y0 + (li / COLS) * (tileH + gapY)));
  _focusX.update(in.dt);
  _focusY.update(in.dt);

  if (in.pEnter || in.pSpace) {
    AudioFX::ok();
    return _sel;
  }
  return -1;
}

void Launcher::draw() {
  ensureAnimInit();
  const Theme& t = th();
  int n = (int)_apps.size();
  int w = scrW();
  int pages = (n > 0) ? ((n + PER_PAGE - 1) / PER_PAGE) : 1;

  // Fond sobre Material You + halos subtils (zero blur couteux, zero heap)
  CANVAS->fillScreen(t.surfaceContainerLowest);
  CANVAS->fillEllipse(w - 22, 6, 86, 48, mixColor(t.primary, t.surfaceContainerLowest, 0.86f));
  CANVAS->fillEllipse(24, scrH() + 8, 78, 44, mixColor(t.secondary, t.surfaceContainerLowest, 0.89f));

  // Header interne compact style Bruce (nom OS + compteur + raccourci Tab)
  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextDatum(middle_left);
  CANVAS->fillRect(8, CONTENT_Y + 4, 3, 9, t.primary);
  CANVAS->setTextColor(t.text);
  CANVAS->drawString("APPS", 15, CONTENT_Y + 9);
  if (n > 0) {
    char sub[32];
    truncateText(_apps[_sel].name, 110, sub, sizeof(sub));
    CANVAS->setTextColor(t.primary);
    CANVAS->drawString(sub, 50, CONTENT_Y + 9);
  }
  char pg[16];
  snprintf(pg, sizeof(pg), "%d/%d", _page + 1, pages);
  CANVAS->setTextColor(t.sub);
  CANVAS->setTextDatum(middle_right);
  CANVAS->drawString(pg, w - 8, CONTENT_Y + 9);
  CANVAS->setTextDatum(top_left);

  // Grille 4x2 avec transition horizontale corrigee (direction naturelle)
  const int tileW = 54, tileH = 38, gapX = 5, gapY = 6;
  const int gridW = COLS * tileW + (COLS - 1) * gapX;
  const int x0 = (w - gridW) / 2;
  const int y0 = CONTENT_Y + 18;

  CANVAS->setClipRect(0, CONTENT_Y + 15, w, scrH() - CONTENT_Y - 30);
  int pageOffPx = (int)(_pageSpring.value + 0.5f);

  // Anneau de focus glissant (derriere les tuiles actives)
  if (_pageSpring.settled() && n > 0) {
    int fx = (int)(_focusX.value + 0.5f);
    int fy = (int)(_focusY.value + 0.5f);
    CANVAS->fillRoundRect(fx - 2, fy - 2, tileW + 4, tileH + 4, Shape::TILE + 2,
                          mixColor(_apps[_sel].color, t.surfaceContainerLowest, 0.55f));
    CANVAS->drawRoundRect(fx - 2, fy - 2, tileW + 4, tileH + 4, Shape::TILE + 2,
                          _apps[_sel].color);
  }

  char nmBuf[24];
  for (int p = 0; p < pages; p++) {
    int baseX = x0 + p * w + pageOffPx;
    if (baseX + gridW < -4 || baseX > w + 4) continue;
    for (int i = 0; i < PER_PAGE; i++) {
      int idx = p * PER_PAGE + i;
      if (idx >= n) break;
      int cx = baseX + (i % COLS) * (tileW + gapX);
      int cy = y0 + (i / COLS) * (tileH + gapY);
      bool sel = (idx == _sel);
      const AppDef& a = _apps[idx];

      // Tuile Material You : elevation tonale + bordure 1px nette
      uint32_t tileBg = sel ? mixColor(a.color, t.surfaceContainerHigh, 0.22f)
                            : t.surfaceContainer;
      uint32_t tileBorder = sel ? a.color : t.outlineVariant;
      CANVAS->fillRoundRect(cx, cy, tileW, tileH, Shape::TILE, tileBg);
      CANVAS->drawRoundRect(cx, cy, tileW, tileH, Shape::TILE, tileBorder);

      // Pastille glyphe
      uint32_t badgeBg = sel ? a.color : mixColor(a.color, t.surfaceContainerHigh, 0.62f);
      CANVAS->fillRoundRect(cx + (tileW - 24) / 2, cy + 4, 24, 18, 6, badgeBg);
      CANVAS->setTextFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(sel ? contrastOn(a.color) : t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString(a.glyph, cx + tileW / 2, cy + 13);

      // Libelle tronque proprement
      CANVAS->setTextFont(&fonts::Font2);
      truncateText(a.name, tileW - 4, nmBuf, sizeof(nmBuf));
      CANVAS->setTextColor(sel ? t.onPrimaryContainer : t.sub);
      CANVAS->drawString(nmBuf, cx + tileW / 2, cy + tileH - 7);
    }
  }
  CANVAS->setTextDatum(top_left);
  CANVAS->clearClipRect();

  // Barre basse : indicateur de pagination pill + rappels touches discrets (zero heap)
  int dotY = scrH() - 9;
  int totalDotsW = 0;
  for (int p = 0; p < pages; p++) totalDotsW += (p == _page ? 14 : 4) + 4;
  int dx = (w - totalDotsW + 4) / 2;
  for (int p = 0; p < pages; p++) {
    int dw = (p == _page) ? 14 : 4;
    CANVAS->fillRoundRect(dx, dotY - 2, dw, 4, 2,
                          (p == _page) ? t.primary : t.outlineVariant);
    dx += dw + 4;
  }

  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextDatum(middle_left);
  CANVAS->setTextColor(t.sub);
  CANVAS->drawString("WASD/;.,/", 6, dotY);
  CANVAS->setTextDatum(middle_right);
  CANVAS->drawString("TAB:pg G0:menu", w - 6, dotY);
  CANVAS->setTextDatum(top_left);
}
