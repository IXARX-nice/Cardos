#pragma once
#include <Arduino.h>
#include <stdint.h>

// Design system "Material You / Pixel" pour ecran 240x135.
struct Theme {
  const char* name;
  uint32_t bg;          // fond principal
  uint32_t surface;     // cartes
  uint32_t surfaceHigh; // cartes survol/actives
  uint32_t accent;      // couleur dynamique
  uint32_t accentSoft;  // fond accentue des tuiles
  uint32_t secondary;   // accent secondaire
  uint32_t text;
  uint32_t sub;         // texte secondaire
  uint32_t danger;
  uint32_t ok;
  uint32_t amber;
};

extern const Theme THEMES[5];
extern const int THEME_COUNT;

// Easing cubique (transitions fluides style Pixel)
float easeOutCubic(float t);
float easeInOutCubic(float t);
float easeOutBack(float t);

// Melange lineaire de deux couleurs 0xRRGGBB (t: 0..1)
uint32_t mixColor(uint32_t a, uint32_t b, float t);
uint32_t lighten(uint32_t c, uint8_t amt);
uint32_t darken(uint32_t c, uint8_t amt);
