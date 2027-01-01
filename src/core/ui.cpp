#include "core/ui.h"
#include "core/i18n.h"
#include "core/system.h"
#include "core/wifi_mgr.h"
#include "core/ota_mgr.h"
#include "core/storage.h"
#include "core/theme.h"
#include "core/input.h"
#include <WiFi.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

M5Canvas* CANVAS = nullptr;
static bool _uiReady = false;
static SpringFloat _listPillY;
static int _lastListId = -1;

bool uiInit() {
  if (_uiReady) return true;
  auto& d = M5Cardputer.Display;
  if (d.height() > d.width()) d.setRotation(1);
  CANVAS = new M5Canvas(&d);
  CANVAS->setColorDepth(16);
  if (!CANVAS->createSprite(d.width(), d.height())) return false;
  d.setBrightness(SYS.s.brightness);
  _listPillY.stiffness = 340.f;
  _listPillY.damping = 30.f;
  _uiReady = true;
  return true;
}

const Theme& th() { return SYS.theme(); }
void clearBg() { CANVAS->fillScreen(th().surfaceContainerLowest); }

void resetListCursorAnim() { _lastListId = -1; }

void truncateText(const char* src, int maxPx, char* out, size_t outCap) {
  if (!out || outCap == 0) return;
  out[0] = '\0';
  if (!src || !CANVAS || maxPx <= 4) return;
  size_t len = strlen(src);
  if (len >= outCap) len = outCap - 1;
  memcpy(out, src, len);
  out[len] = '\0';
  if (CANVAS->textWidth(out) <= maxPx) return;
  if (len <= 2 || outCap < 4) return;
  while (len > 1) {
    len--;
    if (len + 2 >= outCap) continue;
    out[len] = '.';
    out[len + 1] = '.';
    out[len + 2] = '\0';
    if (CANVAS->textWidth(out) <= maxPx) return;
  }
  out[0] = '.';
  out[1] = '\0';
}

// ---------- Status bar (Bruce telemetry + Material You, zero heap alloc) ----------
static int drawBatteryRight(int rightX, int y) {
  const Theme& t = th();
  int lvl = SYS.batteryLevel();
  bool chg = SYS.charging();
  if (lvl < 0) lvl = 50;
  if (lvl > 100) lvl = 100;

  int bx = rightX - 20;
  uint32_t frameCol = chg ? t.ok : (lvl <= 15 ? t.danger : t.outline);
  CANVAS->drawRoundRect(bx, y, 18, 9, 2, frameCol);
  CANVAS->fillRect(bx + 18, y + 3, 2, 3, frameCol);
  uint32_t fillCol = chg ? t.ok : (lvl <= 15 ? t.danger : (lvl <= 30 ? t.amber : t.primary));
  int w = (14 * lvl) / 100;
  if (w > 0) CANVAS->fillRoundRect(bx + 2, y + 2, w, 5, 1, fillCol);

  char pct[8];
  snprintf(pct, sizeof(pct), chg ? "%d+" : "%d%%", lvl);
  CANVAS->setFont(&fonts::Font2);
  CANVAS->setTextColor(chg ? t.ok : t.text);
  CANVAS->setTextDatum(middle_right);
  CANVAS->drawString(pct, bx - 3, y + 5);
  int pw = CANVAS->textWidth(pct);
  CANVAS->setTextDatum(top_left);
  return bx - 6 - pw;
}

void drawStatusBar(const String& title) { drawStatusBar(title.c_str()); }

void drawStatusBar(const char* title) {
  const Theme& t = th();
  int w = scrW();
  // Fond surfaceContainerLow + separateur net 1px (esprit Bruce)
  CANVAS->fillRect(0, 0, w, STATUS_H, t.surfaceContainerLowest);
  CANVAS->fillRoundRect(3, 2, w - 6, STATUS_H - 3, 8, t.surfaceContainerLow);
  CANVAS->drawFastHLine(0, STATUS_H - 1, w, t.outlineVariant);
  // Ligne d'accent fine en haut (signature Material/Bruce)
  CANVAS->fillRect(0, 0, 3, STATUS_H - 1, t.primary);

  // Heure a gauche (buffer pile, zero alloc)
  CANVAS->setFont(&fonts::Font2);
  CANVAS->setTextDatum(middle_left);
  char clockBuf[8] = "--:--";
  struct tm tmv;
  if (getLocalTime(&tmv, 0) && tmv.tm_year >= 120) {
    snprintf(clockBuf, sizeof(clockBuf), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
  }
  CANVAS->setTextColor(t.text);
  CANVAS->drawString(clockBuf, 6, STATUS_H / 2);

  // Telemetrie a droite (calcul dynamique pour ZERO chevauchement)
  int rx = drawBatteryRight(w - 5, 5);

  if (STO.sdOk) {
    CANVAS->fillRoundRect(rx - 9, 5, 8, 9, 2, t.surfaceContainerHigh);
    CANVAS->drawRoundRect(rx - 9, 5, 8, 9, 2, t.ok);
    CANVAS->fillRect(rx - 7, 7, 4, 2, t.ok);
    rx -= 12;
  }
  if (SYS.s.btOn) {
    CANVAS->setTextColor(t.secondary);
    CANVAS->setTextDatum(middle_right);
    CANVAS->drawString("B", rx, STATUS_H / 2);
    rx -= 10;
  }
  bool wifiConn = WIFI_MGR.isConnected();
  if (WIFI_MGR.isEnabled() || wifiConn) {
    uint32_t wc = wifiConn ? t.ok : t.sub;
    CANVAS->fillCircle(rx - 4, 13, 1, wc);
    CANVAS->drawArc(rx - 4, 13, 3, 4, 225.f, 315.f, wc);
    CANVAS->drawArc(rx - 4, 13, 6, 7, 225.f, 315.f, wifiConn ? wc : t.outlineVariant);
    rx -= 12;
  }
  if (SYS.s.dnd) {
    drawBadge(rx - 22, 4, "DND", t.tertiary, contrastOn(t.tertiary));
    rx -= 24;
  } else if (SYS.s.silent) {
    CANVAS->setTextColor(t.amber);
    CANVAS->setTextDatum(middle_right);
    CANVAS->drawString("M", rx, STATUS_H / 2);
    rx -= 10;
  }
  if (SYS.s.powerProfile == 0 && rx > 92) {
    drawBadge(rx - 22, 4, "ECO", t.ok, contrastOn(t.ok));
    rx -= 24;
  }
  if (OTA_MGR.hasUpdate() && rx > 92) {
    drawBadge(rx - 22, 4, "OTA", t.amber, contrastOn(t.amber));
    rx -= 24;
  }
  if (SYS.s.kbdLock) {
    drawBadge(rx - 22, 4, "LCK", t.danger, t.surfaceContainerLowest);
    rx -= 25;
  }
  if (SYS.hasActiveTimer()) {
    char tmr[12];
    if (SYS.timerBadgeStr(tmr, sizeof(tmr))) {
      CANVAS->setFont(&fonts::Font2);
      int tw = CANVAS->textWidth(tmr) + 8;
      if (rx - tw > 60) {
        drawBadge(rx - tw, 4, tmr, SYS.timers.timerDone ? t.danger : t.primaryContainer,
                  SYS.timers.timerDone ? t.surfaceContainerLowest : t.onPrimaryContainer);
        rx -= tw + 3;
      }
    }
  }

  // Titre decale dynamiquement (+12 px apres la largeur reelle de l'heure)
  CANVAS->setFont(&fonts::Font2);
  int clockW = CANVAS->textWidth(clockBuf);
  int titleX = 6 + clockW + 12;
  if (titleX < rx - 24) {
    CANVAS->fillCircle(titleX - 5, STATUS_H / 2, 1, t.primary);
  }
  int maxTitleW = rx - titleX - 4;
  if (maxTitleW > 18 && title) {
    char tbuf[32];
    truncateText(title, maxTitleW, tbuf, sizeof(tbuf));
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextDatum(middle_left);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(tbuf, titleX, STATUS_H / 2);
  }
  CANVAS->setTextDatum(top_left);
}

// ---------- Toast retractable (zero heap alloc dans drawToast) ----------
static char _toastBuf[64] = {0};
static uint32_t _toastUntil = 0;
static uint32_t _toastStart = 0;

void toast(const char* msg, uint32_t ms) {
  if (!msg) return;
  strncpy(_toastBuf, msg, sizeof(_toastBuf) - 1);
  _toastBuf[sizeof(_toastBuf) - 1] = '\0';
  _toastStart = millis();
  _toastUntil = _toastStart + ms;
}
void toast(const String& msg, uint32_t ms) { toast(msg.c_str(), ms); }

void drawToast(float /*dt*/) {
  if (_toastBuf[0] == '\0') return;
  uint32_t now = millis();
  constexpr uint32_t IN_MS = 180;
  constexpr uint32_t OUT_MS = 200;
  if (now > _toastUntil + OUT_MS) {
    _toastBuf[0] = '\0';
    return;
  }

  float a = 1.f;
  if (now < _toastStart + IN_MS) {
    a = easeOutBack((float)(now - _toastStart) / (float)IN_MS);
  } else if (now > _toastUntil) {
    float outT = (float)(now - _toastUntil) / (float)OUT_MS;
    a = 1.f - easeOutCubic(outT);
  }

  const Theme& t = th();
  CANVAS->setFont(&fonts::Font2);
  char shown[56];
  truncateText(_toastBuf, scrW() - 36, shown, sizeof(shown));
  int tw = CANVAS->textWidth(shown);
  int w = tw + 24;
  int h = 19;
  int x = (scrW() - w) / 2;
  int yRest = scrH() - h - 5;
  int y = (int)(scrH() + 4 - a * (float)(scrH() + 4 - yRest));

  CANVAS->fillRoundRect(x, y, w, h, h / 2, t.surfaceContainerHighest);
  CANVAS->drawRoundRect(x, y, w, h, h / 2, t.primary);
  CANVAS->fillCircle(x + 9, y + h / 2, 2, t.primary);
  CANVAS->setTextColor(t.text);
  CANVAS->setTextDatum(middle_left);
  CANVAS->drawString(shown, x + 15, y + h / 2 + 1);
  CANVAS->setTextDatum(top_left);
}

// ---------- Widgets Material You + Bruce ----------
void card(int x, int y, int w, int h, uint32_t color, int r) {
  CANVAS->fillRoundRect(x, y, w, h, r, color);
}
void cardOutlined(int x, int y, int w, int h, uint32_t fill, uint32_t border, int r) {
  CANVAS->fillRoundRect(x, y, w, h, r, fill);
  CANVAS->drawRoundRect(x, y, w, h, r, border);
}

void chip(int x, int y, int w, int h, const String& label, bool active) {
  chip(x, y, w, h, label.c_str(), active);
}
void chip(int x, int y, int w, int h, const char* label, bool active) {
  const Theme& t = th();
  int r = h / 2;
  if (active) {
    CANVAS->fillRoundRect(x, y, w, h, r, t.primary);
  } else {
    CANVAS->fillRoundRect(x, y, w, h, r, t.surfaceContainer);
    CANVAS->drawRoundRect(x, y, w, h, r, t.outlineVariant);
  }
  CANVAS->setFont(&fonts::Font2);
  char buf[24];
  truncateText(label, w - 6, buf, sizeof(buf));
  CANVAS->setTextColor(active ? t.onPrimary : t.sub);
  CANVAS->setTextDatum(middle_center);
  CANVAS->drawString(buf, x + w / 2, y + h / 2 + 1);
  CANVAS->setTextDatum(top_left);
}

void drawBadge(int x, int y, const char* label, uint32_t bg, uint32_t fg) {
  if (!label || !CANVAS) return;
  CANVAS->setFont(&fonts::Font2);
  int tw = CANVAS->textWidth(label);
  int w = tw + 6;
  int h = 11;
  CANVAS->fillRoundRect(x, y, w, h, 3, bg);
  CANVAS->setTextColor(fg);
  CANVAS->setTextDatum(middle_center);
  CANVAS->drawString(label, x + w / 2, y + h / 2 + 1);
  CANVAS->setTextDatum(top_left);
}

void drawScrollbar(int x, int y, int h, int total, int visible, int offset, uint32_t col) {
  if (total <= visible || visible <= 0 || h < 8) return;
  const Theme& t = th();
  CANVAS->fillRoundRect(x, y, 2, h, 1, t.surfaceContainerHighest);
  int thumbH = max(8, (h * visible) / total);
  int maxOff = total - visible;
  int thumbY = y + (maxOff > 0 ? ((h - thumbH) * offset) / maxOff : 0);
  CANVAS->fillRoundRect(x, thumbY, 2, thumbH, 1, col);
}

bool progressBar(int x, int y, int w, int h, float frac, uint32_t color) {
  const Theme& t = th();
  if (frac < 0.f) frac = 0.f;
  if (frac > 1.f) frac = 1.f;
  int r = max(1, h / 2);
  CANVAS->fillRoundRect(x, y, w, h, r, t.surfaceContainerHighest);
  if (frac > 0.f) {
    int fw = max(r * 2, (int)(w * frac));
    if (fw > w) fw = w;
    CANVAS->fillRoundRect(x, y, fw, h, r, color);
  }
  return frac >= 1.f;
}

void togglePill(int x, int y, bool on) {
  const Theme& t = th();
  CANVAS->fillRoundRect(x, y, 24, 12, 6, on ? t.primary : t.surfaceContainerHighest);
  if (!on) CANVAS->drawRoundRect(x, y, 24, 12, 6, t.outline);
  int cx = x + (on ? 18 : 6);
  CANVAS->fillCircle(cx, y + 6, on ? 4 : 3, on ? t.onPrimary : t.sub);
}

void sliderRow(int x, int y, int w, float frac, const String& label, const String& value) {
  sliderRow(x, y, w, frac, label.c_str(), value.c_str());
}
void sliderRow(int x, int y, int w, float frac, const char* label, const char* value) {
  const Theme& t = th();
  CANVAS->setFont(&fonts::Font2);
  CANVAS->setTextColor(t.text);
  CANVAS->setTextDatum(top_left);
  CANVAS->drawString(label, x, y);
  CANVAS->setTextDatum(top_right);
  CANVAS->setTextColor(t.primary);
  CANVAS->drawString(value, x + w, y);
  CANVAS->setTextDatum(top_left);
  progressBar(x, y + 12, w, 6, frac, t.primary);
}

void drawTabBar(const char* const* labels, int count, int active, int y) {
  if (!labels || count <= 0) return;
  int usableW = scrW() - 12;
  int gap = 3;
  int cw = (usableW - gap * (count - 1)) / count;
  for (int i = 0; i < count; i++) {
    chip(6 + i * (cw + gap), y, cw, 15, labels[i], i == active);
  }
  CANVAS->drawFastHLine(4, y + 17, scrW() - 8, th().outlineVariant);
}

static int drawMenuListImpl(int x, int y, int w, int itemH, int count,
                            const char* (*getItem)(void*, int), void* ctx,
                            int sel, int scroll, uint32_t selColor, int bottomPad) {
  const Theme& t = th();
  int availH = scrH() - y - bottomPad;
  int rows = (itemH > 0) ? (availH / itemH) : 1;
  if (rows < 1) rows = 1;

  if (count <= 0) return 0;
  if (sel < 0) sel = 0;
  if (sel >= count) sel = count - 1;
  int maxScroll = max(0, count - rows);
  if (scroll < 0) scroll = 0;
  if (scroll > maxScroll) scroll = maxScroll;
  if (sel < scroll) scroll = sel;
  if (sel >= scroll + rows) scroll = sel - rows + 1;

  bool needBar = count > rows;
  int innerW = needBar ? (w - 5) : w;

  // Glissement fluide du curseur/pill de selection (zero alloc)
  int listId = (x << 16) ^ (y << 8) ^ itemH;
  float targetY = (float)(y + (sel - scroll) * itemH);
  if (_lastListId != listId || fabsf(_listPillY.value - targetY) > itemH * 4) {
    _listPillY.snap(targetY);
    _lastListId = listId;
  } else {
    _listPillY.snap(targetY);
  }

  CANVAS->setClipRect(x, y, w, rows * itemH + 1);
  // Fond pill anime
  int py = (int)(_listPillY.value + 0.5f);
  CANVAS->fillRoundRect(x, py + 1, innerW, itemH - 2, Shape::INNER, selColor);
  CANVAS->drawRoundRect(x, py + 1, innerW, itemH - 2, Shape::INNER,
                        mixColor(t.primary, selColor, 0.45f));
  CANVAS->fillRoundRect(x + 1, py + 3, 2, max(4, itemH - 6), 1, t.primary);

  CANVAS->setFont(&fonts::Font2);
  char buf[64];
  for (int i = 0; i < rows && (scroll + i) < count; i++) {
    int idx = scroll + i;
    int yy = y + i * itemH;
    bool isSel = (idx == sel);
    truncateText(getItem(ctx, idx), innerW - 14, buf, sizeof(buf));
    CANVAS->setTextColor(isSel ? t.onPrimaryContainer : t.text);
    CANVAS->setTextDatum(middle_left);
    CANVAS->drawString(buf, x + 7, yy + itemH / 2 + 1);
  }
  CANVAS->setTextDatum(top_left);
  CANVAS->clearClipRect();

  if (needBar) {
    drawScrollbar(x + w - 2, y + 1, rows * itemH - 2, count, rows, scroll, t.primary);
  }
  return scroll;
}

static const char* vecItemGetter(void* ctx, int idx) {
  auto* v = (const std::vector<String>*)ctx;
  return (*v)[idx].c_str();
}
static const char* rawItemGetter(void* ctx, int idx) {
  auto* arr = (const char* const*)ctx;
  return arr[idx];
}

int drawMenuList(int x, int y, int w, int itemH, const std::vector<String>& items,
                 int sel, int scroll, uint32_t selColor, int bottomPad) {
  return drawMenuListImpl(x, y, w, itemH, (int)items.size(), vecItemGetter,
                          (void*)&items, sel, scroll, selColor, bottomPad);
}

int drawMenuListRaw(int x, int y, int w, int itemH, const char* const* items, int count,
                    int sel, int scroll, uint32_t selColor, int bottomPad) {
  return drawMenuListImpl(x, y, w, itemH, count, rawItemGetter,
                          (void*)items, sel, scroll, selColor, bottomPad);
}

// ---------- TextPrompt (sheet Material You anime) ----------
void TextPrompt::open(const String& t, const String& initial, bool pw, int max) {
  active = true;
  cancelled = false;
  title = t;
  value = initial;
  password = pw;
  maxLen = max;
  anim.snapClosed();
  anim.open();
  resetInputEdges();
}

bool TextPrompt::update(const InputState& in) {
  if (!active) return false;
  anim.update(in.dt);
  if (in.pEsc) {
    active = false;
    cancelled = true;
    anim.snapClosed();
    resetInputEdges();
    return true;
  }
  if (in.pEnter) {
    active = false;
    cancelled = false;
    anim.snapClosed();
    resetInputEdges();
    return true;
  }
  if (in.pBackspace && value.length() > 0) value.remove(value.length() - 1);
  for (size_t i = 0; i < in.chars.length(); i++) {
    char c = in.chars[i];
    if (c >= 32 && c < 127 && (int)value.length() < maxLen) value += c;
  }
  return false;
}

void TextPrompt::draw() {
  if (!active) return;
  const Theme& t = th();
  int w = scrW() - 16, h = 72;
  int x = 8;
  float e = anim.eased();
  int y = scrH() - (int)(e * (float)(h + 8));

  // Assombrissement subtil par lignes horizontales (leger, sans alpha blend couteux)
  CANVAS->fillRect(0, CONTENT_Y, scrW(), scrH() - CONTENT_Y,
                   mixColor(t.surfaceContainerLowest, 0x000000, 0.55f));
  CANVAS->fillRoundRect(x, y, w, h, Shape::SHEET, t.surfaceContainerHighest);
  CANVAS->drawRoundRect(x, y, w, h, Shape::SHEET, t.primary);
  CANVAS->fillRect(x + 12, y, 28, 2, t.primary);

  char tbuf[40];
  CANVAS->setFont(&fonts::Font2);
  truncateText(title.c_str(), w - 20, tbuf, sizeof(tbuf));
  CANVAS->setTextColor(t.primary);
  CANVAS->setTextDatum(top_left);
  CANVAS->drawString(tbuf, x + 10, y + 7);

  // Zone de saisie type outlined field
  int fx = x + 9, fy = y + 22, fw = w - 18, fh = 26;
  CANVAS->fillRoundRect(fx, fy, fw, fh, Shape::CHIP, t.surfaceContainerLowest);
  CANVAS->drawRoundRect(fx, fy, fw, fh, Shape::CHIP, t.outline);

  char shown[56];
  size_t len = value.length();
  if (len > 48) len = 48;
  if (password) {
    memset(shown, '*', len);
    shown[len] = '\0';
  } else {
    memcpy(shown, value.c_str(), len);
    shown[len] = '\0';
  }
  const char* disp = shown;
  CANVAS->setFont(&fonts::FreeSans9pt7b);
  while (*disp && CANVAS->textWidth(disp) > fw - 16) disp++;
  CANVAS->setTextColor(t.text);
  CANVAS->setTextDatum(middle_left);
  CANVAS->drawString(disp, fx + 6, fy + fh / 2);
  int cw = CANVAS->textWidth(disp);
  if ((millis() / 480) % 2 == 0) {
    CANVAS->fillRect(fx + 7 + cw, fy + 5, 2, fh - 10, t.primary);
  }

  CANVAS->setFont(&fonts::Font2);
  CANVAS->setTextColor(t.sub);
  CANVAS->setTextDatum(top_left);
  drawBadge(x + 10, y + h - 16, "ENT", t.primaryContainer, t.onPrimaryContainer);
  CANVAS->drawString(tr(StrId::OK), x + 36, y + h - 15);
  drawBadge(x + 62, y + h - 16, "ESC", t.surfaceContainer, t.sub);
  CANVAS->drawString(tr(StrId::CANCEL), x + 89, y + h - 15);
  drawBadge(x + 146, y + h - 16, "DEL", t.surfaceContainer, t.sub);
  CANVAS->drawString(tr(StrId::DELETE_WORD), x + 173, y + h - 15);
  CANVAS->setTextDatum(top_left);
}

void TextPrompt::drawContent() { draw(); }

void drawFooterBar(const char* hint, uint32_t textColor) {
  const Theme& t = th();
  int w = scrW();
  int h = 12;
  int y = scrH() - h;
  CANVAS->fillRect(0, y, w, h, t.surfaceContainerLow);
  CANVAS->drawFastHLine(0, y, w, t.outlineVariant);
  if (hint && hint[0]) {
    CANVAS->setFont(&fonts::Font0);
    char buf[64];
    truncateText(hint, w - 10, buf, sizeof(buf));
    CANVAS->setTextColor(textColor ? textColor : t.sub);
    CANVAS->setTextDatum(middle_center);
    CANVAS->drawString(buf, w / 2, y + h / 2 + 1);
    CANVAS->setTextDatum(top_left);
  }
}
