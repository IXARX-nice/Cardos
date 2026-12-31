#include "core/input.h"
#include <M5Cardputer.h>

static bool _prevUp, _prevDown, _prevLeft, _prevRight, _prevEnter, _prevEsc,
            _prevTab, _prevBack, _prevDel, _prevSpace;

bool InputState::pressed(char c) const {
  if (!changed) return false;
  for (size_t i = 0; i < chars.length(); i++) {
    char k = chars[i];
    if (k == c || (k >= 'A' && k <= 'Z' && k - 'A' + 'a' == c) ||
        (c >= 'A' && c <= 'Z' && k == c - 'A' + 'a'))
      return true;
  }
  return false;
}
bool InputState::held(char c) const { return M5Cardputer.Keyboard.isKeyPressed(c); }

void pollInput(InputState& in) {
  auto& ks = M5Cardputer.Keyboard.keysState();
  bool ch = M5Cardputer.Keyboard.isChange();
  in.now = millis();
  in.changed = ch;

  in.up = ks.up; in.down = ks.down; in.left = ks.left; in.right = ks.right;
  in.enter = ks.enter; in.esc = ks.esc; in.tab = ks.tab;
  in.backspace = ks.backspace; in.del = ks.del || ks.f10;
  in.space = ks.space; in.fn = ks.fn; in.ctrl = ks.ctrl;
  in.alt = ks.alt; in.shift = ks.shift; in.opt = ks.opt;
  in.modifiers = ks.modifiers;

  in.pUp = ch && ks.up && !_prevUp;
  in.pDown = ch && ks.down && !_prevDown;
  in.pLeft = ch && ks.left && !_prevLeft;
  in.pRight = ch && ks.right && !_prevRight;
  in.pEnter = ch && ks.enter && !_prevEnter;
  in.pEsc = ch && ks.esc && !_prevEsc;
  in.pTab = ch && ks.tab && !_prevTab;
  in.pBackspace = ch && ks.backspace && !_prevBack;
  in.pDel = ch && (ks.del || ks.f10) && !_prevDel;
  in.pSpace = ch && ks.space && !_prevSpace;

  // Textes + codes HID bruts (pour les modes clavier BLE/USB HID)
  in.chars = "";
  if (ch) {
    for (char c : ks.word) in.chars += c;
  }
  in.hidCount = 0;
  for (size_t i = 0; i < ks.hid_keys.size() && i < 6; i++) in.hid[in.hidCount++] = ks.hid_keys[i];

  _prevUp = ks.up; _prevDown = ks.down; _prevLeft = ks.left; _prevRight = ks.right;
  _prevEnter = ks.enter; _prevEsc = ks.esc; _prevTab = ks.tab;
  _prevBack = ks.backspace; _prevDel = (ks.del || ks.f10); _prevSpace = ks.space;
}
