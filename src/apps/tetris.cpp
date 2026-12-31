#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include <string.h>

// Tetris simplifie : plateau 10x20 (cellule 5 px), 7 tetrominos, rotation naive,
// chute acceleree par niveau, score et ligne suivante affichee.
class TetrisApp : public AppBase {
public:
  const char* title() const override { return "Tetris"; }
  bool fullscreen() const override { return true; }
  void onEnter() override { reset(); }
  void onUpdate(const InputState& in) override {
    if (_over) {
      if (in.pEnter) reset();
      draw();
      return;
    }
    uint32_t now = millis();
    if (in.pLeft) { tryMove(-1, 0); _moveCd = now + 90; }
    else if (in.pRight) { tryMove(1, 0); _moveCd = now + 90; }
    else if (now >= _moveCd) {
      if (in.held('a')) { tryMove(-1, 0); _moveCd = now + 75; }
      else if (in.held('d')) { tryMove(1, 0); _moveCd = now + 75; }
    }
    if (in.pUp || in.pEnter) rotate();
    if (in.pSpace) hardDrop();
    bool soft = in.pDown || in.held('s');
    uint32_t interval = soft ? 45 : (uint32_t)(700 - (_level - 1) * 55);
    if (_level > 12) interval = 60;
    if (now - _lastDrop >= interval) {
      _lastDrop = now;
      if (!tryMove(0, 1)) lockPiece();
    }
    draw();
  }

private:
  static constexpr int W8 = 10, H8 = 20, CELL = 5;
  static constexpr int OX = 62, OY = 6;
  // pieces : matrices 4x4 en chaines de 16
  static const char* SHAPES[7];
  static const uint32_t PCOLORS[7];
  uint8_t _board[H8][W8];
  uint8_t _piece[4][4];
  int _ptype = 0, _px = 3, _py = 0;
  int _nextType = 0;
  int _score = 0, _lines = 0, _level = 1;
  uint32_t _lastDrop = 0, _moveCd = 0;
  bool _over = false;

  static void makePiece(int type, uint8_t out[4][4]) {
    const char* s = SHAPES[type];
    for (int i = 0; i < 16; i++) out[i / 4][i % 4] = (s[i] == '#') ? 1 : 0;
  }
  bool collides(const uint8_t p[4][4], int px, int py) {
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++) {
        if (!p[y][x]) continue;
        int bx = px + x, by = py + y;
        if (bx < 0 || bx >= W8 || by >= H8) return true;
        if (by >= 0 && _board[by][bx]) return true;
      }
    return false;
  }
  bool tryMove(int dx, int dy) {
    if (collides(_piece, _px + dx, _py + dy)) return false;
    _px += dx; _py += dy;
    return true;
  }
  void rotate() {
    uint8_t r[4][4];
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++) r[x][3 - y] = _piece[y][x];
    if (!collides(r, _px, _py)) {
      memcpy(_piece, r, sizeof(r));
      AudioFX::click();
    }
  }
  void hardDrop() {
    while (tryMove(0, 1)) { /* chute */ }
    lockPiece();
    AudioFX::toneMidi(50, 80, 1);
  }
  void spawn() {
    _ptype = _nextType;
    _nextType = random(0, 7);
    makePiece(_ptype, _piece);
    _px = 3; _py = 0;
    _lastDrop = millis();
    if (collides(_piece, _px, _py)) {
      _over = true;
      AudioFX::err();
    }
  }
  void lockPiece() {
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++) {
        if (!_piece[y][x]) continue;
        int bx = _px + x, by = _py + y;
        if (by >= 0 && by < H8 && bx >= 0 && bx < W8) _board[by][bx] = _ptype + 1;
      }
    AudioFX::toneMidi(58, 50, 0);
    clearLines();
    spawn();
  }
  void clearLines() {
    int cleared = 0;
    for (int y = H8 - 1; y >= 0; y--) {
      bool full = true;
      for (int x = 0; x < W8; x++) if (!_board[y][x]) full = false;
      if (full) {
        cleared++;
        for (int yy = y; yy > 0; yy--) memcpy(_board[yy], _board[yy - 1], W8);
        memset(_board[0], 0, W8);
        y++; // re-examine la ligne courante
      }
    }
    if (cleared) {
      static const int pts[5] = {0, 100, 300, 500, 800};
      _score += pts[min(cleared, 4)] * _level;
      _lines += cleared;
      _level = 1 + _lines / 10;
      AudioFX::notify();
    }
  }
  void reset() {
    memset(_board, 0, sizeof(_board));
    _score = _lines = 0;
    _level = 1;
    _over = false;
    _nextType = random(0, 7);
    spawn();
  }
  void cell(int gx, int gy, uint32_t col) {
    CANVAS->fillRoundRect(OX + gx * CELL, OY + gy * CELL, CELL - 1, CELL - 1, 1, col);
  }
  void drawNextPiece(int ox, int oy) {
    uint8_t p[4][4];
    makePiece(_nextType, p);
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++)
        if (p[y][x]) CANVAS->fillRoundRect(ox + x * 6, oy + y * 6, 5, 5, 1, PCOLORS[_nextType]);
  }
  void draw() {
    const Theme& t = th();
    CANVAS->fillScreen(t.bg);
    CANVAS->fillRoundRect(OX - 4, OY - 4, W8 * CELL + 8, H8 * CELL + 8, 10, t.surface);
    for (int y = 0; y < H8; y++)
      for (int x = 0; x < W8; x++)
        if (_board[y][x]) cell(x, y, PCOLORS[_board[y][x] - 1]);
    // fantome
    int gy = _py;
    while (!collides(_piece, _px, gy + 1)) gy++;
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++)
        if (_piece[y][x] && gy + y < H8)
          CANVAS->drawRoundRect(OX + (_px + x) * CELL, OY + (gy + y) * CELL, CELL - 1, CELL - 1, 1,
                                mixColor(PCOLORS[_ptype], t.bg, 0.3f));
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++)
        if (_piece[y][x] && _py + y >= 0 && _py + y < H8) cell(_px + x, _py + y, PCOLORS[_ptype]);
    // panneau lateral
    int px = OX + W8 * CELL + 16;
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(top_left);
    CANVAS->drawString("SCORE", px, 10);
    CANVAS->setTextFont(&fonts::FreeSans9pt7b);
    CANVAS->setTextColor(t.text);
    CANVAS->drawString(String(_score), px, 20);
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("LIGNES", px, 42);
    CANVAS->setTextColor(t.text);
    CANVAS->drawString(String(_lines), px, 52);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("NIVEAU", px, 68);
    CANVAS->setTextColor(t.text);
    CANVAS->drawString(String(_level), px, 78);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("SUIVANT", px, 94);
    drawNextPiece(px, 104);
    // aide gauche
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("G/D", 8, 30);
    CANVAS->drawString("Haut=Rot.", 8, 42);
    CANVAS->drawString("Bas=Rapide", 8, 54);
    CANVAS->drawString("Espace=Drop", 8, 66);
    CANVAS->drawString("Esc", 8, 78);
    CANVAS->setTextDatum(top_left);
    if (_over) {
      CANVAS->fillRoundRect(45, 48, 150, 44, 14, t.surfaceHigh);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.danger);
      CANVAS->drawString("Game Over", scrW() / 2, 64);
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      char b[40];
      snprintf(b, sizeof(b), "Score %d — Entree", _score);
      CANVAS->drawString(b, scrW() / 2, 80);
      CANVAS->setTextDatum(top_left);
    }
  }
};

const char* TetrisApp::SHAPES[7] = {
  "....####........", // I : .... / #### / .... / ....
  ".##..##.........", // O : .##. / .##. / .... / ....
  ".##.##..........", // S : .##. / ##.. / .... / ....
  "##...##.........", // Z : ##.. / .##. / .... / ....
  "#...###.........", // J : #... / ###. / .... / ....
  "...#.###........", // L : ...# / .### / .... / ....
  ".#..###.........", // T : .#.. / ###. / .... / ....
};

const uint32_t TetrisApp::PCOLORS[7] = {0x4FC3F7, 0xFFF176, 0x81C995, 0xF28B82, 0x8AB4F8, 0xFFAB91, 0xCE93D8};

AppBase* createTetrisApp() { return new TetrisApp(); }
