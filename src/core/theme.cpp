#include "core/theme.h"
#include <math.h>

// Derive une palette Material You 3 complete a partir des couleurs seed
// (sans aucune allocation dynamique, evaluee a la compilation / constexpr-like).
static Theme makeM3Theme(const char* name,
                         uint32_t seedBg,
                         uint32_t seedPrimary,
                         uint32_t seedSecondary,
                         uint32_t seedText,
                         uint32_t seedSub,
                         uint32_t danger,
                         uint32_t ok,
                         uint32_t amber,
                         bool isAmoled) {
  Theme t{};
  t.name = name;

  // Echelle tonale des surfaces (elevation par decalage de luminance)
  t.surfaceContainerLowest  = seedBg;
  t.surfaceContainerLow     = isAmoled ? 0x07090C : mixColor(seedBg, seedPrimary, 0.045f);
  t.surfaceContainer        = isAmoled ? 0x0F1115 : mixColor(mixColor(seedBg, 0xFFFFFF, 0.065f), seedPrimary, 0.06f);
  t.surfaceContainerHigh    = isAmoled ? 0x171A21 : mixColor(mixColor(seedBg, 0xFFFFFF, 0.115f), seedPrimary, 0.09f);
  t.surfaceContainerHighest = isAmoled ? 0x222630 : mixColor(mixColor(seedBg, 0xFFFFFF, 0.175f), seedPrimary, 0.11f);

  // Roles d'accent derives de primary / secondary
  t.primary              = seedPrimary;
  t.onPrimary            = contrastOn(seedPrimary);
  t.primaryContainer     = isAmoled ? mixColor(0x0B0E14, seedPrimary, 0.24f)
                                    : mixColor(t.surfaceContainer, seedPrimary, 0.28f);
  t.onPrimaryContainer   = mixColor(seedPrimary, 0xFFFFFF, 0.55f);
  t.secondary            = seedSecondary;
  t.secondaryContainer   = isAmoled ? mixColor(0x0B0E14, seedSecondary, 0.20f)
                                    : mixColor(t.surfaceContainer, seedSecondary, 0.22f);
  t.onSecondaryContainer = mixColor(seedSecondary, 0xFFFFFF, 0.50f);

  // Separateurs fins 1px et bordures d'elevation
  t.outline              = mixColor(seedBg, seedSub, 0.52f);
  t.outlineVariant       = mixColor(seedBg, seedSub, 0.24f);

  // Semantique
  t.text   = seedText;
  t.sub    = seedSub;
  t.danger = danger;
  t.ok     = ok;
  t.amber  = amber;

  // Aliases legacy synchronises
  t.bg          = t.surfaceContainerLowest;
  t.surface     = t.surfaceContainer;
  t.surfaceHigh = t.surfaceContainerHigh;
  t.accent      = t.primary;
  t.accentSoft  = t.primaryContainer;
  return t;
}

const Theme THEMES[5] = {
  // 0: Pixel Dark (hybride Material You + console Bruce sobre)
  makeM3Theme("Pixel Dark",
              0x0D1117, 0x7AB7FF, 0x7CE0C3,
              0xEBF1F8, 0x8B99AA,
              0xFF7B72, 0x56D364, 0xF2C94C, false),
  // 1: Material Mint (vert emeraude technique)
  makeM3Theme("Material Mint",
              0x0A1512, 0x5CE0A8, 0x9AEBD0,
              0xE5F4EE, 0x82AB9C,
              0xFF8E8A, 0x6EF2A0, 0xFFD972, false),
  // 2: Lavender Dusk (violet nocturne haute lisibilite)
  makeM3Theme("Lavender Dusk",
              0x140F22, 0xC4B5FD, 0xF0ABFC,
              0xF1ECFF, 0x9E93C8,
              0xFF8FA3, 0x7CE8BC, 0xFFD275, false),
  // 3: Peach Sunset (ambre chaud)
  makeM3Theme("Peach Sunset",
              0x1B110D, 0xFFA782, 0xFFD0A8,
              0xFFF0E6, 0xBE9783,
              0xFF7A70, 0x95D6A0, 0xFFD54F, false),
  // 4: AMOLED Black (contraste pur + accent neon controle type Bruce)
  makeM3Theme("AMOLED Black",
              0x000000, 0x5EF2A5, 0x72C6FF,
              0xF5F7FA, 0x7E8794,
              0xFF5C6C, 0x4CE880, 0xFFCF48, true),
};
const int THEME_COUNT = 5;

float easeOutCubic(float t) {
  t = animClamp01(t);
  float u = 1.f - t;
  return 1.f - u * u * u;
}

float easeInOutCubic(float t) {
  t = animClamp01(t);
  return t < 0.5f ? 4.f * t * t * t : 1.f - powf(-2.f * t + 2.f, 3.f) / 2.f;
}

float easeOutBack(float t) {
  t = animClamp01(t);
  const float c1 = 1.70158f, c3 = c1 + 1.f;
  float u = t - 1.f;
  return 1.f + c3 * u * u * u + c1 * u * u;
}

static uint32_t mixCh(uint32_t a, uint32_t b, float t, int sh) {
  int av = (int)((a >> sh) & 0xFF), bv = (int)((b >> sh) & 0xFF);
  int v = (int)(av + (bv - av) * t + 0.5f);
  if (v < 0) v = 0;
  if (v > 255) v = 255;
  return (uint32_t)v << sh;
}

uint32_t mixColor(uint32_t a, uint32_t b, float t) {
  if (t <= 0.f) return a;
  if (t >= 1.f) return b;
  return mixCh(a, b, t, 16) | mixCh(a, b, t, 8) | mixCh(a, b, t, 0);
}

uint32_t lighten(uint32_t c, uint8_t amt) { return mixColor(c, 0xFFFFFF, amt / 255.f); }
uint32_t darken(uint32_t c, uint8_t amt)  { return mixColor(c, 0x000000, amt / 255.f); }

uint8_t colorLuma(uint32_t c) {
  uint32_t r = (c >> 16) & 0xFF;
  uint32_t g = (c >> 8) & 0xFF;
  uint32_t b = c & 0xFF;
  return (uint8_t)((r * 77 + g * 150 + b * 29) >> 8);
}

uint32_t contrastOn(uint32_t bg) {
  return (colorLuma(bg) > 135) ? 0x0D1117 : 0xF5F7FA;
}
