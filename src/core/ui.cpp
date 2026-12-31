#include "core/ui.h"
#include "core/system.h"
#include "core/storage.h"
#include "core/theme.h"
#include <WiFi.h>
#include <math.h>

M5Canvas* CANVAS = nullptr;
static bool _uiReady = false;

bool uiInit() {
  if (_uiReady) return true;
  auto& d = M5Cardputer.Display;
  // L'ADV affiche nativement 240x135 avec sa rotation par defaut ; on ne force
  // la rotation que si le panneau se presente en portrait.
  if (d.height() > d.width()) d.setRotation(1);
  CANVAS = new M5Canvas(&d);
  CANVAS->setColorDepth(16);
  if (!CANVAS->createSprite(d.width(), d.height())) return false;
  d.setBrightness(SYS.s.brightness);
  _uiReady = true;
  return true;
}

const Theme& th() { return SYS.theme(); }
void clearBg() { CANVAS->fillScreen(th().bg); }

// ---------- Status bar ----------
static void drawBatteryIcon(int x, int y) {
  const Theme& t = th();
  int lvl = SYS.batteryLevel();
  bool chg = SYS.charging();
  CANVAS->drawRoundRect(x, y, 20, 10, 3, t.sub);
  CANVAS->fillRoundRect(x + 20, y + 3, 2, 4, 1, t.sub);
  if (lvl < 0) lvl = 50;
  uint32_t col = chg ? t.ok : (lvl < 20 ? t.danger : t.text);
  int w = (int)(16 * lvl / 100.f);
  if (w > 0) CANVAS->fillRoundRect(x + 2, y + 2, w, 6, 2, col);
  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextColor(t.text);
  CANVAS->setTextDatum(middle_right);
  char b[6];
  snprintf(b, sizeof(b), "%d%%", lvl);
  CANVAS->drawString(b, x - 3, y + 5);
  CANVAS->setTextDatum(top_left);
}

void drawStatusBar(const String& title) {
  const Theme& t = th();
  CANVAS->fillRect(0, 0, scrW(), STATUS_H, t.bg);
  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextColor(t.text);
  CANVAS->setTextDatum(top_left);
  CANVAS->drawString(SYS.clockValid() ? SYS.timeStr() : String("--:--"), 5, 6);
  CANVAS->setTextColor(t.sub);
  CANVAS->drawString(title, 42, 6);
  int x = scrW() - 8;
  // Batterie a droite
  drawBatteryIcon(x - 22, 5);
  x -= 52;
  // SD ?
  if (STO.sdOk) {
    CANVAS->drawRoundRect(x - 6, 5, 8, 10, 2, t.ok);
    x -= 12;
  }
  // Bluetooth
  if (SYS.s.btOn) {
    CANVAS->setTextColor(t.accent);
    CANVAS->drawString("BT", x - 10, 6);
    x -= 18;
  }
  // Wi-Fi : arcs ou texte barree
  if (SYS.s.wifiOn || WiFi.status() == WL_CONNECTED) {
    CANVAS->setTextColor(WiFi.status() == WL_CONNECTED ? t.accent : t.sub);
    CANVAS->drawString("WiFi", x - 22, 6);
    x -= 28;
  }
  if (SYS.s.silent) {
    CANVAS->setTextColor(t.amber);
    CANVAS->drawString("SON OFF", x - 34, 6);
  }
  if (SYS.s.kbdLock) {
    CANVAS->setTextColor(t.danger);
    CANVAS->drawString("[LOCK]", 120, 6);
  }
  CANVAS->fillRect(0, STATUS_H - 1, scrW(), 1, t.surface);
}

// ---------- Toast ----------
static String _toastMsg;
static uint32_t _toastUntil = 0, _toastStart = 0;
void toast(const String& msg, uint32_t ms) {
  _toastMsg = msg;
  _toastStart = millis();
  _toastUntil = millis() + ms;
}
void drawToast() {
  uint32_t now = millis();
  if (_toastMsg.length() == 0 || now > _toastUntil) return;
  float a = easeOutBack(min(1.f, (now - _toastStart) / 220.f));
  const Theme& t = th();
  CANVAS->setTextFont(&fonts::FreeSans9pt7b);
  int tw = CANVAS->textWidth(_toastMsg.c_str());
  int w = tw + 28, h = 24;
  int x = (scrW() - w) / 2;
  int y = (int)(scrH() - h - 8 - (1.f - a) * 14);
  CANVAS->setTextColor(t.surfaceHigh);
  CANVAS->fillRoundRect(x, y, w, h, 12, t.surfaceHigh);
  CANVAS->drawRoundRect(x, y, w, h, 12, t.accent);
  CANVAS->setTextColor(t.text);
  CANVAS->setTextDatum(middle_center);
  CANVAS->drawString(_toastMsg, scrW() / 2, y + h / 2 + 1);
  CANVAS->setTextDatum(top_left);
}

// ---------- Widgets ----------
void card(int x, int y, int w, int h, uint32_t color, int r) {
  CANVAS->fillRoundRect(x, y, w, h, r, color);
}
void chip(int x, int y, int w, int h, const String& label, bool active) {
  const Theme& t = th();
  CANVAS->fillRoundRect(x, y, w, h, h / 2, active ? t.accent : t.surface);
  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextColor(active ? 0x101418 : t.text);
  CANVAS->setTextDatum(middle_center);
  CANVAS->drawString(label, x + w / 2, y + h / 2);
  CANVAS->setTextDatum(top_left);
}
bool progressBar(int x, int y, int w, int h, float frac, uint32_t color) {
  const Theme& t = th();
  if (frac < 0) frac = 0;
  if (frac > 1) frac = 1;
  CANVAS->fillRoundRect(x, y, w, h, h / 2, t.surface);
  if (frac > 0) CANVAS->fillRoundRect(x, y, max(2, (int)(w * frac)), h, h / 2, color);
  return frac >= 1.f;
}
void togglePill(int x, int y, bool on) {
  const Theme& t = th();
  CANVAS->fillRoundRect(x, y, 26, 14, 7, on ? t.accent : t.surfaceHigh);
  CANVAS->fillCircle(x + (on ? 19 : 7), y + 7, 5, on ? 0x101418 : t.sub);
}
void sliderRow(int x, int y, int w, float frac, const String& label, const String& value) {
  const Theme& t = th();
  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextColor(t.text);
  CANVAS->setTextDatum(top_left);
  CANVAS->drawString(label, x, y);
  CANVAS->setTextDatum(top_right);
  CANVAS->setTextColor(t.sub);
  CANVAS->drawString(value, x + w, y);
  CANVAS->setTextDatum(top_left);
  progressBar(x, y + 12, w, 8, frac, t.accent);
}

int drawMenuList(int x, int y, int w, int itemH, const std::vector<String>& items,
                 int sel, int scroll, uint32_t selColor) {
  const Theme& t = th();
  int rows = (scrH() - y) / itemH;
  if (rows < 1) rows = 1;
  if (sel < scroll) scroll = sel;
  if (sel >= scroll + rows) scroll = sel - rows + 1;
  CANVAS->setTextFont(&fonts::Font2);
  for (int i = 0; i < rows && scroll + i < (int)items.size(); i++) {
    int idx = scroll + i, yy = y + i * itemH;
    bool isSel = idx == sel;
    if (isSel) {
      CANVAS->fillRoundRect(x, yy + 1, w, itemH - 2, 8, selColor);
    }
    CANVAS->setTextColor(isSel ? 0x101418 : t.text);
    CANVAS->setTextDatum(top_left);
    CANVAS->drawString(items[idx], x + 8, yy + itemH / 2 - 4);
    CANVAS->setTextDatum(top_left);
  }
  return scroll;
}

// ---------- TextPrompt ----------
void TextPrompt::open(const String& t, const String& initial, bool pw, int max) {
  active = true;
  cancelled = false;
  title = t;
  value = initial;
  password = pw;
  maxLen = max;
}
bool TextPrompt::update(const InputState& in) {
  if (!active) return false;
  if (in.pEsc) {
    active = false;
    cancelled = true;
    return true;
  }
  if (in.pEnter) {
    active = false;
    cancelled = false;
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
  int w = scrW() - 16, h = 74;
  int x = 8, y = scrH() - h - 6;
  CANVAS->fillRoundRect(0, 0, scrW(), scrH(), 0, mixColor(t.bg, 0x000000, 0.45f));
  CANVAS->fillRoundRect(x, y, w, h, 16, t.surfaceHigh);
  CANVAS->drawRoundRect(x, y, w, h, 16, t.accent);
  CANVAS->setTextFont(&fonts::FreeSans9pt7b);
  CANVAS->setTextColor(t.text);
  CANVAS->setTextDatum(top_left);
  CANVAS->drawString(title, x + 10, y + 7);
  String shown = value;
  if (password) { shown = ""; for (size_t i = 0; i < value.length(); i++) shown += '*'; }
  if ((int)shown.length() > 26) shown = shown.substring(shown.length() - 26);
  CANVAS->setTextFont(&fonts::Font4);
  CANVAS->setTextColor(t.accent);
  CANVAS->drawString(shown + ((millis() / 500 % 2) ? "|" : " "), x + 10, y + 26);
  CANVAS->setTextFont(&fonts::Font2);
  CANVAS->setTextColor(t.sub);
  CANVAS->drawString("Entree=OK  Esc=Annuler  Back=Effacer", x + 10, y + h - 15);
  CANVAS->setTextDatum(top_left);
}
void TextPrompt::drawContent() { draw(); }
