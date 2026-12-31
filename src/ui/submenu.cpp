#include "ui/submenu.h"
#include "core/ui.h"
#include "core/audio.h"
#include "config.h"
#include <stdio.h>

void SubMenu::ensureAnimInit() {
  if (_animInit) return;
  _pillLeft.stiffness = 340.f;
  _pillLeft.damping = 30.f;
  _pillRight.stiffness = 340.f;
  _pillRight.damping = 30.f;
  _animInit = true;
}

void SubMenu::clampIndices() {
  if (_itemCount <= 0) {
    _sel = 0;
    _scroll = 0;
  } else {
    if (_sel < 0) _sel = 0;
    if (_sel >= _itemCount) _sel = _itemCount - 1;
  }
  if (_actionCount <= 0) {
    _actSel = 0;
    _actScroll = 0;
    if (_pane == 1) _pane = 0;
  } else {
    if (_actSel < 0) _actSel = 0;
    if (_actSel >= _actionCount) _actSel = _actionCount - 1;
  }
}

int SubMenu::visibleRows(int listH, int rowH) const {
  int r = (rowH > 0) ? (listH / rowH) : 1;
  return (r < 1) ? 1 : r;
}

void SubMenu::configure(const char* breadcrumb, const char* title,
                        const SubMenuItem* items, int itemCount,
                        const SubMenuItem* actions, int actionCount) {
  _breadcrumb = breadcrumb;
  _title = title ? title : "";
  _items = items;
  _itemCount = itemCount;
  _actions = actions;
  _actionCount = actionCount;
  clampIndices();
}

void SubMenu::setItems(const SubMenuItem* items, int itemCount) {
  _items = items;
  _itemCount = itemCount;
  clampIndices();
}

void SubMenu::setActions(const SubMenuItem* actions, int actionCount) {
  _actions = actions;
  _actionCount = actionCount;
  clampIndices();
}

void SubMenu::setSel(int i) {
  _sel = i;
  clampIndices();
}

void SubMenu::setPane(int p) {
  if (p == 1 && _actionCount > 0) _pane = 1;
  else _pane = 0;
}

void SubMenu::open(int initialSel) {
  ensureAnimInit();
  _open = true;
  _pane = 0;
  _sel = initialSel;
  _scroll = 0;
  _actSel = 0;
  _actScroll = 0;
  clampIndices();
  _slide.snapClosed();
  _slide.open();
  resetInputEdges();
  AudioFX::paneSwitch();
}

void SubMenu::close() {
  if (!_open && !_slide.isOpen()) return;
  _open = false;
  _slide.close();
  resetInputEdges();
  AudioFX::back();
}

SubMenuResult SubMenu::update(const InputState& in) {
  ensureAnimInit();
  SubMenuResult res;
  _slide.update(in.dt);
  _pillLeft.update(in.dt);
  _pillRight.update(in.dt);

  if (!_open) return res;
  clampIndices();

  const bool hasActions = (_actionCount > 0);
  const bool hasItemAdjust = (_itemCount > 0 && _items[_sel].kind == 2); // slider/enum

  // Fermeture / retour volet precedent
  if (in.pEsc) {
    if (_pane == 1 && _embedded) {
      _pane = 0;
      AudioFX::back();
      return res;
    }
    if (!_embedded) {
      close();
      res.event = SubMenuEvent::Closed;
      return res;
    }
    return res;
  }

  // Bascule explicite de volet : m / Opt / Tab (en overlay ou si actions presentes)
  if (in.pPaneSwitch || (in.pTab && !_embedded) || (in.pShiftTab && !_embedded)) {
    if (hasActions) {
      _pane = (_pane == 0) ? 1 : 0;
      AudioFX::paneSwitch();
    } else if (!_embedded && in.pPaneSwitch) {
      close();
      res.event = SubMenuEvent::Closed;
    }
    return res;
  }

  if (_pane == 0) {
    // Navigation verticale volet gauche
    if (in.pDown && _sel < _itemCount - 1) {
      _sel++;
      res.event = SubMenuEvent::SelectionChanged;
      res.itemIdx = _sel;
      AudioFX::navTick();
    } else if (in.pUp && _sel > 0) {
      _sel--;
      res.event = SubMenuEvent::SelectionChanged;
      res.itemIdx = _sel;
      AudioFX::navTick();
    }

    // Gauche / Droite : ajustement valeur ou passage au volet d'actions
    if (in.pLeft && _itemCount > 0) {
      if (hasItemAdjust || _items[_sel].value != nullptr) {
        res.event = SubMenuEvent::AdjustedLeft;
        res.itemIdx = _sel;
        AudioFX::navTick();
        return res;
      }
    }
    if (in.pRight && _itemCount > 0) {
      if (hasActions && !hasItemAdjust) {
        _pane = 1;
        AudioFX::paneSwitch();
        return res;
      }
      if (hasItemAdjust || _items[_sel].value != nullptr) {
        res.event = SubMenuEvent::AdjustedRight;
        res.itemIdx = _sel;
        AudioFX::navTick();
        return res;
      }
    }

    // Validation
    if ((in.pEnter || in.pSpace) && _itemCount > 0) {
      AudioFX::ok();
      res.event = SubMenuEvent::ItemActivated;
      res.itemIdx = _sel;
      return res;
    }
  } else {
    // Volet droit : actions contextuelles
    if (in.pLeft) {
      _pane = 0;
      AudioFX::paneSwitch();
      return res;
    }
    if (in.pDown && _actSel < _actionCount - 1) {
      _actSel++;
      AudioFX::navTick();
    } else if (in.pUp && _actSel > 0) {
      _actSel--;
      AudioFX::navTick();
    }
    if ((in.pEnter || in.pSpace) && _actionCount > 0) {
      AudioFX::ok();
      res.event = SubMenuEvent::ActionActivated;
      res.itemIdx = _sel;
      res.actionIdx = _actSel;
      return res;
    }
  }

  return res;
}

void SubMenu::draw() {
  if (!_embedded && !_slide.isVisible()) return;
  ensureAnimInit();
  clampIndices();

  const Theme& t = th();
  int sx = 0, sy = 0, sw = 0, sh = 0;

  if (_embedded) {
    sx = 4;
    sy = CONTENT_Y + 2;
    sw = scrW() - 8;
    sh = scrH() - sy - 3;
  } else {
    sw = scrW() - 12;
    sh = scrH() - CONTENT_Y - 8;
    float e = _slide.eased();
    sx = 6 + (int)((1.f - e) * (float)(scrW() + 10));
    sy = CONTENT_Y + 4;
    // Voile sombre tres discret sur la zone sous le drawer
    CANVAS->fillRect(0, CONTENT_Y, scrW(), scrH() - CONTENT_Y,
                     mixColor(t.surfaceContainerLowest, 0x000000, 0.5f * e));
  }

  // Enveloppe principale du SubMenu (surfaceContainerLow + bordure net 1px)
  CANVAS->fillRoundRect(sx, sy, sw, sh, Shape::SHEET, t.surfaceContainerLow);
  CANVAS->drawRoundRect(sx, sy, sw, sh, Shape::SHEET,
                        _embedded ? t.outlineVariant : t.primary);

  // Header compact : breadcrumb + titre + compteur + indicateur volet actif
  int hdrH = 17;
  CANVAS->fillRect(sx + 1, sy + 1, sw - 2, hdrH, t.surfaceContainer);
  CANVAS->drawFastHLine(sx + 1, sy + hdrH, sw - 2, t.outlineVariant);

  char hbuf[48];
  if (_breadcrumb && _breadcrumb[0]) {
    snprintf(hbuf, sizeof(hbuf), "%s > %s", _breadcrumb, _title);
  } else {
    snprintf(hbuf, sizeof(hbuf), "%s", _title);
  }
  CANVAS->setTextFont(&fonts::Font2);
  char truncHdr[48];
  truncateText(hbuf, sw - 74, truncHdr, sizeof(truncHdr));
  CANVAS->setTextColor(t.text);
  CANVAS->setTextDatum(middle_left);
  CANVAS->fillCircle(sx + 7, sy + hdrH / 2 + 1, 2, t.primary);
  CANVAS->drawString(truncHdr, sx + 12, sy + hdrH / 2 + 1);

  // Compteur d'items (ex. 3/12) + badge volet actif
  char cnt[16];
  if (_pane == 1 && _actionCount > 0) snprintf(cnt, sizeof(cnt), "A %d/%d", _actSel + 1, _actionCount);
  else if (_itemCount > 0) snprintf(cnt, sizeof(cnt), "%d/%d", _sel + 1, _itemCount);
  else snprintf(cnt, sizeof(cnt), "0/0");
  CANVAS->setTextColor(t.primary);
  CANVAS->setTextDatum(middle_right);
  CANVAS->drawString(cnt, sx + sw - 6, sy + hdrH / 2 + 1);
  CANVAS->setTextDatum(top_left);

  // Zone corps split-pane
  int bodyY = sy + hdrH + 3;
  int footH = 13;
  int bodyH = sh - hdrH - footH - 5;
  int leftW = _leftW;
  if (leftW > sw - 70) leftW = sw - 70;
  if (leftW < 84) leftW = 84;
  int rightX = sx + leftW + 4;
  int rightW = (sx + sw - 3) - rightX;

  // --- Volet GAUCHE : liste principale ---
  int lx = sx + 3;
  int lw = leftW - 2;
  CANVAS->fillRoundRect(lx, bodyY, lw, bodyH, Shape::CARD, t.surfaceContainerLowest);
  CANVAS->drawRoundRect(lx, bodyY, lw, bodyH, Shape::CARD,
                        (_pane == 0) ? t.primary : t.outlineVariant);

  int rowH = 14;
  int rows = visibleRows(bodyH - 4, rowH);
  if (_sel < _scroll) _scroll = _sel;
  if (_sel >= _scroll + rows) _scroll = _sel - rows + 1;
  int maxScroll = (_itemCount > rows) ? (_itemCount - rows) : 0;
  if (_scroll > maxScroll) _scroll = maxScroll;
  if (_scroll < 0) _scroll = 0;

  if (_itemCount > 0) {
    int barPad = (_itemCount > rows) ? 5 : 2;
    int innerW = lw - barPad - 4;
    float targetY = (float)(bodyY + 2 + (_sel - _scroll) * rowH);
    if (fabsf(_pillLeft.value - targetY) > rowH * 4) _pillLeft.snap(targetY);
    else _pillLeft.setTarget(targetY);

    CANVAS->setClipRect(lx + 1, bodyY + 1, lw - 2, bodyH - 2);
    int py = (int)(_pillLeft.value + 0.5f);
    uint32_t pCol = (_pane == 0) ? t.primaryContainer : t.surfaceContainerHigh;
    CANVAS->fillRoundRect(lx + 2, py, innerW, rowH - 1, Shape::INNER, pCol);
    if (_pane == 0) {
      CANVAS->fillRoundRect(lx + 2, py + 2, 2, rowH - 5, 1, t.primary);
    }

    CANVAS->setTextFont(&fonts::Font2);
    char ibuf[40];
    for (int i = 0; i < rows && (_scroll + i) < _itemCount; i++) {
      int idx = _scroll + i;
      int ry = bodyY + 2 + i * rowH;
      const SubMenuItem& it = _items[idx];
      bool isSel = (idx == _sel);
      uint32_t tc = isSel ? ((_pane == 0) ? t.onPrimaryContainer : t.text) : t.sub;
      int reserveR = (it.kind == 1) ? 20 : (it.value ? 30 : 8);
      truncateText(it.label, innerW - reserveR - 6, ibuf, sizeof(ibuf));
      CANVAS->setTextColor(tc);
      CANVAS->setTextDatum(middle_left);
      CANVAS->drawString(ibuf, lx + 7, ry + rowH / 2);

      // Indicateur compact a droite de la ligne
      if (it.kind == 1) {
        CANVAS->fillCircle(lx + innerW - 5, ry + rowH / 2, 3, it.flag ? t.ok : t.outlineVariant);
      } else if (it.kind == 3 && isSel) {
        CANVAS->setTextColor(t.primary);
        CANVAS->setTextDatum(middle_right);
        CANVAS->drawString(">", lx + innerW - 3, ry + rowH / 2);
      }
    }
    CANVAS->clearClipRect();
    if (_itemCount > rows) {
      drawScrollbar(lx + lw - 4, bodyY + 3, bodyH - 6, _itemCount, rows, _scroll,
                    (_pane == 0) ? t.primary : t.outline);
    }
  } else {
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(middle_center);
    CANVAS->drawString("(vide)", lx + lw / 2, bodyY + bodyH / 2);
  }

  // --- Volet DROIT : panneau contextuel / actions ---
  CANVAS->fillRoundRect(rightX, bodyY, rightW, bodyH, Shape::CARD, t.surfaceContainer);
  CANVAS->drawRoundRect(rightX, bodyY, rightW, bodyH, Shape::CARD,
                        (_pane == 1) ? t.primary : t.outlineVariant);

  if (_actionCount > 0) {
    // Liste d'actions contextuelles selectionnable
    int arH = 14;
    int aRows = visibleRows(bodyH - 4, arH);
    if (_actSel < _actScroll) _actScroll = _actSel;
    if (_actSel >= _actScroll + aRows) _actScroll = _actSel - aRows + 1;
    int aMax = (_actionCount > aRows) ? (_actionCount - aRows) : 0;
    if (_actScroll > aMax) _actScroll = aMax;

    int barPad = (_actionCount > aRows) ? 5 : 2;
    int aInnerW = rightW - barPad - 4;
    float aTargetY = (float)(bodyY + 2 + (_actSel - _actScroll) * arH);
    if (fabsf(_pillRight.value - aTargetY) > arH * 4) _pillRight.snap(aTargetY);
    else _pillRight.setTarget(aTargetY);

    CANVAS->setClipRect(rightX + 1, bodyY + 1, rightW - 2, bodyH - 2);
    if (_pane == 1) {
      int apy = (int)(_pillRight.value + 0.5f);
      CANVAS->fillRoundRect(rightX + 2, apy, aInnerW, arH - 1, Shape::INNER, t.primaryContainer);
      CANVAS->fillRoundRect(rightX + 2, apy + 2, 2, arH - 5, 1, t.primary);
    }

    CANVAS->setTextFont(&fonts::Font2);
    char abuf[32];
    for (int i = 0; i < aRows && (_actScroll + i) < _actionCount; i++) {
      int idx = _actScroll + i;
      int ry = bodyY + 2 + i * arH;
      const SubMenuItem& ac = _actions[idx];
      bool isSel = (_pane == 1 && idx == _actSel);
      uint32_t col = ac.accent ? ac.accent : (isSel ? t.onPrimaryContainer : t.text);
      int badgeW = (ac.shortcut && ac.shortcut[0]) ? 20 : 0;
      truncateText(ac.label, aInnerW - badgeW - 8, abuf, sizeof(abuf));
      CANVAS->setTextColor(col);
      CANVAS->setTextDatum(middle_left);
      CANVAS->drawString(abuf, rightX + 6, ry + arH / 2);
      if (badgeW) {
        drawBadge(rightX + aInnerW - badgeW, ry + 1, ac.shortcut,
                  isSel ? t.primary : t.surfaceContainerHighest,
                  isSel ? t.onPrimary : t.sub);
      }
    }
    CANVAS->clearClipRect();
    if (_actionCount > aRows) {
      drawScrollbar(rightX + rightW - 4, bodyY + 3, bodyH - 6, _actionCount, aRows, _actScroll,
                    (_pane == 1) ? t.primary : t.outline);
    }
  } else if (_itemCount > 0) {
    // Panneau de detail contextuel pour l'item selectionne
    const SubMenuItem& it = _items[_sel];
    uint32_t acc = it.accent ? it.accent : t.primary;
    CANVAS->setClipRect(rightX + 1, bodyY + 1, rightW - 2, bodyH - 2);
    CANVAS->setTextFont(&fonts::Font2);

    char tmp[40];
    truncateText(it.label, rightW - 10, tmp, sizeof(tmp));
    CANVAS->setTextColor(acc);
    CANVAS->setTextDatum(top_left);
    CANVAS->drawString(tmp, rightX + 5, bodyY + 5);

    if (it.value && it.value[0]) {
      truncateText(it.value, rightW - 10, tmp, sizeof(tmp));
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(tmp, rightX + 5, bodyY + 19);
    }

    if (it.kind == 1) {
      togglePill(rightX + 5, bodyY + 33, it.flag);
      CANVAS->setTextColor(it.flag ? t.ok : t.sub);
      CANVAS->drawString(it.flag ? "ACTIF" : "INACTIF", rightX + 34, bodyY + 34);
    } else if (it.kind == 2) {
      progressBar(rightX + 5, bodyY + 34, rightW - 12, 7, it.frac, acc);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("< / > ajuster", rightX + 5, bodyY + 45);
    }

    // Description tronquee sur 2 lignes maximum
    if (it.desc && it.desc[0]) {
      int dy = (it.kind == 1 || it.kind == 2) ? (bodyY + 56) : (bodyY + 35);
      const char* p = it.desc;
      for (int line = 0; line < 2 && *p && dy < bodyY + bodyH - 18; line++) {
        char lbuf[32];
        int maxC = max(8, (rightW - 10) / 6);
        if (maxC > (int)sizeof(lbuf) - 1) maxC = (int)sizeof(lbuf) - 1;
        int n = 0;
        while (p[n] && n < maxC && p[n] != '\n') n++;
        if (p[n] && p[n] != '\n' && line == 0) {
          int sp = n;
          while (sp > maxC / 2 && p[sp] != ' ') sp--;
          if (p[sp] == ' ') n = sp;
        }
        memcpy(lbuf, p, n);
        lbuf[n] = '\0';
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(lbuf, rightX + 5, dy);
        p += n;
        while (*p == ' ' || *p == '\n') p++;
        dy += 10;
      }
    }

    if (it.shortcut && it.shortcut[0]) {
      drawBadge(rightX + 5, bodyY + bodyH - 15, it.shortcut, t.primaryContainer, t.onPrimaryContainer);
    }
    CANVAS->clearClipRect();
  }

  // --- Footer compact avec badges de raccourci unifies ---
  int fy = sy + sh - footH;
  CANVAS->drawFastHLine(sx + 2, fy, sw - 4, t.outlineVariant);
  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextDatum(middle_left);
  int fx = sx + 5;
  drawBadge(fx, fy + 1, "ENT", t.primaryContainer, t.onPrimaryContainer);
  fx += 28;
  CANVAS->setTextColor(t.sub);
  CANVAS->drawString("OK", fx, fy + footH / 2 + 1);
  fx += 20;
  if (_actionCount > 0) {
    drawBadge(fx, fy + 1, "m", t.surfaceContainerHighest, t.primary);
    fx += 16;
    CANVAS->drawString("Volet", fx, fy + footH / 2 + 1);
    fx += 34;
  }
  drawBadge(fx, fy + 1, "ESC", t.surfaceContainerHighest, t.sub);
  fx += 28;
  CANVAS->drawString(_embedded ? "Ret." : "Fermer", fx, fy + footH / 2 + 1);
  CANVAS->setTextDatum(top_left);
}
