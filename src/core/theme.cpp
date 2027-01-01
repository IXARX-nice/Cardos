#include "core/theme.h"
#include <math.h>

const char* const M3_STYLE_NAMES[5] = {
  "Tonal Spot", "Vibrant", "Expressive", "Mono", "Fruit Salad"
};

const uint32_t THEME_SEEDS[5] = {
  0x4A90E2, // 0: Pixel Blue
  0x2EC486, // 1: Material Mint
  0x9D7CF3, // 2: Lavender Dusk
  0xF2845C, // 3: Peach Sunset
  0x3BE899, // 4: AMOLED Neon Mint
};

static float clamp01(float x) {
  return x < 0.f ? 0.f : (x > 1.f ? 1.f : x);
}

static float wrapHue(float h) {
  while (h < 0.f) h += 360.f;
  while (h >= 360.f) h -= 360.f;
  return h;
}

void rgbToHsl(uint32_t rgb, float& h, float& s, float& l) {
  float r = ((rgb >> 16) & 0xFF) / 255.f;
  float g = ((rgb >> 8) & 0xFF) / 255.f;
  float b = (rgb & 0xFF) / 255.f;
  float mx = fmaxf(r, fmaxf(g, b));
  float mn = fminf(r, fminf(g, b));
  float d = mx - mn;
  l = (mx + mn) * 0.5f;
  if (d < 0.0001f) { h = 0.f; s = 0.f; return; }
  s = (l > 0.5f) ? (d / (2.f - mx - mn)) : (d / (mx + mn));
  if (mx == r) h = 60.f * fmodf((g - b) / d + 6.f, 6.f);
  else if (mx == g) h = 60.f * ((b - r) / d + 2.f);
  else h = 60.f * ((r - g) / d + 4.f);
}

static float hue2rgb(float p, float q, float t) {
  if (t < 0.f) t += 1.f;
  if (t > 1.f) t -= 1.f;
  if (t < 1.f / 6.f) return p + (q - p) * 6.f * t;
  if (t < 1.f / 2.f) return q;
  if (t < 2.f / 3.f) return p + (q - p) * (2.f / 3.f - t) * 6.f;
  return p;
}

uint32_t hslToRgb(float h, float s, float l) {
  h = wrapHue(h) / 360.f;
  s = clamp01(s);
  l = clamp01(l);
  float r, g, b;
  if (s < 0.0001f) {
    r = g = b = l;
  } else {
    float q = (l < 0.5f) ? (l * (1.f + s)) : (l + s - l * s);
    float p = 2.f * l - q;
    r = hue2rgb(p, q, h + 1.f / 3.f);
    g = hue2rgb(p, q, h);
    b = hue2rgb(p, q, h - 1.f / 3.f);
  }
  uint32_t ri = (uint32_t)lroundf(r * 255.f);
  uint32_t gi = (uint32_t)lroundf(g * 255.f);
  uint32_t bi = (uint32_t)lroundf(b * 255.f);
  if (ri > 255) ri = 255;
  if (gi > 255) gi = 255;
  if (bi > 255) bi = 255;
  return (ri << 16) | (gi << 8) | bi;
}

// Reproduit la logique des 5 palettes tonales Android Material You (accent1/2/3, neutral1/2)
Theme generateMonetTheme(const char* name, uint32_t seedColor, M3Style style, bool isAmoled) {
  float h = 210.f, s = 0.6f, l = 0.55f;
  rgbToHsl(seedColor, h, s, l);

  float a1H = h, a2H = h, a3H = wrapHue(h + 60.f);
  float a1S = 0.72f, a2S = 0.30f, a3S = 0.45f;
  float n1S = 0.14f, n2S = 0.20f;

  switch (style) {
    case M3Style::TonalSpot:
      a1S = 0.72f; a2S = 0.30f; a3S = 0.42f;
      n1S = 0.14f; n2S = 0.20f;
      break;
    case M3Style::Vibrant:
      a1S = 0.90f; a2S = 0.55f; a3S = 0.68f;
      a3H = wrapHue(h + 40.f);
      n1S = 0.18f; n2S = 0.26f;
      break;
    case M3Style::Expressive:
      a1H = wrapHue(h + 15.f);
      a2H = wrapHue(h + 135.f);
      a3H = wrapHue(h + 225.f);
      a1S = 0.78f; a2S = 0.46f; a3S = 0.56f;
      n1S = 0.16f; n2S = 0.22f;
      break;
    case M3Style::Monochrome:
      a1S = 0.04f; a2S = 0.03f; a3S = 0.05f;
      n1S = 0.02f; n2S = 0.03f;
      break;
    case M3Style::FruitSalad:
      a1H = wrapHue(h - 35.f);
      a2H = wrapHue(h + 45.f);
      a3H = wrapHue(h + 120.f);
      a1S = 0.85f; a2S = 0.52f; a3S = 0.60f;
      n1S = 0.15f; n2S = 0.22f;
      break;
    default: break;
  }

  Theme t{};
  t.name = name;

  // Neutral1 (surfaces tonales Material 3 : elevation par luminance)
  t.surfaceContainerLowest  = isAmoled ? 0x000000 : hslToRgb(h, n1S, 0.055f);
  t.surfaceDim              = isAmoled ? 0x030406 : hslToRgb(h, n1S, 0.075f);
  t.surfaceContainerLow     = isAmoled ? 0x080A0E : hslToRgb(h, n1S, 0.095f);
  t.surfaceContainer        = isAmoled ? 0x101319 : hslToRgb(h, n1S, 0.125f);
  t.surfaceContainerHigh    = isAmoled ? 0x181C24 : hslToRgb(h, n1S, 0.160f);
  t.surfaceContainerHighest = isAmoled ? 0x222732 : hslToRgb(h, n1S, 0.205f);
  t.surfaceBright           = hslToRgb(h, n1S, 0.260f);

  // Accent1 (Primary)
  t.primary            = hslToRgb(a1H, a1S, 0.76f);
  t.onPrimary          = hslToRgb(a1H, a1S, 0.14f);
  t.primaryContainer   = hslToRgb(a1H, a1S * 0.78f, 0.26f);
  t.onPrimaryContainer = hslToRgb(a1H, a1S * 0.85f, 0.89f);

  // Accent2 (Secondary)
  t.secondary            = hslToRgb(a2H, a2S + 0.18f, 0.76f);
  t.onSecondary          = hslToRgb(a2H, a2S + 0.10f, 0.15f);
  t.secondaryContainer   = hslToRgb(a2H, a2S + 0.08f, 0.25f);
  t.onSecondaryContainer = hslToRgb(a2H, a2S + 0.12f, 0.89f);

  // Accent3 (Tertiary)
  t.tertiary            = hslToRgb(a3H, a3S + 0.18f, 0.78f);
  t.tertiaryContainer   = hslToRgb(a3H, a3S, 0.26f);
  t.onTertiaryContainer = hslToRgb(a3H, a3S + 0.10f, 0.90f);

  // Neutral2 (Textes et bordures)
  t.text           = hslToRgb(h, n1S * 0.55f, 0.91f);
  t.sub            = hslToRgb(h, n2S * 0.75f, 0.70f);
  t.outline        = hslToRgb(h, n2S * 0.70f, 0.52f);
  t.outlineVariant = hslToRgb(h, n2S * 0.65f, 0.27f);

  // Semantique harmonisee
  t.danger = 0xFFB4AB;
  t.ok     = 0x7CE8B0;
  t.amber  = 0xFCD275;

  // Aliases legacy
  t.bg          = t.surfaceContainerLowest;
  t.surface     = t.surfaceContainer;
  t.surfaceHigh = t.surfaceContainerHigh;
  t.accent      = t.primary;
  t.accentSoft  = t.primaryContainer;
  return t;
}

const Theme THEMES[5] = {
  generateMonetTheme("Pixel Blue",   0x4A90E2, M3Style::TonalSpot, false),
  generateMonetTheme("Material Mint",0x2EC486, M3Style::TonalSpot, false),
  generateMonetTheme("Lavender Dusk",0x9D7CF3, M3Style::Expressive, false),
  generateMonetTheme("Peach Sunset", 0xF2845C, M3Style::Vibrant, false),
  generateMonetTheme("AMOLED Black", 0x3BE899, M3Style::TonalSpot, true),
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
