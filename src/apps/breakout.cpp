#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/audio.h"
#include "core/extras.h"
#include <stdio.h>

class BreakoutApp : public AppBase {
public:
  const char* title() const override { return L3("Casse-Briques", "Breakout", "Breakout"); }
  bool wantsEsc() const override { return true; }

  void onEnter() override { reset(); }

  void reset() {
    for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) _brick[r][c] = true;
    _px = 96.f; _bx = 120.f; _by = 98.f; _vx = 78.f; _vy = -82.f;
    _score = 0; _lives = 3; _over = false; _won = false;
  }

  void onUpdate(const InputState& in) override {
    if (_over || _won) {
      if (in.pEnter || in.pSpace) { reset(); AudioFX::click(); }
      draw();
      return;
    }
    float dt = min(0.05f, in.dt);
    if (in.left || in.held('a')) _px -= 155.f * dt;
    if (in.right || in.held('d')) _px += 155.f * dt;
    if (_px < 4.f) _px = 4.f;
    if (_px > scrW() - PW - 4.f) _px = scrW() - PW - 4.f;

    _bx += _vx * dt;
    _by += _vy * dt;
    if (_bx < 4.f) { _bx = 4.f; _vx = -_vx; }
    if (_bx > scrW() - 4.f) { _bx = scrW() - 4.f; _vx = -_vx; }
    if (_by < CONTENT_Y + 4.f) { _by = CONTENT_Y + 4.f; _vy = -_vy; }

    // Paddle bounce
    if (_vy > 0 && _by >= 112.f && _by <= 118.f && _bx >= _px - 2.f && _bx <= _px + PW + 2.f) {
      _vy = -_vy;
      float hit = (_bx - (_px + PW * 0.5f)) / (PW * 0.5f);
      _vx = hit * 110.f;
      AudioFX::click();
    }

    // Brick collision
    int bw = 22, bh = 8, ox = 10, oy = CONTENT_Y + 14;
    int left = 0;
    for (int r = 0; r < ROWS; r++) {
      for (int c = 0; c < COLS; c++) {
        if (!_brick[r][c]) continue;
        left++;
        float rx = (float)(ox + c * bw), ry = (float)(oy + r * bh);
        if (_bx >= rx && _bx <= rx + bw - 2 && _by >= ry && _by <= ry + bh - 2) {
          _brick[r][c] = false;
          _vy = -_vy;
          _score += 10 * (ROWS - r);
          AudioFX::navTick();
          left--;
        }
      }
    }
    if (left == 0) { _won = true; ScoreMgr::submit("breakout", _score); AudioFX::ok(); }
    if (_by > scrH()) {
      _lives--;
      if (_lives <= 0) { _over = true; ScoreMgr::submit("breakout", _score); AudioFX::err(); }
      else { _bx = _px + PW * 0.5f; _by = 104.f; _vy = -82.f; }
    }
    draw();
  }

private:
  static constexpr int ROWS = 4, COLS = 10, PW = 42;
  bool _brick[ROWS][COLS];
  float _px = 96.f, _bx = 120.f, _by = 98.f, _vx = 78.f, _vy = -82.f;
  int _score = 0, _lives = 3;
  bool _over = false, _won = false;

  void draw() {
    const Theme& t = th();
    clearBg();
    uint32_t rcol[ROWS] = {t.danger, t.amber, t.ok, t.primary};
    int bw = 22, bh = 8, ox = 10, oy = CONTENT_Y + 14;
    for (int r = 0; r < ROWS; r++) {
      for (int c = 0; c < COLS; c++) {
        if (_brick[r][c]) CANVAS->fillRoundRect(ox + c * bw, oy + r * bh, bw - 2, bh - 2, 2, rcol[r]);
      }
    }
    CANVAS->fillRoundRect((int)_px, 114, PW, 5, 2, t.primary);
    CANVAS->fillCircle((int)_bx, (int)_by, 3, t.text);
    char fb[40];
    if (_over) snprintf(fb, sizeof(fb), L3("PERDU %d - ENT:Rejouer", "GAME OVER %d - ENT:Retry", "FINE %d - ENT:Rigioca"), _score);
    else if (_won) snprintf(fb, sizeof(fb), L3("BRAVO %d - ENT:Rejouer", "CLEAR %d - ENT:Retry", "VINTA %d - ENT:Rigioca"), _score);
    else snprintf(fb, sizeof(fb), L3("Score: %d  Vies: %d  A/D", "Score: %d  Lives: %d  A/D", "Punti: %d  Vite: %d  A/D"), _score, _lives);
    drawFooterBar(fb, _over ? t.danger : (_won ? t.ok : t.sub));
  }
};

AppBase* createBreakoutApp() { return new BreakoutApp(); }
