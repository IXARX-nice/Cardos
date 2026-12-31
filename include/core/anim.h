#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <math.h>

// =============================================================================
// CardOS ADV — Moteur d'animation leger, ZERO allocation heap
// Cible : 60 FPS stables sur ESP32-S3FN8 (sans PSRAM) + LGFX sprite 240x135
// =============================================================================

inline float animClamp01(float t) {
  return (t < 0.f) ? 0.f : (t > 1.f ? 1.f : t);
}

// Courbes d'easing (declarations completes dans theme.cpp / anim.cpp)
float easeOutCubic(float t);
float easeOutExpo(float t);
float easeInOutCubic(float t);
float easeOutBack(float t);

// Approche exponentielle independante du framerate (glissements, barres, alpha simule)
struct AnimFloat {
  float value = 0.f;
  float target = 0.f;
  float speed = 14.f; // plus eleve = plus nerveux

  void snap(float v) { value = v; target = v; }
  void setTarget(float v) { target = v; }
  void update(float dt) {
    if (dt <= 0.f) return;
    float alpha = 1.f - expf(-speed * dt);
    value += (target - value) * alpha;
    if (fabsf(target - value) < 0.01f) value = target;
  }
  bool settled(float eps = 0.05f) const { return fabsf(target - value) <= eps; }
};

// Ressort amorti leger (selection pill, curseur glissant, rebond subtile)
struct SpringFloat {
  float value = 0.f;
  float target = 0.f;
  float vel = 0.f;
  float stiffness = 280.f;
  float damping = 28.f; // proche amortissement critique

  void snap(float v) { value = v; target = v; vel = 0.f; }
  void setTarget(float v) { target = v; }
  void update(float dt) {
    if (dt <= 0.f) return;
    if (dt > 0.05f) dt = 0.05f;
    // Semi-implicit Euler stable a 60 FPS
    float force = (target - value) * stiffness;
    vel += (force - vel * damping) * dt;
    value += vel * dt;
    if (fabsf(target - value) < 0.04f && fabsf(vel) < 0.2f) {
      value = target;
      vel = 0.f;
    }
  }
  bool settled() const { return value == target && vel == 0.f; }
};

// Transition d'ouverture/fermeture pour ecrans, drawers et menu G0
struct SlidePanel {
  float progress = 0.f; // 0 = ferme, 1 = ouvert
  bool targetOpen = false;
  float openDur = 0.19f;
  float closeDur = 0.14f;

  void snapOpen() { targetOpen = true; progress = 1.f; }
  void snapClosed() { targetOpen = false; progress = 0.f; }
  void open() { targetOpen = true; }
  void close() { targetOpen = false; }
  void update(float dt) {
    if (dt <= 0.f) return;
    if (targetOpen) {
      progress += dt / (openDur > 0.01f ? openDur : 0.01f);
      if (progress > 1.f) progress = 1.f;
    } else {
      progress -= dt / (closeDur > 0.01f ? closeDur : 0.01f);
      if (progress < 0.f) progress = 0.f;
    }
  }
  float eased() const { return targetOpen ? easeOutExpo(progress) : easeOutCubic(progress); }
  bool isVisible() const { return targetOpen || progress > 0.01f; }
  bool isOpen() const { return targetOpen; }
};

// Micro-animations zero-allocation sur CANVAS
void drawScanSpinner(int cx, int cy, int radius, uint32_t color, uint32_t trackColor, uint32_t nowMs);
void drawPulseDot(int cx, int cy, int baseR, uint32_t color, uint32_t nowMs);
