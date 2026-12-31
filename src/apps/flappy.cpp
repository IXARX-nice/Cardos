#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include <vector>

// Flappy Bird Material : physique simple, tuyaux, score, sons.
class FlappyApp : public AppBase {
public:
  const char* title() const override { return "Flappy"; }
  bool fullscreen() const override { return true; }
  void onEnter() override { reset(); }
  void onUpdate(const InputState& in) override {
    uint32_t now = millis();
    uint32_t dt = now - _lastMs;
    _lastMs = now;
    if (dt < 1) dt = 1;
    if (dt > 50) dt = 50;
    if (_state == 0) { // pret
      if (in.pEnter || in.pSpace || in.pUp) { _state = 1; flap(); }
      draw();
      return;
    }
    if (_state == 2) { // termine
      if (in.pEnter || in.pSpace) reset();
      draw();
      return;
    }
    // jeu
    bool wantFlap = in.pSpace || in.pEnter || in.pUp || in.pressed('w');
    if (wantFlap) flap();
    _vy += 0.45f * dt / 16.f;
    _y += _vy * dt / 16.f;
    _x += 2.2f * dt / 16.f;
    // tuyaux
    for (auto& p : _pipes) {
      if (!p.scored && p.x + 22 < _x - 8) { p.scored = true; _score++; AudioFX::toneMidi(84, 60, 0); }
      if (p.x < _x + 8 && p.x + 22 > _x - 8) {
        if (_y - 7 < p.gapY - 26 || _y + 7 > p.gapY + 26) { die(); break; }
      }
    }
    if (_y < 8 || _y > 128) die();
    while (!_pipes.empty() && _pipes[0].x + 22 < _x - 60) _pipes.erase(_pipes.begin());
    if (_pipes.empty() || _pipes.back().x < _x + 170) {
      Pipe p;
      p.x = _pipes.empty() ? _x + 170 : _pipes.back().x + 78;
      p.gapY = 35 + random(0, 65);
      _pipes.push_back(p);
    }
    draw();
  }

private:
  struct Pipe { float x; float gapY; bool scored = false; };
  int _state = 0; // 0 pret 1 jeu 2 fini
  float _x = 40, _y = 68, _vy = 0;
  uint32_t _lastMs = 0;
  int _score = 0, _best = 0;
  std::vector<Pipe> _pipes;

  void reset() {
    _state = 0; _x = 40; _y = 68; _vy = 0; _score = 0;
    _pipes.clear();
    _lastMs = millis();
  }
  void flap() {
    _vy = -5.2f;
    AudioFX::toneMidi(66, 50, 0);
  }
  void die() {
    _state = 2;
    AudioFX::err();
    if (_score > _best) _best = _score;
  }
  void draw() {
    const Theme& t = th();
    CANVAS->fillScreen(mixColor(t.accent, t.bg, 0.82f));
    // nuages
    for (int i = 0; i < 3; i++) {
      int cx = (int)(170 - ((_x / 3.f + i * 90) - (int)((_x / 3.f + i * 90) / 270) * 270));
      CANVAS->fillEllipse(cx, 22 + i * 16, 34, 10, mixColor(t.text, t.bg, 0.75f));
    }
    // sol
    CANVAS->fillRect(0, 126, scrW(), 9, t.surfaceHigh);
    int camX = (int)_x - 40;
    for (auto& p : _pipes) {
      int px = (int)(p.x - camX);
      int gapTop = (int)(p.gapY - 26), gapBot = (int)(p.gapY + 26);
      if (px > scrW() + 30 || px + 22 < -30) continue;
      CANVAS->fillRoundRect(px, 0, 22, gapTop, 3, t.ok);
      CANVAS->fillRoundRect(px, gapBot, 22, 126 - gapBot, 3, t.ok);
      CANVAS->fillRoundRect(px - 2, gapTop - 7, 26, 7, 2, t.ok);
      CANVAS->fillRoundRect(px - 2, gapBot, 26, 7, 2, t.ok);
    }
    // oiseau (40 px depuis le bord gauche)
    int bx = 40, by = (int)_y;
    CANVAS->fillCircle(bx, by, 8, t.amber);
    CANVAS->fillTriangle(bx + 3, by - 3, bx + 3, by + 2, bx + 11, by - 1, t.danger);
    CANVAS->fillCircle(bx + 3, by - 2, 2, 0x101418);
    float wing = sinf(millis() / 90.f) * 2;
    CANVAS->fillEllipse(bx - 3, by + 2 + (int)wing, 10, 5, darken(t.amber, 60));
    // score
    CANVAS->setTextFont(&fonts::FreeSans9pt7b);
    CANVAS->setTextSize(2);
    CANVAS->setTextColor(t.text);
    CANVAS->setTextDatum(top_center);
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", _score);
    CANVAS->drawString(buf, scrW() / 2, 4);
    CANVAS->setTextSize(1);
    CANVAS->setTextDatum(top_left);
    if (_state == 0) {
      CANVAS->setTextFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString("Entree / Espace pour voler", scrW() / 2, 100);
      CANVAS->setTextDatum(top_left);
    }
    if (_state == 2) {
      CANVAS->fillRoundRect(50, 42, 140, 52, 14, t.surfaceHigh);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.danger);
      CANVAS->drawString("Termine !", scrW() / 2, 58);
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      char b2[48];
      snprintf(b2, sizeof(b2), "Score %d — Record %d", _score, _best);
      CANVAS->drawString(b2, scrW() / 2, 74);
      CANVAS->drawString("Entree pour rejouer", scrW() / 2, 86);
      CANVAS->setTextDatum(top_left);
    }
  }
};

AppBase* createFlappyApp() { return new FlappyApp(); }
