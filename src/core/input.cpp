#include "core/input.h"
#include "core/logic.h"
#include <M5Cardputer.h>

namespace {
constexpr uint32_t DEBOUNCE_MS = 28;
constexpr uint32_t REPEAT_DELAY_MS = 340;
constexpr uint32_t REPEAT_RATE_MS = 95;
constexpr uint32_t MIN_DT_MS = 1;
constexpr uint32_t MAX_DT_MS = 100;

struct KeyEdge {
  bool rawPrev = false;
  bool stable = false;
  uint32_t lastChangeMs = 0;
  uint32_t pressedAtMs = 0;
  uint32_t lastRepeatMs = 0;

  void reset() {
    rawPrev = false;
    stable = false;
    lastChangeMs = 0;
    pressedAtMs = 0;
    lastRepeatMs = 0;
  }

  bool update(bool raw, uint32_t now, bool allowRepeat) {
    bool fired = false;
    if (raw != rawPrev) {
      rawPrev = raw;
      lastChangeMs = now;
    }
    if ((now - lastChangeMs) >= DEBOUNCE_MS || raw == stable) {
      if (raw != stable) {
        stable = raw;
        if (stable) {
          pressedAtMs = now;
          lastRepeatMs = now;
          fired = true;
        }
      } else if (allowRepeat && stable && (now - pressedAtMs) >= REPEAT_DELAY_MS &&
                 (now - lastRepeatMs) >= REPEAT_RATE_MS) {
        lastRepeatMs = now;
        fired = true;
      }
    }
    return fired;
  }
};

KeyEdge _eUp, _eDown, _eLeft, _eRight;
KeyEdge _eEnter, _eEsc, _eTab, _eBack, _eDel, _eSpace, _ePane;
uint32_t _lastPollMs = 0;
bool _suppressUntilRelease = false;
bool _optDown = false;
bool _optChorded = false;

bool wordContains(const std::vector<char>& word, char target) {
  for (char c : word) {
    if (c == target) return true;
  }
  return false;
}

bool charHeld(const std::vector<char>& word, char lower, char upper = 0) {
  if (M5Cardputer.Keyboard.isKeyPressed(lower)) return true;
  if (upper && M5Cardputer.Keyboard.isKeyPressed(upper)) return true;
  if (wordContains(word, lower)) return true;
  if (upper && wordContains(word, upper)) return true;
  return false;
}

void pushNav(InputState& in, NavAction a) {
  if (a == NavAction::None) return;
  in.navMask |= navBit(a);
  if (in.navAction == NavAction::None) in.navAction = a;
}
} // namespace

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

bool InputState::held(char c) const {
  return M5Cardputer.Keyboard.isKeyPressed(c);
}

void InputState::consumeNav() {
  pUp = pDown = pLeft = pRight = false;
  pEnter = pEsc = pTab = pShiftTab = false;
  pBackspace = pDel = pSpace = false;
  pPaneSwitch = pQuickG0 = false;
  navAction = NavAction::None;
  navMask = 0;
  chars = "";
}

void resetInputEdges() {
  _eUp.reset(); _eDown.reset(); _eLeft.reset(); _eRight.reset();
  _eEnter.reset(); _eEsc.reset(); _eTab.reset(); _eBack.reset();
  _eDel.reset(); _eSpace.reset(); _ePane.reset();
  _optDown = false;
  _optChorded = false;
  _suppressUntilRelease = true;
}

void pollInput(InputState& in, bool textMode, bool quickG0Clicked) {
  auto& ks = M5Cardputer.Keyboard.keysState();
  bool ch = M5Cardputer.Keyboard.isChange();
  uint32_t now = millis();
  if (_lastPollMs == 0) _lastPollMs = now - 16;
  uint32_t rawDt = now - _lastPollMs;
  _lastPollMs = now;
  if (rawDt < MIN_DT_MS) rawDt = MIN_DT_MS;
  if (rawDt > MAX_DT_MS) rawDt = MAX_DT_MS;

  in.now = now;
  in.dtMs = rawDt;
  in.dt = rawDt * 0.001f;
  in.changed = ch;
  in.textMode = textMode;
  in.navAction = NavAction::None;
  in.navMask = 0;

  in.fn = ks.fn;
  in.ctrl = ks.ctrl;
  in.alt = ks.alt;
  in.shift = ks.shift;
  in.opt = ks.opt;
  in.modifiers = ks.modifiers;

  // Touches directionnelles : Fn + fleches toujours actives
  const bool fnUp = ks.up || (ks.fn && charHeld(ks.word, ';'));
  const bool fnDown = ks.down || (ks.fn && charHeld(ks.word, '.'));
  const bool fnLeft = ks.left || (ks.fn && charHeld(ks.word, ','));
  const bool fnRight = ks.right || (ks.fn && charHeld(ks.word, '/'));
  const bool fnEsc = ks.esc || (ks.fn && charHeld(ks.word, '`'));

  // Navigation directe SANS Fn (hors saisie texte libre, sans Ctrl/Alt)
  const bool allowDirect = CardLogic::allowDirectNav(textMode, ks.ctrl, ks.alt, ks.fn);
  // Touche physique Esc / backtick en haut a gauche : fonctionne SANS Fn
  // meme dans les editeurs/apps (hors Shift pour conserver '~' et Ctrl/Alt)
  const bool backtickEsc = CardLogic::allowBacktickAsEsc(ks.ctrl, ks.alt, ks.shift) &&
                           charHeld(ks.word, '`');

  const bool rawUp = fnUp || (allowDirect && (charHeld(ks.word, ';') || charHeld(ks.word, 'w', 'W')));
  const bool rawDown = fnDown || (allowDirect && (charHeld(ks.word, '.') || charHeld(ks.word, 's', 'S')));
  const bool rawLeft = fnLeft || (allowDirect && (charHeld(ks.word, ',') || charHeld(ks.word, 'a', 'A')));
  const bool rawRight = fnRight || (allowDirect && (charHeld(ks.word, '/') || charHeld(ks.word, 'd', 'D')));
  const bool rawEsc = fnEsc || backtickEsc;
  const bool rawEnter = ks.enter;
  const bool rawTab = ks.tab;
  const bool rawBack = ks.backspace;
  const bool rawDel = ks.del || ks.f10;
  const bool rawSpace = ks.space;
  const bool rawPaneKey = allowDirect && charHeld(ks.word, 'm', 'M');

  // Texte brut + codes HID (filtre '`' lorsqu'il agit comme touche Esc)
  in.chars = "";
  if (ch) {
    for (char c : ks.word) {
      if (backtickEsc && c == '`') continue;
      in.chars += c;
    }
  }
  in.hidCount = 0;
  for (size_t i = 0; i < ks.hid_keys.size() && i < 6; i++) {
    in.hid[in.hidCount++] = ks.hid_keys[i];
  }

  // Appui court Opt -> PANE_SWITCH (hors mode texte)
  bool optTap = false;
  bool anyOtherKey = rawUp || rawDown || rawLeft || rawRight || rawEnter || rawEsc ||
                     rawTab || rawBack || rawDel || rawSpace || !ks.word.empty();
  if (ks.opt && !_optDown) {
    _optDown = true;
    _optChorded = anyOtherKey;
  } else if (ks.opt && _optDown) {
    if (anyOtherKey) _optChorded = true;
  } else if (!ks.opt && _optDown) {
    _optDown = false;
    if (!_optChorded && !textMode) optTap = true;
    _optChorded = false;
  }

  if (_suppressUntilRelease) {
    bool anyHeld = rawUp || rawDown || rawLeft || rawRight || rawEnter || rawEsc ||
                   rawTab || rawBack || rawDel || rawSpace || rawPaneKey;
    in.up = rawUp; in.down = rawDown; in.left = rawLeft; in.right = rawRight;
    in.enter = rawEnter; in.esc = rawEsc; in.tab = rawTab;
    in.backspace = rawBack; in.del = rawDel; in.space = rawSpace;
    in.consumeNav();
    if (quickG0Clicked) {
      in.pQuickG0 = true;
      pushNav(in, NavAction::QUICK_G0);
    }
    if (!anyHeld) _suppressUntilRelease = false;
    return;
  }

  in.up = rawUp; in.down = rawDown; in.left = rawLeft; in.right = rawRight;
  in.enter = rawEnter; in.esc = rawEsc; in.tab = rawTab;
  in.backspace = rawBack; in.del = rawDel; in.space = rawSpace;

  in.pUp = _eUp.update(rawUp, now, true);
  in.pDown = _eDown.update(rawDown, now, true);
  in.pLeft = _eLeft.update(rawLeft, now, true);
  in.pRight = _eRight.update(rawRight, now, true);
  in.pEnter = _eEnter.update(rawEnter, now, false);
  in.pEsc = _eEsc.update(rawEsc, now, false);
  bool tabEdge = _eTab.update(rawTab, now, false);
  in.pTab = tabEdge && !ks.shift;
  in.pShiftTab = tabEdge && ks.shift;
  in.pBackspace = _eBack.update(rawBack, now, true);
  in.pDel = _eDel.update(rawDel, now, false);
  in.pSpace = _eSpace.update(rawSpace, now, false);
  in.pPaneSwitch = _ePane.update(rawPaneKey, now, false) || optTap;
  in.pQuickG0 = quickG0Clicked;

  if (in.pQuickG0) pushNav(in, NavAction::QUICK_G0);
  if (in.pEsc) pushNav(in, NavAction::BACK);
  if (in.pEnter) pushNav(in, NavAction::CONFIRM);
  if (in.pPaneSwitch) pushNav(in, NavAction::PANE_SWITCH);
  if (in.pTab) pushNav(in, NavAction::TAB_NEXT);
  if (in.pShiftTab) pushNav(in, NavAction::TAB_PREV);
  if (in.pUp) pushNav(in, NavAction::UP);
  if (in.pDown) pushNav(in, NavAction::DOWN);
  if (in.pLeft) pushNav(in, NavAction::LEFT);
  if (in.pRight) pushNav(in, NavAction::RIGHT);
}
