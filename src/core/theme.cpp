#include "core/theme.h"
#include <math.h>

const Theme THEMES[5] = {
  // Pixel Dark (defaut)
  {"Pixel Dark", 0x101418, 0x1C232B, 0x2A3440, 0x8AB4F8, 0x26344A, 0xA8C7FA,
   0xE8EEF4, 0x93A1B0, 0xF28B82, 0x81C995, 0xFDD663},
  // Material Mint
  {"Material Mint", 0x0D1A16, 0x173129, 0x214334, 0x6FD3A7, 0x1E3D30, 0xA7E8C9,
   0xE6F4EE, 0x8FB8A8, 0xFF9E9B, 0x7EE8A2, 0xFFE082},
  // Lavender Dusk
  {"Lavender Dusk", 0x171226, 0x262038, 0x372E52, 0xC4B5FD, 0x362C58, 0xDDD3FF,
   0xF0EBFF, 0xA99FD6, 0xFF9DB1, 0x8BF0C0, 0xFFD97A},
  // Peach Sunset
  {"Peach Sunset", 0x1F140F, 0x2E1F18, 0x402C21, 0xFFAB91, 0x4A3226, 0xFFCFB8,
   0xFFF1E8, 0xC7A28D, 0xFF8A80, 0xA5D6A7, 0xFFD54F},
  // AMOLED Pitch Black
  {"AMOLED Black", 0x000000, 0x0A0A0C, 0x16161A, 0xFFFFFF, 0x1E1E24, 0x9E9EA7,
   0xF5F5F7, 0x8E8E99, 0xFF6B6B, 0x51CF66, 0xFFD43B},
};
const int THEME_COUNT = 5;

float easeOutCubic(float t) {
  if (t < 0.f) t = 0.f;
  if (t > 1.f) t = 1.f;
  float u = 1.f - t;
  return 1.f - u * u * u;
}
float easeInOutCubic(float t) {
  if (t < 0.f) t = 0.f;
  if (t > 1.f) t = 1.f;
  return t < 0.5f ? 4.f * t * t * t : 1.f - powf(-2.f * t + 2.f, 3.f) / 2.f;
}
float easeOutBack(float t) {
  if (t < 0.f) t = 0.f;
  if (t > 1.f) t = 1.f;
  const float c1 = 1.70158f, c3 = c1 + 1.f;
  float u = t - 1.f;
  return 1.f + c3 * u * u * u + c1 * u * u;
}

static uint32_t mixCh(uint32_t a, uint32_t b, float t, int sh) {
  int av = (a >> sh) & 0xFF, bv = (b >> sh) & 0xFF;
  int v = (int)(av + (bv - av) * t + 0.5f);
  if (v < 0) v = 0;
  if (v > 255) v = 255;
  return (uint32_t)v << sh;
}
uint32_t mixColor(uint32_t a, uint32_t b, float t) {
  return mixCh(a, b, t, 16) | mixCh(a, b, t, 8) | mixCh(a, b, t, 0);
}
uint32_t lighten(uint32_t c, uint8_t amt) { return mixColor(c, 0xFFFFFF, amt / 255.f); }
uint32_t darken(uint32_t c, uint8_t amt) { return mixColor(c, 0x000000, amt / 255.f); }
