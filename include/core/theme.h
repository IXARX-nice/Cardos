#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "core/anim.h"

// =============================================================================
// CardOS ADV — Vrai moteur Material You (Material Design 3 Dynamic Color)
// Base sur https://source.android.com/docs/core/display/material :
// - 5 palettes tonales derivees d'une couleur seed (accent1, accent2, accent3,
//   neutral1, neutral2) avec styles TONAL_SPOT, VIBRANT, EXPRESSIVE,
//   MONOCHROMATIC et FRUIT_SALAD.
// - Extraction optionnelle de la couleur dominante du fond d'ecran BMP.
// - Zero allocation heap lors du rendu.
// =============================================================================

namespace Shape {
constexpr int PILL   = 99; // stadium radius (chips, onglets actifs, toggles)
constexpr int SHEET  = 12; // drawers / modales / menu G0 (M3 extra-large adapt.)
constexpr int TILE   = 11; // tuiles launcher (expressive M3 rounded square)
constexpr int CARD   = 9;  // cartes / panneaux contextuels
constexpr int CHIP   = 7;  // badges compacts
constexpr int INNER  = 6;  // selection interne
}

enum class M3Style : uint8_t {
  TonalSpot = 0,
  Vibrant,
  Expressive,
  Monochrome,
  FruitSalad,
  COUNT
};

extern const char* const M3_STYLE_NAMES[5];

struct Theme {
  const char* name;
  // --- Aliases legacy ---
  uint32_t bg;
  uint32_t surface;
  uint32_t surfaceHigh;
  uint32_t accent;
  uint32_t accentSoft;
  uint32_t secondary;
  uint32_t text;
  uint32_t sub;
  uint32_t danger;
  uint32_t ok;
  uint32_t amber;

  // --- Roles Material You 3 complets ---
  uint32_t surfaceDim;
  uint32_t surfaceBright;
  uint32_t surfaceContainerLowest;
  uint32_t surfaceContainerLow;
  uint32_t surfaceContainer;
  uint32_t surfaceContainerHigh;
  uint32_t surfaceContainerHighest;

  uint32_t primary;
  uint32_t onPrimary;
  uint32_t primaryContainer;
  uint32_t onPrimaryContainer;

  uint32_t onSecondary;
  uint32_t secondaryContainer;
  uint32_t onSecondaryContainer;

  uint32_t tertiary;
  uint32_t tertiaryContainer;
  uint32_t onTertiaryContainer;

  uint32_t outline;
  uint32_t outlineVariant;
};

extern const Theme THEMES[5];
extern const int THEME_COUNT;
extern const uint32_t THEME_SEEDS[5];

// Genere un theme Material You 3 complet depuis une seed + style (Monet-like)
Theme generateMonetTheme(const char* name, uint32_t seedColor, M3Style style, bool isAmoled);

// Utilitaires couleur 0xRRGGBB
uint32_t mixColor(uint32_t a, uint32_t b, float t);
uint32_t lighten(uint32_t c, uint8_t amt);
uint32_t darken(uint32_t c, uint8_t amt);
uint8_t colorLuma(uint32_t c);
uint32_t contrastOn(uint32_t bg);
void rgbToHsl(uint32_t rgb, float& h, float& s, float& l);
uint32_t hslToRgb(float h, float s, float l);
