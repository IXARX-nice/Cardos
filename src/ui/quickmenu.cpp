#include "ui/quickmenu.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/audio.h"
#include "core/storage.h"
#include <WiFi.h>
#include <stdio.h>

// =============================================================================
// QuickMenu G0 style Android Quick Settings :
// - En-tete compact (CTRL G0 + BAT / RAM)
// - 2 barres compactes reglables (< >) : Luminosite et Volume
// - Grille 5x2 de tuiles arrondies avec icone vectorielle + petit nom dessous
// - Zero allocation heap dans draw(), navigation instantanee sans latence
// =============================================================================

static constexpr int TILE_COLS = 5;
static constexpr int TILE_ROWS = 2;
static constexpr int TILE_START = 2;
static constexpr int TOTAL_ITEMS = 12; // 0=Bright, 1=Vol, 2..11=tuiles

static const char* TILE_LABELS[10] = {
  "Wi-Fi", "BT", "Son", "Torche", "Verrou",
  "Capture", "Accueil", "Veille", "Reboot", "Dim"
};

void QuickMenu::open() {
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

void QuickMenu::snapClosed() {
  active = false;
  _slide.snapClosed();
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
  _slide.update(dt);
}

static bool isTileOn(int tileIdx) {
  switch (tileIdx) {
    case 0: return SYS.s.wifiOn || (WiFi.status() == WL_CONNECTED);
    case 1: return SYS.s.btOn;
    case 2: return !SYS.s.silent; // "Son" actif quand non-muet
    case 3: return SYS.s.torch;
    case 4: return SYS.s.kbdLock;
    case 5: return STO.sdOk;
    case 9: return SYS.s.dimTimeoutSec > 0;
    default: return false;
  }
}

static uint8_t nextDimValue(uint8_t cur) {
  if (cur == 0) return 10;
  if (cur <= 10) return 15;
  if (cur <= 15) return 20;
  if (cur <= 20) return 25;
  if (cur <= 25) return 30;
  return 0;
}

static void drawTileIcon(int idx, int cx, int cy, uint32_t col) {
  switch (idx) {
    case 0: // Wi-Fi
      CANVAS->fillCircle(cx, cy + 5, 1, col);
      CANVAS->drawArc(cx, cy + 5, 3, 4, 225.f, 315.f, col);
      CANVAS->drawArc(cx, cy + 5, 6, 7, 225.f, 315.f, col);
      break;
    case 1: // Bluetooth (rune)
      CANVAS->drawFastVLine(cx, cy - 5, 11, col);
      CANVAS->drawLine(cx, cy - 5, cx + 4, cy - 2, col);
      CANVAS->drawLine(cx + 4, cy - 2, cx - 3, cy + 3, col);
      CANVAS->drawLine(cx, cy + 5, cx + 4, cy + 2, col);
      CANVAS->drawLine(cx + 4, cy + 2, cx - 3, cy - 3, col);
      break;
    case 2: // Son / Muet
      CANVAS->fillRect(cx - 5, cy - 2, 3, 5, col);
      CANVAS->fillTriangle(cx - 2, cy - 2, cx - 2, cy + 3, cx + 2, cy - 5, col);
      CANVAS->fillTriangle(cx - 2, cy + 2, cx + 2, cy - 5, cx + 2, cy + 5, col);
      if (!SYS.s.silent) {
        CANVAS->drawArc(cx + 2, cy, 3, 4, 310.f, 410.f, col);
      } else {
        CANVAS->drawLine(cx + 4, cy - 3, cx + 8, cy + 3, col);
        CANVAS->drawLine(cx + 8, cy - 3, cx + 4, cy + 3, col);
      }
      break;
    case 3: // Torche (ampoule/soleil)
      CANVAS->fillCircle(cx, cy - 1, 3, col);
      CANVAS->drawFastVLine(cx, cy - 7, 2, col);
      CANVAS->drawFastVLine(cx, cy + 4, 2, col);
      CANVAS->drawFastHLine(cx - 6, cy - 1, 2, col);
      CANVAS->drawFastHLine(cx + 5, cy - 1, 2, col);
      CANVAS->drawLine(cx - 4, cy - 5, cx - 3, cy - 4, col);
      CANVAS->drawLine(cx + 4, cy - 5, cx + 3, cy - 4, col);
      break;
    case 4: // Verrou (cadenas)
      CANVAS->drawArc(cx, cy - 2, 2, 3, 180.f, 360.f, col);
      CANVAS->fillRoundRect(cx - 4, cy - 1, 9, 7, 2, col);
      break;
    case 5: // Capture (appareil photo)
      CANVAS->drawRoundRect(cx - 6, cy - 3, 13, 9, 2, col);
      CANVAS->fillRect(cx - 2, cy - 5, 5, 2, col);
      CANVAS->drawCircle(cx, cy + 1, 2, col);
      break;
    case 6: // Accueil (maison)
      CANVAS->drawLine(cx, cy - 5, cx - 6, cy, col);
      CANVAS->drawLine(cx, cy - 5, cx + 6, cy, col);
      CANVAS->drawRect(cx - 4, cy, 9, 6, col);
      CANVAS->fillRect(cx - 1, cy + 2, 3, 4, col);
      break;
    case 7: // Veille (lune)
      CANVAS->fillCircle(cx - 1, cy, 5, col);
      CANVAS->fillCircle(cx + 2, cy - 2, 4,
                         isTileOn(7) ? th().primary : th().surfaceContainerHighest);
      break;
    case 8: // Reboot (fleche circulaire)
      CANVAS->drawArc(cx, cy, 4, 5, 45.f, 315.f, col);
      CANVAS->fillTriangle(cx + 2, cy - 6, cx + 6, cy - 3, cx + 1, cy - 2, col);
      break;
    case 9: // Dim (auto-extinction ecran)
      CANVAS->drawCircle(cx, cy, 5, col);
      CANVAS->fillCircle(cx, cy, 2, col);
      break;
    default: break;
  }
}

QuickAction QuickMenu::update(const InputState& in) {
  tickAnim(in.dt);
  if (!active) return QuickAction::None;

  // Navigation 2D intuitive : ligne 0 = slider lum (0) / vol (1), lignes 1-2 = grille 5x2
  if (in.pDown) {
    if (_sel == 0) _sel = TILE_START + 1;
    else if (_sel == 1) _sel = TILE_START + 3;
    else if (_sel >= TILE_START && _sel < TILE_START + TILE_COLS) _sel += TILE_COLS;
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
      int v = max(10, (int)SYS.s.brightness - 16);
      SYS.setBrightness((uint8_t)v);
      AudioFX::navTick();
    } else if (_sel == 1) {
      int v = max(0, (int)SYS.s.volume - 16);
      SYS.setVolume((uint8_t)v);
      AudioFX::navTick();
    } else if (_sel > TILE_START) {
      _sel--;
      AudioFX::navTick();
    }
  }
  if (in.pRight) {
    if (_sel == 0) {
      int v = min(255, (int)SYS.s.brightness + 16);
      SYS.setBrightness((uint8_t)v);
      AudioFX::navTick();
    } else if (_sel == 1) {
      int v = min(255, (int)SYS.s.volume + 16);
      SYS.setVolume((uint8_t)v);
      AudioFX::navTick();
    } else if (_sel < TOTAL_ITEMS - 1) {
      _sel++;
      AudioFX::navTick();
    }
  }
  if (in.pTab) {
    _sel = (_sel < TILE_START) ? TILE_START : 0;
    AudioFX::tabSwitch();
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
          SYS.setWifi(!SYS.s.wifiOn);
          toast(SYS.s.wifiOn ? "Wi-Fi active" : "Wi-Fi desactive", 1200);
          AudioFX::ok();
          break;
        case 1:
          SYS.setBt(!SYS.s.btOn);
          toast(SYS.s.btOn ? "Bluetooth ON" : "Bluetooth OFF", 1200);
          AudioFX::ok();
          break;
        case 2:
          SYS.setSilent(!SYS.s.silent);
          toast(SYS.s.silent ? "Mode silencieux" : "Son active", 1200);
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
          toast(SYS.s.kbdLock ? "Clavier verrouille" : "Clavier libre", 1200);
          AudioFX::ok();
          break;
        case 5:
          AudioFX::ok();
          snapClosed(); // ferme AVANT le rendu de capture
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

  if (in.pEsc) {
    close();
    AudioFX::back();
  }
  return QuickAction::None;
}

void QuickMenu::draw() {
  if (!_slide.isVisible()) return;
  const Theme& t = th();
  float e = _slide.eased();
  int w = scrW() - 10, h = 118;
  int x = 5;
  int yRest = 8;
  int y = (int)(-h + e * (float)(yRest + h));

  // Sheet Android Quick Settings (elevation tonale + bordure nette)
  CANVAS->fillRoundRect(x, y, w, h, Shape::SHEET, t.surfaceContainerLow);
  CANVAS->drawRoundRect(x, y, w, h, Shape::SHEET, t.primary);
  CANVAS->fillRoundRect(x + (w - 30) / 2, y + 3, 30, 2, 1, t.primary);

  // Header compact
  CANVAS->setFont(&fonts::Font2);
  CANVAS->setTextDatum(top_left);
  CANVAS->setTextColor(t.primary);
  CANVAS->drawString("G0", x + 8, y + 7);
  CANVAS->setTextColor(t.text);
  CANVAS->drawString("Rapide", x + 26, y + 7);

  int lvl = SYS.batteryLevel();
  if (lvl < 0) lvl = 0;
  char info[48];
  snprintf(info, sizeof(info), "BAT %d%%  RAM %uK", lvl, (unsigned)(ESP.getFreeHeap() / 1024));
  CANVAS->setTextColor(t.sub);
  CANVAS->setTextDatum(top_right);
  CANVAS->drawString(info, x + w - 8, y + 7);
  CANVAS->setTextDatum(top_left);

  // Ligne 0 : deux barres pilules Luminosite / Volume cote a cote
  int slY = y + 21;
  int slGap = 5;
  int slW = (w - 16 - slGap) / 2;
  int slH = 18;
  for (int i = 0; i < 2; i++) {
    int sx = x + 8 + i * (slW + slGap);
    bool sel = (_sel == i);
    float frac = (i == 0) ? (SYS.s.brightness / 255.f) : (SYS.s.volume / 255.f);
    CANVAS->fillRoundRect(sx, slY, slW, slH, 9, t.surfaceContainerHighest);
    int fw = (int)((slW - 4) * frac);
    if (fw < 8 && frac > 0.f) fw = 8;
    if (fw > 0) CANVAS->fillRoundRect(sx + 2, slY + 2, fw, slH - 4, 7, t.primaryContainer);
    CANVAS->drawRoundRect(sx, slY, slW, slH, 9, sel ? t.primary : t.outlineVariant);
    char lb[20];
    snprintf(lb, sizeof(lb), i == 0 ? "LUM %d%%" : "VOL %d%%",
             (int)((i == 0 ? SYS.s.brightness : SYS.s.volume) * 100 / 255));
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(sel ? t.primary : t.text);
    CANVAS->setTextDatum(middle_center);
    CANVAS->drawString(lb, sx + slW / 2, slY + slH / 2 + 1);
  }
  CANVAS->setTextDatum(top_left);

  // Grille 5x2 de tuiles Android (icone dans case arrondie + petit label dessous)
  int gridY = slY + slH + 6;
  int gapX = 4, gapY = 4;
  int tileW = (w - 16 - gapX * (TILE_COLS - 1)) / TILE_COLS;
  int tileH = 31; // case 20px + label 11px
  int boxH = 21;
  char dimLbl[8];

  for (int r = 0; r < TILE_ROWS; r++) {
    for (int c = 0; c < TILE_COLS; c++) {
      int ti = r * TILE_COLS + c;
      int itemIdx = TILE_START + ti;
      int tx = x + 8 + c * (tileW + gapX);
      int ty = gridY + r * (tileH + gapY);
      bool sel = (_sel == itemIdx);
      bool on = isTileOn(ti);

      uint32_t boxBg = on ? t.primary : t.surfaceContainerHighest;
      if (ti == 8) boxBg = sel ? t.danger : t.surfaceContainerHighest; // Reboot
      uint32_t fg = on ? t.onPrimary : (sel ? t.primary : t.text);
      if (ti == 8 && sel) fg = t.surfaceContainerLowest;
      uint32_t border = sel ? t.primary : (on ? t.primary : t.outlineVariant);

      CANVAS->fillRoundRect(tx, ty, tileW, boxH, 7, boxBg);
      CANVAS->drawRoundRect(tx, ty, tileW, boxH, 7, border);
      if (sel) CANVAS->drawRoundRect(tx - 1, ty - 1, tileW + 2, boxH + 2, 8, t.primary);

      // Dessin icone vectorielle centree
      int icx = tx + tileW / 2;
      int icy = ty + boxH / 2;
      // Pour la lune (Veille), le cercle decoupe doit utiliser le bon fond
      if (ti == 7) {
        CANVAS->fillCircle(icx - 1, icy, 5, fg);
        CANVAS->fillCircle(icx + 2, icy - 2, 4, boxBg);
      } else {
        drawTileIcon(ti, icx, icy, fg);
      }

      // Petit libelle dessous
      const char* lbl = TILE_LABELS[ti];
      if (ti == 9) {
        if (SYS.s.dimTimeoutSec == 0) snprintf(dimLbl, sizeof(dimLbl), "Dim:0");
        else snprintf(dimLbl, sizeof(dimLbl), "D:%us", (unsigned)SYS.s.dimTimeoutSec);
        lbl = dimLbl;
      } else if (ti == 2 && SYS.s.silent) {
        lbl = "Muet";
      }
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(sel ? t.primary : (on ? t.text : t.sub));
      CANVAS->setTextDatum(top_center);
      CANVAS->drawString(lbl, tx + tileW / 2, ty + boxH + 1);
    }
  }
  CANVAS->setTextDatum(top_left);
}
