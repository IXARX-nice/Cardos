#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "core/anim.h"

// =============================================================================
// Design system hybride Material You + Bruce Firmware pour ecran 240x135
// - Conserve les 5 themes dynamiques existants (Pixel Dark, Material Mint,
//   Lavender Dusk, Peach Sunset, AMOLED Black).
// - Derive proprement les roles tonaux Material You 3 depuis la couleur seed
//   (zero surcharge RAM, elevation simulee par decalage de luminance + bordure 1px).
// =============================================================================

// Constantes de forme (Shapes adaptes au 240x135)
namespace Shape {
constexpr int PILL   = 99; // stadium radius pour chips / onglets actifs / toggles
constexpr int SHEET  = 10; // drawers / modales / menu G0
constexpr int TILE   = 9;  // tuiles launcher
constexpr int CARD   = 7;  // cartes / panneaux contextuels
constexpr int CHIP   = 6;  // badges / raccourcis compacts
constexpr int INNER  = 5;  // selection interne
}

struct Theme {
  const char* name;

  // --- Roles legacy (compatibilite avec toutes les apps existantes) ---
  uint32_t bg;          // = surfaceContainerLowest (fond principal)
  uint32_t surface;     // = surfaceContainer (cartes)
  uint32_t surfaceHigh; // = surfaceContainerHigh (cartes actives / focus)
  uint32_t accent;      // = primary
  uint32_t accentSoft;  // = primaryContainer
  uint32_t secondary;   // accent secondaire
  uint32_t text;        // = onSurface
  uint32_t sub;         // = onSurfaceVariant
  uint32_t danger;      // erreur / alerte
  uint32_t ok;          // succes / signal fort
  uint32_t amber;       // avertissement / moyen

  // --- Roles Material You 3 (derives depuis la seed) ---
  uint32_t surfaceContainerLowest;
  uint32_t surfaceContainerLow;
  uint32_t surfaceContainer;
  uint32_t surfaceContainerHigh;
  uint32_t surfaceContainerHighest;
  uint32_t primary;
  uint32_t onPrimary;
  uint32_t primaryContainer;
  uint32_t onPrimaryContainer;
  uint32_t secondaryContainer;
  uint32_t onSecondaryContainer;
  uint32_t outline;
  uint32_t outlineVariant;
};

extern const Theme THEMES[5];
extern const int THEME_COUNT;

// Melange lineaire et utilitaires luminance 0xRRGGBB
uint32_t mixColor(uint32_t a, uint32_t b, float t);
uint32_t lighten(uint32_t c, uint8_t amt);
uint32_t darken(uint32_t c, uint8_t amt);
uint8_t colorLuma(uint32_t c);
uint32_t contrastOn(uint32_t bg); // retourne noir ou blanc optimal (WCAG-like)
