#include "core/anim.h"
#include "core/ui.h"

float easeOutExpo(float t) {
  t = animClamp01(t);
  return (t >= 1.f) ? 1.f : (1.f - powf(2.f, -10.f * t));
}

void drawScanSpinner(int cx, int cy, int radius, uint32_t color, uint32_t trackColor, uint32_t nowMs) {
  if (!CANVAS) return;
  float startDeg = fmodf((float)(nowMs % 900) * 0.4f, 360.f);
  CANVAS->drawCircle(cx, cy, radius, trackColor);
  CANVAS->drawArc(cx, cy, radius - 1, radius, startDeg, startDeg + 115.f, color);
}

void drawPulseDot(int cx, int cy, int baseR, uint32_t color, uint32_t nowMs) {
  if (!CANVAS) return;
  float ph = 0.5f + 0.5f * sinf((float)nowMs * 0.008f);
  CANVAS->fillCircle(cx, cy, baseR + (int)(ph * 1.4f), color);
}
