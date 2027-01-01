#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include "core/extras.h"
#include <vector>
#include "core/i18n.h"

// Snake Material : particules, accelere progressivement, sons synthe.
class SnakeApp : public AppBase {
public:
  const char* title() const override { return "Snake"; }
  bool fullscreen() const override { return true; }
  void onEnter() override { reset(); }
  void onUpdate(const InputState& in) override {
    if (_over) {
      if (in.pEnter) reset();
      draw();
      return;
    }
    if (in.pUp && _dir.y != 1) _next = {0, -1};
    else if (in.pDown && _dir.y != -1) _next = {0, 1};
    else if (in.pLeft && _dir.x != 1) _next = {-1, 0};
    else if (in.pRight && _dir.x != -1) _next = {1, 0};
    if (in.held('w') && _dir.y != 1) _next = {0, -1};
    if (in.held('s') && _dir.y != -1) _next = {0, 1};
    if (in.held('a') && _dir.x != 1) _next = {-1, 0};
    if (in.held('d') && _dir.x != -1) _next = {1, 0};
    uint32_t now = millis();
    if (now - _lastMove >= _speedMs) {
      _lastMove = now;
      step();
    }
    updateParticles();
    draw();
  }

private:
  struct Pt { int x, y; };
  struct Particle { float x, y, vx, vy; int life; uint32_t col; };
  static constexpr int COLS = 38, ROWS = 18, CELL = 6;
  static constexpr int OX = (240 - COLS * CELL) / 2, OY = 26;
  std::vector<Pt> _snake;
  Pt _dir{1, 0}, _next{1, 0}, _food{0, 0};
  int _score = 0;
  uint32_t _speedMs = 130, _lastMove = 0;
  bool _over = false;
  std::vector<Particle> _parts;

  void reset() {
    _snake = {{10, 9}, {9, 9}, {8, 9}, {7, 9}};
    _dir = _next = {1, 0};
    _score = 0;
    _speedMs = 130;
    _over = false;
    _parts.clear();
    placeFood();
    _lastMove = millis();
  }
  void placeFood() {
    for (int tries = 0; tries < 256; tries++) {
      _food = {(int)random(COLS), (int)random(ROWS)};
      bool on = false;
      for (auto& p : _snake) if (p.x == _food.x && p.y == _food.y) { on = true; break; }
      if (!on) return;
    }
    for (int y = 0; y < ROWS; y++)
      for (int x = 0; x < COLS; x++) {
        bool on = false;
        for (auto& p : _snake) if (p.x == x && p.y == y) { on = true; break; }
        if (!on) { _food = {x, y}; return; }
      }
  }
  void burst(int gx, int gy, uint32_t col) {
    for (int i = 0; i < 14; i++) {
      Particle p;
      p.x = OX + gx * CELL + CELL / 2;
      p.y = OY + gy * CELL + CELL / 2;
      float a = random(0, 628) / 100.f;
      float sp = 0.4f + random(0, 100) / 100.f;
      p.vx = cosf(a) * sp; p.vy = sinf(a) * sp;
      p.life = 14 + random(0, 10);
      p.col = col;
      _parts.push_back(p);
    }
  }
  void step() {
    _dir = _next;
    Pt head = {_snake[0].x + _dir.x, _snake[0].y + _dir.y};
    if (head.x < 0 || head.y < 0 || head.x >= COLS || head.y >= ROWS) { die(); return; }
    for (auto& p : _snake) if (p.x == head.x && p.y == head.y) { die(); return; }
    _snake.insert(_snake.begin(), head);
    if (head.x == _food.x && head.y == _food.y) {
      _score += 10;
      burst(head.x, head.y, th().accent);
      AudioFX::toneMidi(72 + min(12, _score / 50), 70, 0);
      if (_speedMs > 55) _speedMs -= 3;
      placeFood();
    } else {
      _snake.pop_back();
    }
  }
  void die() {
    _over = true;
    ScoreMgr::submit("snake", _score);
    burst(_snake[0].x, _snake[0].y, th().danger);
    AudioFX::err();
  }
  void updateParticles() {
    for (size_t i = 0; i < _parts.size();) {
      auto& p = _parts[i];
      p.x += p.vx; p.y += p.vy; p.vy += 0.03f; p.life--;
      if (p.life <= 0) { _parts.erase(_parts.begin() + i); continue; }
      i++;
    }
  }
  void draw() {
    const Theme& t = th();
    CANVAS->fillScreen(t.bg);
    CANVAS->fillRoundRect(OX - 3, OY - 3, COLS * CELL + 6, ROWS * CELL + 6, 10, t.surface);
    // pomme
    int fx = OX + _food.x * CELL, fy = OY + _food.y * CELL;
    float pulse = 1.f + 0.15f * sinf(millis() / 180.f);
    CANVAS->fillCircle(fx + CELL / 2, fy + CELL / 2 + 1, (int)(CELL * pulse / 1.6f), t.danger);
    CANVAS->drawLine(fx + CELL / 2, fy, fx + CELL / 2 + 2, fy - 2, t.ok);
    // serpent
    for (size_t i = 0; i < _snake.size(); i++) {
      int x = OX + _snake[i].x * CELL, y = OY + _snake[i].y * CELL;
      float denom = _snake.size() > 1 ? (float)(_snake.size() - 1) : 1.f;
      uint32_t col = mixColor(t.accent, t.secondary, (float)i / denom);
      CANVAS->fillRoundRect(x, y, CELL - 1, CELL - 1, 2, col);
      if (i == 0) {
        CANVAS->fillCircle(x + 3, y + 3, 1, 0x101418);
      }
    }
    for (auto& p : _parts) CANVAS->fillCircle((int)p.x, (int)p.y, 1, p.col);
    CANVAS->setFont(&fonts::FreeSans9pt7b);
    CANVAS->setTextColor(t.text);
    CANVAS->setTextDatum(top_left);
    char buf[32];
    snprintf(buf, sizeof(buf), L3("Score %d", "Score %d", "Punti %d"), _score);
    CANVAS->drawString(buf, 8, 4);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(top_right);
    CANVAS->drawString(L3("Esc=Quitter", "Esc=Exit", "Esc=Esci"), scrW() - 8, 6);
    CANVAS->setTextDatum(top_left);
    if (_over) {
      CANVAS->fillRoundRect(45, 48, 150, 44, 14, t.surfaceHigh);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.danger);
      CANVAS->drawString(L3("Partie terminee", "Game Over", "Fine partita"), scrW() / 2, 64);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      char b2[40];
      snprintf(b2, sizeof(b2), L3("Score: %d - Entree rejouer", "Score: %d - Enter retry", "Punti: %d - Invio rigioca"), _score);
      CANVAS->drawString(b2, scrW() / 2, 80);
      CANVAS->setTextDatum(top_left);
    }
  }
};

AppBase* createSnakeApp() { return new SnakeApp(); }
