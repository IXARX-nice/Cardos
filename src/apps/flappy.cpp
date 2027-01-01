#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include "core/extras.h"
#include "core/logic.h"
#include <vector>
#include <math.h>
#include <stdio.h>
#include "core/i18n.h"

// Flappy Bird Material You : vitesse equilibree, tuyaux espaces et ouverture confortable.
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

    if (_state == 0) {
      if (in.pEnter || in.pSpace || in.pUp) { _state = 1; flap(); }
      draw();
      return;
    }
    if (_state == 2) {
      if (in.pEnter || in.pSpace) reset();
      draw();
      return;
    }

    bool wantFlap = in.pSpace || in.pEnter || in.pUp || in.pressed('w');
    if (wantFlap) flap();

    _vy = CardLogic::flappyStepVy(_vy, (float)dt);
    _y += _vy * (dt / 16.f);
    _x += 1.35f * (dt / 16.f);

    for (auto& p : _pipes) {
      if (!p.scored && p.x + PIPE_W < _x - 7) {
        p.scored = true;
        _score++;
        AudioFX::toneMidi(84, 55, 0);
      }
      if (p.x < _x + 7 && p.x + PIPE_W > _x - 7) {
        if (_y - 6 < p.gapY - HALF_GAP || _y + 6 > p.gapY + HALF_GAP) {
          die();
          break;
        }
      }
    }
    if (_y < 8 || _y > 122) die();

    while (!_pipes.empty() && _pipes[0].x + PIPE_W < _x - 60) _pipes.erase(_pipes.begin());
    if (_pipes.empty() || _pipes.back().x < _x + 190) {
      Pipe p;
      p.x = _pipes.empty() ? (_x + 190) : (_pipes.back().x + PIPE_SPACING);
      p.gapY = 38 + random(0, 56);
      _pipes.push_back(p);
    }
    draw();
  }

private:
  static constexpr int PIPE_W = 22;
  static constexpr int HALF_GAP = 30;     // 60 px d'ouverture totale (vs 52)
  static constexpr float PIPE_SPACING = 98.f; // plus d'espace (vs 78)

  struct Pipe { float x; float gapY; bool scored = false; };
  int _state = 0; // 0 pret 1 jeu 2 fini
  float _x = 40, _y = 66, _vy = 0;
  uint32_t _lastMs = 0;
  int _score = 0, _best = 0;
  std::vector<Pipe> _pipes;

  void reset() {
    _state = 0; _x = 40; _y = 66; _vy = 0; _score = 0;
    _pipes.clear();
    _lastMs = millis();
  }

  void flap() {
    _vy = -4.0f;
    AudioFX::toneMidi(66, 45, 0);
  }

  void die() {
    _state = 2;
    AudioFX::err();
    if (_score > _best) _best = _score;
    ScoreMgr::submit("flappy", _score);
  }

  void draw() {
    const Theme& t = th();
    CANVAS->fillScreen(mixColor(t.primary, t.surfaceContainerLowest, 0.84f));
    for (int i = 0; i < 3; i++) {
      int cx = (int)(170 - ((_x / 3.f + i * 90) - (int)((_x / 3.f + i * 90) / 270) * 270));
      CANVAS->fillEllipse(cx, 22 + i * 16, 34, 10, mixColor(t.text, t.surfaceContainerLowest, 0.78f));
    }
    CANVAS->fillRect(0, 126, scrW(), 9, t.surfaceContainerHigh);
    CANVAS->drawFastHLine(0, 126, scrW(), t.outlineVariant);

    int camX = (int)_x - 40;
    for (auto& p : _pipes) {
      int px = (int)(p.x - camX);
      int gapTop = (int)(p.gapY - HALF_GAP);
      int gapBot = (int)(p.gapY + HALF_GAP);
      if (px > scrW() + 30 || px + PIPE_W < -30) continue;
      CANVAS->fillRoundRect(px, 0, PIPE_W, gapTop, 3, t.ok);
      CANVAS->fillRoundRect(px, gapBot, PIPE_W, 126 - gapBot, 3, t.ok);
      CANVAS->fillRoundRect(px - 2, gapTop - 7, PIPE_W + 4, 7, 2, lighten(t.ok, 24));
      CANVAS->fillRoundRect(px - 2, gapBot, PIPE_W + 4, 7, 2, lighten(t.ok, 24));
    }

    int bx = 40, by = (int)_y;
    CANVAS->fillCircle(bx, by, 7, t.amber);
    CANVAS->fillTriangle(bx + 3, by - 3, bx + 3, by + 2, bx + 11, by - 1, t.danger);
    CANVAS->fillCircle(bx + 3, by - 2, 2, 0x101418);
    float wing = sinf(millis() / 110.f) * 2;
    CANVAS->fillEllipse(bx - 3, by + 2 + (int)wing, 9, 4, darken(t.amber, 55));

    CANVAS->setFont(&fonts::Font4);
    CANVAS->setTextColor(t.text);
    CANVAS->setTextDatum(top_center);
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", _score);
    CANVAS->drawString(buf, scrW() / 2, 5);
    CANVAS->setTextDatum(top_left);

    if (_state == 0) {
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString(L3("Espace / Entree pour voler", "Space / Enter to flap", "Spazio / Invio per volare"), scrW() / 2, 102);
      CANVAS->setTextDatum(top_left);
    }
    if (_state == 2) {
      CANVAS->fillRoundRect(46, 40, 148, 54, Shape::SHEET, t.surfaceContainerHighest);
      CANVAS->drawRoundRect(46, 40, 148, 54, Shape::SHEET, t.danger);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.danger);
      CANVAS->drawString(L3("Termine !", "Game Over!", "Fine partita!"), scrW() / 2, 56);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      char b2[48];
      snprintf(b2, sizeof(b2), L3("Score %d - Record %d", "Score %d - Best %d", "Punti %d - Record %d"), _score, _best);
      CANVAS->drawString(b2, scrW() / 2, 72);
      CANVAS->drawString(L3("ENT:Rejouer  ESC:Quitter", "ENT:Retry  ESC:Exit", "ENT:Rigioca  ESC:Esci"), scrW() / 2, 85);
      CANVAS->setTextDatum(top_left);
    }
  }
};

AppBase* createFlappyApp() { return new FlappyApp(); }
