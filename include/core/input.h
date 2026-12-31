#pragma once
#include <Arduino.h>
#include <stdint.h>

// Instantane clavier normalise a partir de Keyboard_Class::KeysState.
// - pXxx : front montant sur ce frame (pression fraiche)
// - xxx  : etat maintenu
// - chars: caracteres textes du frame (word), dans l'ordre
// Les fleches ADV : Fn+';' = Haut, Fn+',' = Gauche, Fn+'.' = Bas, Fn+'/' = Droite
// (deja traduites par M5Cardputer dans KeysState.up/down/left/right).
struct InputState {
  bool changed = false;
  // maintenus
  bool up = false, down = false, left = false, right = false;
  bool enter = false, esc = false, tab = false, backspace = false, del = false;
  bool space = false, fn = false, ctrl = false, alt = false, shift = false, opt = false;
  // fronts montants
  bool pUp = false, pDown = false, pLeft = false, pRight = false;
  bool pEnter = false, pEsc = false, pTab = false, pBackspace = false;
  bool pDel = false, pSpace = false;
  String chars;
  uint8_t modifiers = 0;
  uint8_t hid[6] = {0, 0, 0, 0, 0, 0};
  uint8_t hidCount = 0;
  uint32_t now = 0;

  bool pressed(char c) const; // touche lettre fraichement pressee ce frame
  bool held(char c) const;    // touche lettre actuellement maintenue
  bool anyNav() const { return pUp || pDown || pLeft || pRight; }
};

// A appeler chaque loop apres M5Cardputer.update()
void pollInput(InputState& in);
