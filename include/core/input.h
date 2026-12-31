#pragma once
#include <Arduino.h>
#include <stdint.h>

// =============================================================================
// CardOS ADV — Couche d'abstraction d'entree unifiee (clavier TCA8418)
// =============================================================================
// REGLE UNIQUE DE NAVIGATION (ZÉRO Fn FORCÉ, ZÉRO CONFLIT Tab) :
//   - UP / DOWN / LEFT / RIGHT :
//       * Toujours actifs via Fn + ';' '.' ',' '/' (compatibilite native)
//       * Hors saisie texte (textMode == false), AUSSI actifs SANS Fn sur :
//           - Touches fleches imprimees : ';' (Haut), '.' (Bas), ',' (Gauche), '/' (Droite)
//           - Touches main gauche WASD  : 'w' (Haut), 's' (Bas), 'a' (Gauche), 'd' (Droite)
//   - CONFIRM     : Entree (ou Espace sur les listes / menus)
//   - BACK        : Esc (ou Fn + '`') ; hors saisie texte, '`' seul = retour direct
//   - TAB_NEXT    : Tab       -> cycle l'onglet / la page active de l'ecran courant
//   - TAB_PREV    : Shift+Tab -> cycle inverse de l'onglet / la page active
//   - PANE_SWITCH : 'm' (hors saisie texte) ou touche Opt (appui court)
//                   -> bascule le focus entre volet gauche (liste) et volet droit (actions)
//                      dans tout SubMenu split-pane, ou ouvre le sous-menu contextuel.
//                      Ne rentre JAMAIS en conflit avec Tab.
//   - QUICK_G0    : Bouton physique G0 (GPIO0 / BtnA) — centre de controle global.
// =============================================================================

enum class NavAction : uint8_t {
  None = 0,
  UP,
  DOWN,
  LEFT,
  RIGHT,
  CONFIRM,
  BACK,
  PANE_SWITCH,
  QUICK_G0,
  TAB_NEXT,
  TAB_PREV
};

constexpr uint16_t navBit(NavAction a) {
  return (a == NavAction::None) ? 0u : (uint16_t)(1u << (uint8_t)a);
}

struct InputState {
  bool changed = false;

  // Etat maintenu (apres fusion Fn+fleches et touches directes si !textMode)
  bool up = false, down = false, left = false, right = false;
  bool enter = false, esc = false, tab = false, backspace = false, del = false;
  bool space = false, fn = false, ctrl = false, alt = false, shift = false, opt = false;

  // Fronts montants anti-rebond (+ auto-repeat fluide sur UP/DOWN/LEFT/RIGHT)
  bool pUp = false, pDown = false, pLeft = false, pRight = false;
  bool pEnter = false, pEsc = false, pTab = false, pShiftTab = false;
  bool pBackspace = false, pDel = false, pSpace = false;
  bool pPaneSwitch = false, pQuickG0 = false;

  // Action unifiee
  NavAction navAction = NavAction::None;
  uint16_t navMask = 0;

  // Temps ecoule clampé (anti-pic pour physique et animations)
  uint32_t now = 0;
  uint32_t dtMs = 16;
  float dt = 0.016f;

  // Texte brut + codes HID (pour editeurs, prompts, clavier BLE HID)
  String chars;
  uint8_t modifiers = 0;
  uint8_t hid[6] = {0, 0, 0, 0, 0, 0};
  uint8_t hidCount = 0;
  bool textMode = false;

  bool pressed(char c) const; // touche lettre fraichement pressee ce frame
  bool held(char c) const;    // touche lettre actuellement maintenue
  bool anyNav() const { return pUp || pDown || pLeft || pRight; }
  bool hasNav(NavAction a) const { return (navMask & navBit(a)) != 0; }

  // Purge les fronts pour eviter tout double declenchement (ouverture/fermeture overlay)
  void consumeNav();
};

// Met a jour l'etat clavier + deltaTime clampé. A appeler une fois par loop().
void pollInput(InputState& in, bool textMode = false, bool quickG0Clicked = false);

// Bloque brievement les fronts residuels lors des transitions d'ecran / overlay
void resetInputEdges();
