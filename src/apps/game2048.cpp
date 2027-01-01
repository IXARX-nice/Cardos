#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include "core/extras.h"
#include <string.h>
#include "core/i18n.h"

// 2048 : grille 4x4, glissement/fusion classique, palette Material par valeur.
class Game2048App : public AppBase {
public:
  const char* title() const override { return "2048"; }
  bool fullscreen() const override { return true; }
  void onEnter() override { reset(); }
  void onUpdate(const InputState& in) override {
    if (_won || _lost) {
      if (in.pEnter) reset();
      draw();
      return;
    }
    bool moved = false;
    if (in.pLeft || in.pressed('a')) moved = move(0);
    else if (in.pRight || in.pressed('d')) moved = move(1);
    else if (in.pUp || in.pressed('w')) moved = move(2);
    else if (in.pDown || in.pressed('s')) moved = move(3);
    if (moved) {
      spawn();
      AudioFX::click();
      if (_g[0][0] == 2048 || _g[0][1] == 2048 || _g[0][2] == 2048 || _g[0][3] == 2048 ||
          _g[1][0] == 2048 || _g[2][0] == 2048 || _g[3][0] == 2048 ||
          _g[3][3] == 2048 || _g[1][3] == 2048 || _g[2][3] == 2048 || _g[3][1] == 2048 || _g[3][2] == 2048 ||
          _g[1][1] == 2048 || _g[1][2] == 2048 || _g[2][1] == 2048 || _g[2][2] == 2048) {
        _won = true;
        ScoreMgr::submit("2048", _score);
        AudioFX::notify();
      }
      if (!canMove()) {
        _lost = true;
        ScoreMgr::submit("2048", _score);
        AudioFX::err();
      }
    }
    draw();
  }

private:
  uint16_t _g[4][4] = {{0}};
  int _score = 0, _best = 0;
  bool _won = false, _lost = false;

  void reset() {
    memset(_g, 0, sizeof(_g));
    _score = 0; _won = _lost = false;
    spawn(); spawn();
  }
  void spawn() {
    int empty[16], n = 0;
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++)
        if (!_g[y][x]) empty[n++] = y * 4 + x;
    if (!n) return;
    int c = empty[random(0, n)];
    _g[c / 4][c % 4] = (random(0, 10) < 1) ? 4 : 2;
  }
  bool canMove() {
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++) {
        if (!_g[y][x]) return true;
        if (x < 3 && _g[y][x] == _g[y][x + 1]) return true;
        if (y < 3 && _g[y][x] == _g[y + 1][x]) return true;
      }
    return false;
  }
  // dir: 0 gauche 1 droite 2 haut 3 bas — compresse une ligne dans le sens vise
  bool slideLine(uint16_t* line) {
    uint16_t a[4] = {line[0], line[1], line[2], line[3]};
    uint16_t b[4] = {0, 0, 0, 0};
    int w = 0;
    for (int i = 0; i < 4; i++) if (a[i]) b[w++] = a[i];
    for (int i = 0; i < 3; i++) {
      if (b[i] && b[i] == b[i + 1]) {
        b[i] *= 2;
        _score += b[i];
        b[i + 1] = 0;
      }
    }
    uint16_t c[4] = {0, 0, 0, 0};
    w = 0;
    for (int i = 0; i < 4; i++) if (b[i]) c[w++] = b[i];
    bool changed = memcmp(a, c, sizeof(a)) != 0;
    memcpy(line, c, sizeof(c));
    return changed;
  }
  bool move(int dir) {
    bool moved = false;
    uint16_t line[4];
    for (int i = 0; i < 4; i++) {
      for (int k = 0; k < 4; k++) {
        switch (dir) {
          case 0: line[k] = _g[i][k]; break;
          case 1: line[k] = _g[i][3 - k]; break;
          case 2: line[k] = _g[k][i]; break;
          default: line[k] = _g[3 - k][i]; break;
        }
      }
      if (slideLine(line)) moved = true;
      for (int k = 0; k < 4; k++) {
        switch (dir) {
          case 0: _g[i][k] = line[k]; break;
          case 1: _g[i][3 - k] = line[k]; break;
          case 2: _g[k][i] = line[k]; break;
          default: _g[3 - k][i] = line[k]; break;
        }
      }
    }
    if (_score > _best) _best = _score;
    return moved;
  }
  uint32_t tileColor(uint16_t v) {
    const Theme& t = th();
    switch (v) {
      case 0: return t.surfaceHigh;
      case 2: return 0xE8E0D0;
      case 4: return 0xEAD9A8;
      case 8: return 0xF5B97E;
      case 16: return 0xF59B6A;
      case 32: return 0xF2837A;
      case 64: return 0xEE6A5E;
      case 128: return 0xF2D57E;
      case 256: return 0xEEDA5F;
      case 512: return 0xB8D95F;
      case 1024: return 0x7FC97F;
      default: return t.accent;
    }
  }
  void draw() {
    const Theme& t = th();
    CANVAS->fillScreen(t.bg);
    CANVAS->setFont(&fonts::FreeSans9pt7b);
    CANVAS->setTextColor(t.text);
    CANVAS->setTextDatum(top_left);
    char buf[40];
    snprintf(buf, sizeof(buf), L3("Score %d", "Score %d", "Punti %d"), _score);
    CANVAS->drawString(buf, 8, 4);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(top_right);
    snprintf(buf, sizeof(buf), L3("Record %d  Esc", "Best %d  Esc", "Record %d  Esc"), _best);
    CANVAS->drawString(buf, scrW() - 8, 6);
    CANVAS->setTextDatum(top_left);
    int cell = 27, gap = 4;
    int total = 4 * cell + 3 * gap;
    int ox = (scrW() - total) / 2, oy = 22;
    CANVAS->fillRoundRect(ox - 5, oy - 5, total + 10, total + 10, 12, t.surface);
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++) {
        int cx = ox + x * (cell + gap), cy = oy + y * (cell + gap);
        uint16_t v = _g[y][x];
        uint32_t col = tileColor(v);
        CANVAS->fillRoundRect(cx, cy, cell, cell, 7, col);
        if (v) {
          CANVAS->setFont(v < 100 ? &fonts::Font4 : &fonts::Font2);
          CANVAS->setTextDatum(middle_center);
          CANVAS->setTextColor(v <= 4 ? 0x4A4234 : 0x101418);
          CANVAS->drawString(String(v), cx + cell / 2, cy + cell / 2 + 1);
          CANVAS->setTextDatum(top_left);
        }
      }
    if (_won || _lost) {
      CANVAS->fillRoundRect(40, 50, 160, 48, 14, t.surfaceHigh);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(_won ? t.ok : t.danger);
      CANVAS->drawString(_won ? L3("2048 atteint !", "2048 reached!", "2048 raggiunto!") : L3("Plus de coups", "No moves left", "Nessuna mossa"), scrW() / 2, 68);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(L3("Entree = rejouer", "Enter = retry", "Invio = rigioca"), scrW() / 2, 84);
      CANVAS->setTextDatum(top_left);
    }
  }
};

AppBase* createGame2048App() { return new Game2048App(); }
