#include "ui/quickmenu.h"
#include "core/i18n.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/wifi_mgr.h"
#include "core/audio.h"
#include "core/theme.h"
#include "core/ota_mgr.h"
#include "core/cyberdeck.h"
#include <stdio.h>

static constexpr int TILE_COLS = 5;
static constexpr int TILE_ROWS = 2;
static constexpr int TILE_START = 2;
static constexpr int TILE_COUNT = TILE_COLS * TILE_ROWS;
static constexpr int TOTAL_ITEMS = TILE_START + TILE_COUNT;

static uint8_t nextDimValue(uint8_t cur) {
  static const uint8_t vals[6] = {0, 10, 15, 20, 25, 30};
  for (int i = 0; i < 6; i++) {
    if (vals[i] == cur) return vals[(i + 1) % 6];
  }
  return 15;
}

static bool isTileOn(int ti) {
  switch (ti) {
    case 0: return WIFI_MGR.isEnabled();
    case 1: return SYS.s.btOn;
    case 2: return !SYS.s.silent;
    case 3: return SYS.s.torch;
    case 4: return SYS.s.kbdLock;
    case 9: return SYS.s.dimTimeoutSec > 0;
    default: return false;
  }
}

static void drawTileIcon(int ti, int cx, int cy, uint32_t col) {
  switch (ti) {
    case 0: // Wi-Fi
      CANVAS->fillCircle(cx, cy + 4, 1, col);
      CANVAS->drawArc(cx, cy + 4, 4, 5, 225.f, 315.f, col);
      CANVAS->drawArc(cx, cy + 4, 7, 8, 220.f, 320.f, col);
      break;
    case 1: // Bluetooth
      CANVAS->drawLine(cx, cy - 5, cx, cy + 5, col);
      CANVAS->drawLine(cx, cy - 5, cx + 4, cy - 2, col);
      CANVAS->drawLine(cx + 4, cy - 2, cx - 3, cy + 3, col);
      CANVAS->drawLine(cx, cy + 5, cx + 4, cy + 2, col);
      CANVAS->drawLine(cx + 4, cy + 2, cx - 3, cy - 3, col);
      break;
    case 2: // Son / Muet
      CANVAS->fillRect(cx - 5, cy - 2, 3, 4, col);
      CANVAS->fillTriangle(cx - 2, cy - 2, cx + 2, cy - 5, cx + 2, cy + 5, col);
      CANVAS->fillTriangle(cx - 2, cy - 2, cx - 2, cy + 2, cx + 2, cy + 5, col);
      if (!SYS.s.silent) {
        CANVAS->drawArc(cx + 2, cy, 3, 4, 305.f, 55.f, col);
      } else {
        CANVAS->drawLine(cx + 4, cy - 3, cx + 7, cy + 3, col);
        CANVAS->drawLine(cx + 7, cy - 3, cx + 4, cy + 3, col);
      }
      break;
    case 3: // Torche
      CANVAS->fillCircle(cx, cy, 3, col);
      CANVAS->drawLine(cx, cy - 6, cx, cy - 4, col);
      CANVAS->drawLine(cx, cy + 4, cx, cy + 6, col);
      CANVAS->drawLine(cx - 6, cy, cx - 4, cy, col);
      CANVAS->drawLine(cx + 4, cy, cx + 6, cy, col);
      break;
    case 4: // Verrou
      CANVAS->drawArc(cx, cy - 2, 3, 4, 180.f, 360.f, col);
      CANVAS->fillRoundRect(cx - 4, cy - 2, 8, 7, 2, col);
      break;
    case 5: // Capture
      CANVAS->drawRoundRect(cx - 6, cy - 4, 12, 8, 2, col);
      CANVAS->drawCircle(cx, cy, 2, col);
      CANVAS->fillRect(cx - 3, cy - 6, 4, 2, col);
      break;
    case 6: // Reduire (accueil en gardant l'app en BG)
      CANVAS->drawRect(cx - 5, cy - 4, 10, 8, col);
      CANVAS->fillRect(cx - 3, cy + 1, 6, 2, col);
      break;
    case 7: // Veille (lune)
      CANVAS->fillCircle(cx - 1, cy, 5, col);
      break;
    case 8: // Reboot
      CANVAS->drawArc(cx, cy, 4, 5, 45.f, 315.f, col);
      CANVAS->fillTriangle(cx + 2, cy - 6, cx + 6, cy - 3, cx + 1, cy - 2, col);
      break;
    case 9: // Dim
      CANVAS->drawCircle(cx, cy, 5, col);
      CANVAS->fillCircle(cx, cy, 2, col);
      break;
    default: break;
  }
}

void QuickMenu::ensureAnimInit() {
  if (_animInit) return;
  _secSpring.stiffness = 340.f;
  _secSpring.damping = 30.f;
  _secSpring.snap(0.f);
  _animInit = true;
}

void QuickMenu::open() {
  ensureAnimInit();
  active = true;
  selectedTaskIdx = -1;
  _section = 0;
  _taskSel = 0;
  _taskScroll = 0;
  _secSpring.snap(0.f);
  TASKS.collectServices(_services);
  _slide.open();
}

void QuickMenu::close() {
  active = false;
  _slide.close();
}

void QuickMenu::snapClosed() {
  active = false;
  _slide.snapClosed();
}

void QuickMenu::toggle() {
  if (active) close();
  else open();
}

void QuickMenu::tickAnim(float dt) {
  ensureAnimInit();
  _slide.update(dt);
  _secSpring.setTarget((float)_section);
  _secSpring.update(dt);
}

// Nombre d'entrees dans la section 1 (Taches & Services) :
// 0 = [Disposer apps], 1 = [Tout fermer],
// 2.. = apps (active + background), puis services systeme
int QuickMenu::section1Count() const {
  int bg = (int)TASKS.tasks().size();
  int act = TASKS.hasActive() ? 1 : 0;
  return 2 + act + bg + (int)_services.size();
}

QuickAction QuickMenu::update(const InputState& in) {
  tickAnim(in.dt);
  if (!active) return QuickAction::None;

  TASKS.collectServices(_services);

  // Bascule rapide entre section Rapide (0) et Taches & Services (1)
  if (in.pTab || in.pShiftTab) {
    _section = (_section == 0) ? 1 : 0;
    AudioFX::tabSwitch();
    return QuickAction::None;
  }

  if (in.pEsc) {
    close();
    AudioFX::back();
    return QuickAction::None;
  }

  // --- Section 1 : Gestionnaire de taches integre ---
  if (_section == 1) {
    int n = section1Count();
    if (_taskSel >= n) _taskSel = n > 0 ? n - 1 : 0;
    if (in.pUp) {
      if (_taskSel == 0) {
        _section = 0;
        _sel = TILE_START + TILE_COLS; // remonte sur la rangee basse des tuiles
        AudioFX::tabSwitch();
      } else {
        _taskSel--;
        AudioFX::navTick();
      }
      return QuickAction::None;
    }
    if (in.pDown) {
      if (_taskSel + 1 < n) {
        _taskSel++;
        AudioFX::navTick();
      }
      return QuickAction::None;
    }

    int actCount = TASKS.hasActive() ? 1 : 0;
    int bgCount = (int)TASKS.tasks().size();

    if (in.pLeft && _taskSel == 1) { _taskSel = 0; AudioFX::navTick(); return QuickAction::None; }
    if (in.pRight && _taskSel == 0) { _taskSel = 1; AudioFX::navTick(); return QuickAction::None; }

    // Supprimer / fermer une tache avec Del ou 'x'
    if (in.pDel || in.pressed('x')) {
      if (actCount && _taskSel == 2) {
        TASKS.closeCurrent();
        toast(L3("App fermee", "App closed", "App chiusa"), 1100);
        AudioFX::back();
      } else {
        int bi = _taskSel - (2 + actCount);
        if (bi >= 0 && bi < bgCount) {
          TASKS.killTask((size_t)bi);
          toast(L3("Tache fermee", "Task closed", "Attivita chiusa"), 1200);
          AudioFX::back();
        }
      }
      return QuickAction::None;
    }

    if (in.pEnter || in.pSpace) {
      if (_taskSel == 0) {
        AudioFX::ok();
        close();
        return QuickAction::ReorderApps;
      }
      if (_taskSel == 1) {
        TASKS.closeAll();
        toast(L3("Toutes les apps fermees", "All apps closed", "Tutte le app chiuse"), 1300);
        AudioFX::back();
        return QuickAction::None;
      }
      if (actCount && _taskSel == 2) {
        // Deja au premier plan -> ferme juste G0
        close();
        AudioFX::ok();
        return QuickAction::None;
      }
      int bi = _taskSel - (2 + actCount);
      if (bi >= 0 && bi < bgCount) {
        selectedTaskIdx = bi;
        AudioFX::ok();
        close();
        return QuickAction::ResumeTask;
      }
      int si = _taskSel - (2 + actCount + bgCount);
      if (si >= 0 && si < (int)_services.size()) {
        TASKS.toggleOrStopService(_services[(size_t)si].id);
        TASKS.collectServices(_services);
      }
    }
    return QuickAction::None;
  }

  // --- Section 0 : Sliders LUM/VOL + Grille 5x2 Android ---
  if (in.pressed('d')) {
    SYS.setDnd(!SYS.s.dnd);
    toast(SYS.s.dnd ? "DND ON" : "DND OFF", 1100);
    AudioFX::ok();
    return QuickAction::None;
  }
  if (in.pressed('e')) {
    uint8_t np = (SYS.s.powerProfile + 1) % 3;
    SYS.setPowerProfile(np);
    toast(np == 0 ? "Eco 80MHz" : (np == 1 ? "Norm 160MHz" : "Perf 240MHz"), 1100);
    AudioFX::ok();
    return QuickAction::None;
  }
  if (in.pDown) {
    if (_sel == 0) _sel = TILE_START + 1;
    else if (_sel == 1) _sel = TILE_START + 3;
    else if (_sel >= TILE_START && _sel < TILE_START + TILE_COLS) _sel += TILE_COLS;
    else if (_sel >= TILE_START + TILE_COLS) {
      // Descend dans le Gestionnaire de taches integre !
      _section = 1;
      _taskSel = 0;
      _taskScroll = 0;
      AudioFX::tabSwitch();
      return QuickAction::None;
    }
    AudioFX::navTick();
  }
  if (in.pUp) {
    if (_sel >= TILE_START + TILE_COLS) _sel -= TILE_COLS;
    else if (_sel >= TILE_START && _sel <= TILE_START + 2) _sel = 0;
    else if (_sel > TILE_START + 2 && _sel < TILE_START + TILE_COLS) _sel = 1;
    AudioFX::navTick();
  }
  if (in.pLeft) {
    if (_sel == 0) {
      SYS.setBrightness((uint8_t)max(10, (int)SYS.s.brightness - 16));
      AudioFX::navTick();
    } else if (_sel == 1) {
      SYS.setVolume((uint8_t)max(0, (int)SYS.s.volume - 16));
      AudioFX::navTick();
    } else if (_sel > TILE_START) {
      _sel--;
      AudioFX::navTick();
    }
  }
  if (in.pRight) {
    if (_sel == 0) {
      SYS.setBrightness((uint8_t)min(255, (int)SYS.s.brightness + 16));
      AudioFX::navTick();
    } else if (_sel == 1) {
      SYS.setVolume((uint8_t)min(255, (int)SYS.s.volume + 16));
      AudioFX::navTick();
    } else if (_sel < TOTAL_ITEMS - 1) {
      _sel++;
      AudioFX::navTick();
    }
  }

  if (in.pEnter || in.pSpace) {
    if (_sel == 0) {
      int v = (int)SYS.s.brightness + 32;
      if (v > 255) v = 24;
      SYS.setBrightness((uint8_t)v);
      AudioFX::ok();
    } else if (_sel == 1) {
      int v = (int)SYS.s.volume + 32;
      if (v > 255) v = 0;
      SYS.setVolume((uint8_t)v);
      AudioFX::ok();
    } else {
      int tile = _sel - TILE_START;
      switch (tile) {
        case 0:
          WIFI_MGR.setEnabled(!WIFI_MGR.isEnabled());
          toast(WIFI_MGR.isEnabled() ? L3("Wi-Fi active", "Wi-Fi enabled", "Wi-Fi attivo") : L3("Wi-Fi desactive", "Wi-Fi disabled", "Wi-Fi spento"), 1200);
          AudioFX::ok();
          break;
        case 1:
          SYS.setBt(!SYS.s.btOn);
          toast(SYS.s.btOn ? "Bluetooth ON" : "Bluetooth OFF", 1200);
          AudioFX::ok();
          break;
        case 2:
          SYS.setSilent(!SYS.s.silent);
          toast(SYS.s.silent ? L3("Mode silencieux", "Silent mode", "Modo silenzioso") : L3("Son active", "Sound on", "Audio attivo"), 1200);
          AudioFX::ok();
          break;
        case 3:
          SYS.s.torch = !SYS.s.torch;
          SYS.applyBrightness();
          AudioFX::ok();
          break;
        case 4:
          SYS.s.kbdLock = !SYS.s.kbdLock;
          SYS.save();
          toast(SYS.s.kbdLock ? L3("Clavier verrouille", "Keyboard locked", "Tastiera bloccata") : L3("Clavier libre", "Keyboard unlocked", "Tastiera libera"), 1200);
          AudioFX::ok();
          break;
        case 5:
          AudioFX::ok();
          snapClosed();
          return QuickAction::Screenshot;
        case 6:
          AudioFX::ok();
          close();
          return QuickAction::Home;
        case 7:
          AudioFX::ok();
          snapClosed();
          return QuickAction::Sleep;
        case 8:
          AudioFX::ok();
          snapClosed();
          return QuickAction::Reboot;
        case 9: {
          uint8_t nv = nextDimValue(SYS.s.dimTimeoutSec);
          SYS.setDimTimeout(nv);
          char db[24];
          if (nv == 0) snprintf(db, sizeof(db), "Auto-dim OFF");
          else snprintf(db, sizeof(db), "Auto-dim %us", (unsigned)nv);
          toast(db, 1200);
          AudioFX::ok();
          break;
        }
        default: break;
      }
    }
  }
  return QuickAction::None;
}

void QuickMenu::drawSection0(int x, int y, int w) {
  const Theme& t = th();
  // Ligne 1 : Sliders LUM et VOL (y + 22 .. y + 40)
  int slW = (w - 22) / 2;
  int slH = 18;
  int slY = y + 22;
  for (int i = 0; i < 2; i++) {
    int sx = x + 8 + i * (slW + 6);
    bool sel = (_section == 0 && _sel == i);
    float frac = (i == 0 ? SYS.s.brightness : SYS.s.volume) / 255.f;
    CANVAS->fillRoundRect(sx, slY, slW, slH, 9, t.surfaceContainerHighest);
    int fw = (int)((slW - 4) * frac);
    if (fw < 8 && frac > 0.f) fw = 8;
    if (fw > 0) CANVAS->fillRoundRect(sx + 2, slY + 2, fw, slH - 4, 7, t.primaryContainer);
    CANVAS->drawRoundRect(sx, slY, slW, slH, 9, sel ? t.primary : t.outlineVariant);
    char lb[20];
    snprintf(lb, sizeof(lb), i == 0 ? L3("LUM %d%%", "BRI %d%%", "LUM %d%%") : "VOL %d%%",
             (int)((i == 0 ? SYS.s.brightness : SYS.s.volume) * 100 / 255));
    CANVAS->setFont(&fonts::Font0);
    CANVAS->setTextColor(sel ? t.primary : t.text);
    CANVAS->setTextDatum(middle_center);
    CANVAS->drawString(lb, sx + slW / 2, slY + slH / 2);
  }
  CANVAS->setTextDatum(top_left);

  // Ligne 2 & 3 : Grille 5x2 avec labels Font0 compacts (zero collision!)
  // gridY = y + 44 ; row0: box y+44..y+64, lbl y+66..y+74 ; row1: box y+77..y+97, lbl y+99..y+107
  int gridY = y + 44;
  int gapX = 4, rowStep = 33;
  int tileW = (w - 20 - gapX * (TILE_COLS - 1)) / TILE_COLS;
  int boxH = 20;
  char dimLbl[8];
  for (int r = 0; r < TILE_ROWS; r++) {
    for (int c = 0; c < TILE_COLS; c++) {
      int ti = r * TILE_COLS + c;
      int itemIdx = TILE_START + ti;
      int tx = x + 8 + c * (tileW + gapX);
      int ty = gridY + r * rowStep;
      bool sel = (_section == 0 && _sel == itemIdx);
      bool on = isTileOn(ti);
      uint32_t boxBg = on ? t.primary : t.surfaceContainerHighest;
      if (ti == 8) boxBg = sel ? t.danger : t.surfaceContainerHighest;
      uint32_t fg = on ? t.onPrimary : (sel ? t.primary : t.text);
      if (ti == 8 && sel) fg = t.surfaceContainerLowest;
      uint32_t border = sel ? t.primary : (on ? t.primary : t.outlineVariant);
      CANVAS->fillRoundRect(tx, ty, tileW, boxH, 6, boxBg);
      CANVAS->drawRoundRect(tx, ty, tileW, boxH, 6, border);
      if (sel) CANVAS->drawRoundRect(tx - 1, ty - 1, tileW + 2, boxH + 2, 7, t.primary);

      int icx = tx + tileW / 2;
      int icy = ty + boxH / 2;
      if (ti == 7) {
        CANVAS->fillCircle(icx - 1, icy, 5, fg);
        CANVAS->fillCircle(icx + 2, icy - 2, 4, boxBg);
      } else {
        drawTileIcon(ti, icx, icy, fg);
      }

      static const StrId kTileIds[TILE_COUNT] = {
        StrId::QM_TILE_WIFI, StrId::QM_TILE_BT, StrId::QM_TILE_SOUND, StrId::QM_TILE_TORCH, StrId::QM_TILE_LOCK,
        StrId::QM_TILE_SHOT, StrId::QM_TILE_HIDE, StrId::QM_TILE_SLEEP, StrId::QM_TILE_REBOOT, StrId::QM_TILE_DIM
      };
      const char* lbl = tr(kTileIds[ti]);
      if (ti == 9) {
        if (SYS.s.dimTimeoutSec == 0) snprintf(dimLbl, sizeof(dimLbl), "D:0");
        else snprintf(dimLbl, sizeof(dimLbl), "D:%us", (unsigned)SYS.s.dimTimeoutSec);
        lbl = dimLbl;
      } else if (ti == 2 && SYS.s.silent) {
        lbl = tr(StrId::QM_TILE_MUTE);
      }
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(sel ? t.primary : (on ? t.text : t.sub));
      CANVAS->setTextDatum(top_center);
      CANVAS->drawString(lbl, tx + tileW / 2, ty + boxH + 2);
    }
  }

  // Bandeau discret en bas (y + 109 .. y + 120) — zero collision avec Row 1 !
  CANVAS->fillRoundRect(x + 28, y + 109, w - 56, 10, 5, t.surfaceContainer);
  CANVAS->setFont(&fonts::Font0);
  CANVAS->setTextColor(t.sub);
  CANVAS->setTextDatum(middle_center);
  char hint[36];
  snprintf(hint, sizeof(hint), tr(StrId::QM_HINT_TASKS), (unsigned)TASKS.totalCount());
  CANVAS->drawString(hint, x + w / 2, y + 114);
  CANVAS->setTextDatum(top_left);
}

void QuickMenu::drawSection1(int x, int y, int w) {
  const Theme& t = th();
  int cy = y + 22;

  // Barre RAM libre
  uint32_t freeKb = ESP.getFreeHeap() / 1024;
  float ramFrac = 1.f - ((float)freeKb / 320.f);
  if (ramFrac < 0.05f) ramFrac = 0.05f;
  if (ramFrac > 1.f) ramFrac = 1.f;
  progressBar(x + 8, cy + 2, w - 20, 4, ramFrac, ramFrac > 0.80f ? t.danger : t.primary);
  cy += 9;

  // Deux chips d'action rapides : [Disposer] [Tout fermer] (Font0 propre!)
  int chipW = (w - 24) / 2;
  bool s0 = (_taskSel == 0);
  bool s1 = (_taskSel == 1);
  CANVAS->fillRoundRect(x + 8, cy, chipW, 13, 6, s0 ? t.primary : t.surfaceContainerHighest);
  CANVAS->setFont(&fonts::Font0);
  CANVAS->setTextDatum(middle_center);
  CANVAS->setTextColor(s0 ? t.onPrimary : t.text);
  CANVAS->drawString(tr(StrId::QM_REORDER_APPS), x + 8 + chipW / 2, cy + 7);

  CANVAS->fillRoundRect(x + 12 + chipW, cy, chipW, 13, 6, s1 ? t.danger : t.surfaceContainerHighest);
  CANVAS->setTextColor(s1 ? t.surfaceContainerLowest : t.sub);
  CANVAS->drawString(tr(StrId::QM_CLOSE_ALL), x + 12 + chipW + chipW / 2, cy + 7);
  CANVAS->setTextDatum(top_left);
  cy += 16;

  // Liste unifiee : App active + Taches BG + Services systeme
  int actCount = TASKS.hasActive() ? 1 : 0;
  const auto& bgTasks = TASKS.tasks();
  int bgCount = (int)bgTasks.size();
  int listCount = actCount + bgCount + (int)_services.size();
  const int rowH = 13;
  int vis = (y + 108 - cy) / rowH;
  if (vis < 1) vis = 1;
  int listSel = _taskSel - 2;
  if (listSel < 0) _taskScroll = 0;
  else if (listSel < _taskScroll) _taskScroll = listSel;
  else if (listSel >= _taskScroll + vis) _taskScroll = listSel - vis + 1;

  for (int i = 0; i < vis; i++) {
    int li = _taskScroll + i;
    if (li >= listCount) break;
    int ry = cy + i * rowH;
    bool sel = (listSel == li);
    if (sel) {
      CANVAS->fillRoundRect(x + 8, ry, w - 20, rowH - 1, 4, t.surfaceContainerHigh);
      CANVAS->drawRoundRect(x + 8, ry, w - 20, rowH - 1, 4, t.primary);
    }
    CANVAS->setFont(&fonts::Font0);
    if (actCount && li == 0) {
      CANVAS->fillRoundRect(x + 11, ry + 3, 6, 6, 2, t.ok);
      CANVAS->setTextColor(sel ? t.primary : t.text);
      CANVAS->drawString(TASKS.activeApp() ? TASKS.activeApp()->title() : "App", x + 21, ry + 3);
      drawBadge(x + w - 46, ry + 1, tr(StrId::QM_ACTIVE_BADGE), t.ok, contrastOn(t.ok));
    } else if (li < actCount + bgCount) {
      const RunningTask& rt = bgTasks[(size_t)(li - actCount)];
      CANVAS->fillRoundRect(x + 11, ry + 3, 6, 6, 2, rt.color);
      char nbuf[24];
      truncateText(rt.name.c_str(), 120, nbuf, sizeof(nbuf));
      CANVAS->setTextColor(sel ? t.primary : t.text);
      CANVAS->drawString(nbuf, x + 21, ry + 3);
      char mb[16];
      snprintf(mb, sizeof(mb), "%uK", (unsigned)((rt.approxRam + 512) / 1024));
      CANVAS->setTextDatum(top_right);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(mb, x + w - 14, ry + 3);
      CANVAS->setTextDatum(top_left);
    } else {
      const BgServiceInfo& sv = _services[(size_t)(li - actCount - bgCount)];
      CANVAS->fillCircle(x + 14, ry + 6, 3, sv.active ? sv.color : t.outlineVariant);
      CANVAS->setTextColor(sel ? t.primary : (sv.active ? t.text : t.sub));
      CANVAS->drawString(sv.name, x + 21, ry + 3);
      char db[20];
      truncateText(sv.detail, 92, db, sizeof(db));
      CANVAS->setTextDatum(top_right);
      CANVAS->setTextColor(sv.active ? sv.color : t.sub);
      CANVAS->drawString(db, x + w - 14, ry + 3);
      CANVAS->setTextDatum(top_left);
    }
  }

  CANVAS->fillRoundRect(x + 22, y + 109, w - 44, 10, 5, t.surfaceContainer);
  CANVAS->setFont(&fonts::Font0);
  CANVAS->setTextColor(t.sub);
  CANVAS->setTextDatum(middle_center);
  CANVAS->drawString(tr(StrId::QM_FOOTER_TASKS), x + w / 2, y + 114);
  CANVAS->setTextDatum(top_left);
}

void QuickMenu::draw() {
  if (!_slide.isVisible()) return;
  const Theme& t = th();
  float e = _slide.eased();
  int w = scrW() - 10, h = 123;
  int x = 5;
  int yRest = 6;
  int y = (int)(-h + e * (float)(yRest + h));
  CANVAS->fillRoundRect(x, y, w, h, Shape::SHEET, t.surfaceContainerLow);
  CANVAS->drawRoundRect(x, y, w, h, Shape::SHEET, t.primary);
  CANVAS->fillRoundRect(x + (w - 30) / 2, y + 3, 30, 2, 1, t.primary);

  // Header commun avec espace net entre "G0" et le titre
  CANVAS->setFont(&fonts::Font2);
  CANVAS->setTextDatum(top_left);
  CANVAS->setTextColor(t.primary);
  CANVAS->drawString("G0", x + 8, y + 6);
  CANVAS->setTextColor(t.text);
  CANVAS->drawString(_section == 0 ? tr(StrId::QM_QUICK) : tr(StrId::QM_TASKS), x + 31, y + 6);
  int lvl = SYS.batteryLevel();
  if (lvl < 0) lvl = 0;
  char info[48];
  snprintf(info, sizeof(info), "%s%sB%d %dC %d%%", OTA_MGR.hasUpdate() ? "OTA " : "", SYS.s.dnd ? "DND " : "", BgTasks::activeCount(), (int)ThermalMgr::dieTempC(), lvl);
  CANVAS->setFont(&fonts::Font0);
  CANVAS->setTextColor(t.sub);
  CANVAS->setTextDatum(middle_right);
  CANVAS->drawString(info, x + w - 12, y + 13);
  CANVAS->setTextDatum(top_left);

  // Defilement vertical fluide entre Section 0 (Rapide) et Section 1 (Taches)
  int bodyY = y + 21;
  int bodyH = h - 22;
  CANVAS->setClipRect(x + 2, bodyY, w - 4, bodyH);
  float off = _secSpring.value;
  int oy0 = y - (int)(off * (float)bodyH);
  int oy1 = oy0 + bodyH;
  if (oy0 > y - bodyH && oy0 < y + h) drawSection0(x, oy0, w);
  if (oy1 > y - bodyH && oy1 < y + h) drawSection1(x, oy1, w);
  CANVAS->clearClipRect();

  // Indicateur de page (2 pilules verticales a droite)
  int px = x + w - 5;
  CANVAS->fillRoundRect(px, y + 48, 2, _section == 0 ? 12 : 5, 1,
                        _section == 0 ? t.primary : t.outlineVariant);
  CANVAS->fillRoundRect(px, y + 63, 2, _section == 1 ? 12 : 5, 1,
                        _section == 1 ? t.primary : t.outlineVariant);
}
