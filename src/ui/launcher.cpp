#include "ui/launcher.h"
#include "ui/appicons.h"
#include "core/i18n.h"
#include "core/taskmgr.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/storage.h"
#include "core/audio.h"
#include "core/extras.h"
#include <LittleFS.h>
#include <math.h>
#include <stdio.h>
#include <ctype.h>
#include <vector>

static bool matchInsensitive(const char* hay, const char* needle) {
  if (!needle || !needle[0]) return true;
  if (!hay) return false;
  for (const char* p = hay; *p; p++) {
    const char* a = p;
    const char* b = needle;
    while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
      a++; b++;
    }
    if (!*b) return true;
  }
  return false;
}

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

void Launcher::buildFiltered(std::vector<int>& out) const {
  out.clear();
  const auto& apps = REGISTRY.visibleApps();
  const char* q = _query.c_str();
  for (size_t i = 0; i < apps.size(); i++) {
    if (!_searching || _query.length() == 0 ||
        matchInsensitive(appDisplayName(apps[i].manifest.id.c_str(), apps[i].manifest.name.c_str()), q) ||
        matchInsensitive(apps[i].manifest.name.c_str(), q) ||
        matchInsensitive(apps[i].manifest.id.c_str(), q) ||
        matchInsensitive(apps[i].manifest.category.c_str(), q)) {
      out.push_back((int)i);
    }
  }
}

void Launcher::reset() {
  _sel = 0;
  _page = 0;
  _reorder = false;
  _grabbed = false;
  _searching = false;
  _query = "";
  ensureAnimInit();
  _pageSpring.snap(0.f);
}

void Launcher::setReorderMode(bool on) {
  _reorder = on;
  _grabbed = false;
  if (on) {
    _searching = false;
    _query = "";
    toast(tr(StrId::LAUNCHER_REORDER_HINT), 2000);
  }
}

void Launcher::onFocus() {
  ensureAnimInit();
  std::vector<int> filt;
  buildFiltered(filt);
  int n = (int)filt.size();
  if (n > 0 && _sel >= n) _sel = n - 1;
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
  if (apps.empty()) return -1;

  // Toggle recherche instantanee (NucleoOS-style) avec 'f' hors mode disposer
  if (!_reorder && !_searching && in.pressed('f')) {
    _searching = true;
    _query = "";
    _sel = 0;
    _page = 0;
    _pageSpring.snap(0.f);
    AudioFX::click();
    return -1;
  }

  // Saisie active dans la barre de recherche
  if (_searching) {
    if (in.pEsc) {
      _searching = false;
      _query = "";
      _sel = 0;
      _page = 0;
      _pageSpring.snap(0.f);
      AudioFX::back();
      return -1;
    }
    if (in.pBackspace && _query.length() > 0) {
      _query.remove(_query.length() - 1);
      _sel = 0;
      _page = 0;
      _pageSpring.snap(0.f);
      AudioFX::click();
    }
    for (size_t i = 0; i < in.chars.length(); i++) {
      char c = in.chars[i];
      if (c >= 32 && c < 127 && _query.length() < 16) {
        _query += c;
        _sel = 0;
        _page = 0;
        _pageSpring.snap(0.f);
        AudioFX::navTick();
      }
    }
  }

  std::vector<int> filt;
  buildFiltered(filt);
  int n = (int)filt.size();
  if (n <= 0) {
    if (_searching && in.pEnter) {
      AudioFX::back();
    }
    return -1;
  }

  int pages = (n + PER_PAGE - 1) / PER_PAGE;
  if (_sel < 0) _sel = 0;
  if (_sel >= n) _sel = n - 1;

  // Toggle mode reorganisation avec 'm' / Opt (hors recherche)
  if (!_searching && in.pPaneSwitch) {
    setReorderMode(!_reorder);
    AudioFX::paneSwitch();
    return -1;
  }

  if (!_reorder && !_searching) {
    // Raccourcis 1-4 : lance les apps favorites epinglees
    for (int fi = 0; fi < FavMgr::MAX_FAVS; fi++) {
      if (in.pressed((char)('1' + fi))) {
        String favs[FavMgr::MAX_FAVS];
        FavMgr::load(favs);
        if (favs[fi].length()) {
          const auto& vis = REGISTRY.visibleApps();
          for (size_t vi = 0; vi < vis.size(); vi++) {
            if (vis[vi].manifest.id == favs[fi].c_str()) {
              AudioFX::ok();
              return (int)vi;
            }
          }
        }
      }
    }
    // Touche p : epingler / desepingler l'app selectionnee
    if (in.pressed('p') && n > 0) {
      String id = apps[(size_t)filt[(size_t)_sel]].manifest.id.c_str();
      bool added = FavMgr::toggle(id);
      toast(added ? L3("Epingle (1-4)", "Pinned (1-4)", "Fissata (1-4)") : L3("Retire favoris", "Unpinned", "Rimossa pref."), 1100);
      AudioFX::click();
      return -1;
    }
  }

  if (_reorder) {
    if (in.pEsc) {
      _reorder = false;
      _grabbed = false;
      toast(tr(StrId::LAUNCHER_ORDER_SAVED), 1200);
      AudioFX::ok();
      return -1;
    }
    if (in.pressed('r')) {
      REGISTRY.resetOrder();
      _grabbed = false;
      _sel = 0;
      _page = 0;
      toast(tr(StrId::LAUNCHER_ORDER_RESET), 1200);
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

  if (!_reorder && (in.pEnter || (!_searching && in.pSpace))) {
    int realIdx = filt[(size_t)_sel];
    if (_searching) {
      _searching = false;
      _query = "";
      _sel = 0;
      _page = 0;
    }
    AudioFX::ok();
    return realIdx;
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
  std::vector<int> filt;
  buildFiltered(filt);
  int n = (int)filt.size();
  int w = scrW();
  int pages = (n > 0) ? ((n + PER_PAGE - 1) / PER_PAGE) : 1;
  if (_sel >= n && n > 0) _sel = n - 1;
  if (_sel < 0) _sel = 0;

  bool hasWall = drawWallpaperIfSet();
  if (!hasWall) {
    CANVAS->fillScreen(t.surfaceContainerLowest);
    CANVAS->fillEllipse(w - 22, 6, 86, 48, mixColor(t.primary, t.surfaceContainerLowest, 0.86f));
    CANVAS->fillEllipse(24, scrH() + 8, 78, 44, mixColor(t.tertiary, t.surfaceContainerLowest, 0.89f));
  }

  CANVAS->setFont(&fonts::Font2);
  CANVAS->setTextDatum(middle_left);

  if (_searching) {
    // Barre de recherche pilule Material You 3
    CANVAS->fillRoundRect(6, CONTENT_Y + 2, w - 42, 13, 6, t.surfaceContainerHigh);
    CANVAS->drawRoundRect(6, CONTENT_Y + 2, w - 42, 13, 6, t.primary);
    String qShow = String("> ") + _query + (((millis() / 350) % 2 == 0) ? "_" : "");
    CANVAS->setTextColor(t.text);
    CANVAS->drawString(qShow.c_str(), 12, CONTENT_Y + 9);
  } else {
    CANVAS->fillRect(8, CONTENT_Y + 4, 3, 9, _reorder ? t.amber : t.primary);
    CANVAS->setTextColor(_reorder ? t.amber : t.text);
    CANVAS->drawString(_reorder ? tr(StrId::LAUNCHER_MOVE) : tr(StrId::LAUNCHER_APPS), 15, CONTENT_Y + 9);

    if (n > 0) {
      int realIdx = filt[(size_t)_sel];
      char sub[32];
      truncateText(appDisplayName(apps[(size_t)realIdx].manifest.id.c_str(), apps[(size_t)realIdx].manifest.name.c_str()), 92, sub, sizeof(sub));
      CANVAS->setTextColor(_reorder ? t.text : t.primary);
      CANVAS->drawString(sub, _reorder ? 74 : 50, CONTENT_Y + 9);
    }
    if (!_reorder) {
      // Badge discret pilule 'f' pour recherche rapide
      CANVAS->fillRoundRect(w - 58, CONTENT_Y + 2, 22, 13, 6, t.surfaceContainerHigh);
      CANVAS->drawRoundRect(w - 58, CONTENT_Y + 2, 22, 13, 6, t.outlineVariant);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("f?", w - 47, CONTENT_Y + 9);
      CANVAS->fillRoundRect(w - 92, CONTENT_Y + 2, 31, 13, 6, t.surfaceContainerHigh);
      CANVAS->drawRoundRect(w - 92, CONTENT_Y + 2, 31, 13, 6, t.outlineVariant);
      CANVAS->setTextColor(t.primary);
      CANVAS->drawString("1-4 p", w - 76, CONTENT_Y + 9);
      CANVAS->setTextDatum(middle_left);
    }
  }

  char pg[16];
  snprintf(pg, sizeof(pg), "%d/%d", _page + 1, pages);
  CANVAS->setTextColor(t.sub);
  CANVAS->setTextDatum(middle_right);
  CANVAS->drawString(pg, w - 8, CONTENT_Y + 9);
  CANVAS->setTextDatum(top_left);

  if (n == 0) {
    cardOutlined(20, CONTENT_Y + 28, w - 40, 44, t.surfaceContainer, t.outlineVariant, Shape::CARD);
    CANVAS->setTextDatum(middle_center);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(tr(StrId::SEARCH_NONE), w / 2, CONTENT_Y + 50);
    CANVAS->setTextDatum(top_left);
    return;
  }

  const int tileW = 54, tileH = 38, gapX = 5, gapY = 6;
  const int gridW = COLS * tileW + (COLS - 1) * gapX;
  const int x0 = (w - gridW) / 2;
  const int y0 = CONTENT_Y + 18;

  CANVAS->setClipRect(0, CONTENT_Y + 15, w, scrH() - CONTENT_Y - 28);
  int pageOffPx = (int)(_pageSpring.value + 0.5f);

  if (_pageSpring.settled() && n > 0) {
    int fx = (int)(_focusX.value + 0.5f);
    int fy = (int)(_focusY.value + 0.5f);
    int realSel = filt[(size_t)_sel];
    uint32_t fc = _reorder ? (_grabbed ? t.amber : t.primary) : apps[(size_t)realSel].manifest.color;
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
      int realIdx = filt[(size_t)idx];
      int cx = baseX + (i % COLS) * (tileW + gapX);
      int cy = y0 + (i / COLS) * (tileH + gapY);
      bool sel = (idx == _sel);
      if (sel && _reorder && _grabbed) cy += wobble;

      const RegisteredApp& ra = apps[(size_t)realIdx];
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
      uint32_t iconFg  = sel ? contrastOn(col) : t.text;
      CANVAS->fillRoundRect(cx + (tileW - 26) / 2, cy + 3, 26, 20, 6, badgeBg);
      drawAppIcon(ra.manifest.id.c_str(), cx + tileW / 2, cy + 13, iconFg, badgeBg);

      CANVAS->setFont(&fonts::Font0);
      const char* dispNm = appDisplayName(ra.manifest.id.c_str(), ra.manifest.name.c_str());
      truncateText(dispNm, tileW - 4, nmBuf, sizeof(nmBuf));
      CANVAS->setTextColor(sel ? t.onPrimaryContainer : t.sub);
      CANVAS->setTextDatum(middle_center);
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
