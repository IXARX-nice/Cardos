#include "ui/launcher.h"
#include "core/taskmgr.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/storage.h"
#include "core/audio.h"
#include <LittleFS.h>
#include <math.h>
#include <stdio.h>

void Launcher::ensureAnimInit() {
  if (_animInit) return;
  _pageSpring.stiffness = 280.f;
  _pageSpring.damping = 28.f;
  _focusX.stiffness = 460.f;
  _focusX.damping = 34.f;
  _focusY.stiffness = 460.f;
  _focusY.damping = 34.f;
  _pageSpring.snap(-(float)_page * scrW());
  _focusX.snap(0.f);
  _focusY.snap(0.f);
  _animInit = true;
}

void Launcher::reset() {
  _sel = 0;
  _page = 0;
  _reorder = false;
  _grabbed = false;
  _animInit = false;
  ensureAnimInit();
}

void Launcher::setReorderMode(bool on) {
  _reorder = on;
  _grabbed = false;
  if (on) toast("Mode Disposer: ENT=Saisir  ESC=Fin", 2000);
}

void Launcher::onFocus() {
  ensureAnimInit();
  const auto& apps = REGISTRY.visibleApps();
  if (!apps.empty() && _sel >= (int)apps.size()) _sel = (int)apps.size() - 1;
  if (_sel < 0) _sel = 0;
  _page = _sel / PER_PAGE;
  _pageSpring.snap(-(float)_page * scrW());
}

static bool isRunningInBg(const String& id) {
  const auto& list = TASKS.tasks();
  for (size_t i = 0; i < list.size(); i++) {
    if (list[i].id == id) return true;
  }
  return false;
}

int Launcher::update(const InputState& in) {
  ensureAnimInit();
  const auto& apps = REGISTRY.visibleApps();
  int n = (int)apps.size();
  if (n <= 0) return -1;
  int pages = (n + PER_PAGE - 1) / PER_PAGE;
  if (_sel < 0) _sel = 0;
  if (_sel >= n) _sel = n - 1;

  // Toggle mode reorganisation avec 'm' / Opt
  if (in.pPaneSwitch) {
    setReorderMode(!_reorder);
    AudioFX::paneSwitch();
    return -1;
  }

  if (_reorder) {
    if (in.pEsc) {
      _reorder = false;
      _grabbed = false;
      toast("Disposition sauvee", 1200);
      AudioFX::ok();
      return -1;
    }
    if (in.pressed('r')) {
      REGISTRY.resetOrder();
      _grabbed = false;
      _sel = 0;
      _page = 0;
      toast("Ordre par defaut", 1200);
      AudioFX::notify();
      return -1;
    }
    if (in.pEnter || in.pSpace) {
      _grabbed = !_grabbed;
      AudioFX::click();
      return -1;
    }
  }

  int col = (_sel % PER_PAGE) % COLS;
  int row = (_sel % PER_PAGE) / COLS;
  int target = _sel;

  if (in.pRight) {
    if (_reorder && _grabbed) {
      if (_sel + 1 < n) target = _sel + 1;
    } else if (col < COLS - 1 && _sel + 1 < n) {
      target = _sel + 1;
    } else if (_page + 1 < pages) {
      int cand = (_page + 1) * PER_PAGE + row * COLS;
      target = (cand < n) ? cand : (n - 1);
    }
  }
  if (in.pLeft) {
    if (_reorder && _grabbed) {
      if (_sel > 0) target = _sel - 1;
    } else if (col > 0) {
      target = _sel - 1;
    } else if (_page > 0) {
      int cand = (_page - 1) * PER_PAGE + row * COLS + (COLS - 1);
      target = (cand < n) ? cand : ((_page - 1) * PER_PAGE);
    }
  }
  if (in.pDown) {
    if (_reorder && _grabbed) {
      if (_sel + COLS < n) target = _sel + COLS;
    } else if (row < ROWS - 1 && _sel + COLS < n) {
      target = _sel + COLS;
    }
  }
  if (in.pUp) {
    if (_reorder && _grabbed) {
      if (_sel - COLS >= 0) target = _sel - COLS;
    } else if (row > 0) {
      target = _sel - COLS;
    }
  }

  if (target != _sel) {
    if (_reorder && _grabbed) {
      REGISTRY.moveVisibleApp(_sel, target);
      AudioFX::click();
    } else {
      AudioFX::navTick();
    }
    _sel = target;
  }

  if (!_reorder) {
    if (in.pTab) {
      int np = (_page + 1) % pages;
      _sel = np * PER_PAGE;
      AudioFX::tabSwitch();
    } else if (in.pShiftTab) {
      int np = (_page - 1 + pages) % pages;
      _sel = np * PER_PAGE;
      AudioFX::tabSwitch();
    }
  }

  if (_sel >= n) _sel = n - 1;
  _page = _sel / PER_PAGE;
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

  if (!_reorder && (in.pEnter || in.pSpace)) {
    AudioFX::ok();
    return _sel;
  }
  return -1;
}

static bool drawWallpaperIfSet() {
  if (SYS.s.wallpaperPath.length() == 0) return false;
  const char* p = SYS.s.wallpaperPath.c_str();
  fs::FS* fs = nullptr;
  if (STO.sdOk && SD.exists(p)) fs = STO.fsByIndex(0);
  else if (STO.lfsOk && LittleFS.exists(p)) fs = STO.fsByIndex(1);
  if (!fs) return false;
  return CANVAS->drawBmpFile(*fs, p, 0, 0, scrW(), scrH(), 0, 0, 1.0f, 1.0f);
}

void Launcher::draw() {
  ensureAnimInit();
  const Theme& t = th();
  const auto& apps = REGISTRY.visibleApps();
  int n = (int)apps.size();
  int w = scrW();
  int pages = (n > 0) ? ((n + PER_PAGE - 1) / PER_PAGE) : 1;
  if (_sel >= n && n > 0) _sel = n - 1;
  if (_sel < 0) _sel = 0;

  bool hasWall = drawWallpaperIfSet();
  if (!hasWall) {
    CANVAS->fillScreen(t.surfaceContainerLowest);
    CANVAS->fillEllipse(w - 22, 6, 86, 48, mixColor(t.primary, t.surfaceContainerLowest, 0.86f));
    CANVAS->fillEllipse(24, scrH() + 8, 78, 44, mixColor(t.secondary, t.surfaceContainerLowest, 0.89f));
  }

  CANVAS->setFont(&fonts::Font2);
  CANVAS->setTextDatum(middle_left);
  CANVAS->fillRect(8, CONTENT_Y + 4, 3, 9, _reorder ? t.amber : t.primary);
  CANVAS->setTextColor(_reorder ? t.amber : t.text);
  CANVAS->drawString(_reorder ? "DEPLACER" : "APPS", 15, CONTENT_Y + 9);
  if (n > 0) {
    char sub[32];
    truncateText(apps[(size_t)_sel].manifest.name.c_str(), 100, sub, sizeof(sub));
    CANVAS->setTextColor(_reorder ? t.text : t.primary);
    CANVAS->drawString(sub, _reorder ? 74 : 50, CONTENT_Y + 9);
  }
  char pg[16];
  snprintf(pg, sizeof(pg), "%d/%d", _page + 1, pages);
  CANVAS->setTextColor(t.sub);
  CANVAS->setTextDatum(middle_right);
  CANVAS->drawString(pg, w - 8, CONTENT_Y + 9);
  CANVAS->setTextDatum(top_left);

  const int tileW = 54, tileH = 38, gapX = 5, gapY = 6;
  const int gridW = COLS * tileW + (COLS - 1) * gapX;
  const int x0 = (w - gridW) / 2;
  const int y0 = CONTENT_Y + 18;
  CANVAS->setClipRect(0, CONTENT_Y + 15, w, scrH() - CONTENT_Y - 28);
  int pageOffPx = (int)(_pageSpring.value + 0.5f);
  if (_pageSpring.settled() && n > 0) {
    int fx = (int)(_focusX.value + 0.5f);
    int fy = (int)(_focusY.value + 0.5f);
    uint32_t fc = _reorder ? (_grabbed ? t.amber : t.primary) : apps[(size_t)_sel].manifest.color;
    CANVAS->fillRoundRect(fx - 2, fy - 2, tileW + 4, tileH + 4, Shape::TILE + 2,
                          mixColor(fc, t.surfaceContainerLowest, 0.55f));
    CANVAS->drawRoundRect(fx - 2, fy - 2, tileW + 4, tileH + 4, Shape::TILE + 2, fc);
  }

  int wobble = (_reorder && _grabbed && ((millis() / 160) % 2 == 0)) ? -1 : 0;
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
      if (sel && _reorder && _grabbed) cy += wobble;
      const RegisteredApp& ra = apps[(size_t)idx];
      uint32_t col = ra.manifest.color;
      uint32_t tileBg = sel ? mixColor(col, t.surfaceContainerHigh, 0.22f)
                            : t.surfaceContainer;
      uint32_t tileBorder = sel ? (_reorder && _grabbed ? t.amber : col) : t.outlineVariant;
      CANVAS->fillRoundRect(cx, cy, tileW, tileH, Shape::TILE, tileBg);
      CANVAS->drawRoundRect(cx, cy, tileW, tileH, Shape::TILE, tileBorder);
      // Point vert = app active en arriere-plan ; point accent = app .capp SD
      if (isRunningInBg(String(ra.manifest.id.c_str()))) {
        CANVAS->fillCircle(cx + 6, cy + 6, 2, t.ok);
      }
      if (!ra.isNative) {
        CANVAS->fillCircle(cx + tileW - 5, cy + 5, 2, t.primary);
      }
      uint32_t badgeBg = sel ? col : mixColor(col, t.surfaceContainerHigh, 0.62f);
      CANVAS->fillRoundRect(cx + (tileW - 24) / 2, cy + 4, 24, 18, 6, badgeBg);
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(sel ? contrastOn(col) : t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString(ra.manifest.glyph.c_str(), cx + tileW / 2, cy + 13);
      CANVAS->setFont(&fonts::Font2);
      truncateText(ra.manifest.name.c_str(), tileW - 4, nmBuf, sizeof(nmBuf));
      CANVAS->setTextColor(sel ? t.onPrimaryContainer : t.sub);
      CANVAS->drawString(nmBuf, cx + tileW / 2, cy + tileH - 7);
    }
  }
  CANVAS->setTextDatum(top_left);
  CANVAS->clearClipRect();

  int dotY = scrH() - 8;
  int totalDotsW = 0;
  for (int p = 0; p < pages; p++) totalDotsW += (p == _page ? 14 : 4) + 4;
  int dx = (w - totalDotsW + 4) / 2;
  for (int p = 0; p < pages; p++) {
    int dw = (p == _page) ? 14 : 4;
    CANVAS->fillRoundRect(dx, dotY - 2, dw, 4, 2,
                          (p == _page) ? (_reorder ? t.amber : t.primary) : t.outlineVariant);
    dx += dw + 4;
  }
}
