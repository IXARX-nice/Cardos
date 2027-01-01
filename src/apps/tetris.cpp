#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include "core/extras.h"
#include <string.h>
#include <stdio.h>
#include "core/i18n.h"

// Tetris Material You : plateau 10x20 centre (CELL=6, 60x120 px)
// Panneaux gauche (controles) et droit (SCORE/LIGNES/NIVEAU/SUIVANT) espaces proprement.
class TetrisApp : public AppBase {
public:
  const char* title() const override { return "Tetris"; }
  bool fullscreen() const override { return true; }

  void onEnter() override { reset(); }

  void onUpdate(const InputState& in) override {
    if (_over) {
      if (in.pEnter || in.pSpace) reset();
      draw();
      return;
    }
    uint32_t now = millis();
    if (in.pLeft) { tryMove(-1, 0); _moveCd = now + 95; }
    else if (in.pRight) { tryMove(1, 0); _moveCd = now + 95; }
    else if (now >= _moveCd) {
      if (in.held('a') || in.held(',')) { tryMove(-1, 0); _moveCd = now + 75; }
      else if (in.held('d') || in.held('/')) { tryMove(1, 0); _moveCd = now + 75; }
    }
    if (in.pUp || in.pEnter) rotate();
    if (in.pSpace) hardDrop();
    bool soft = in.pDown || in.held('s') || in.held('.');
    uint32_t interval = soft ? 45 : (uint32_t)max(60, 700 - (_level - 1) * 55);
    if (now - _lastDrop >= interval) {
      _lastDrop = now;
      if (!tryMove(0, 1)) lockPiece();
    }
    draw();
  }

private:
  static constexpr int W8 = 10, H8 = 20, CELL = 6;
  static constexpr int BOARD_W = W8 * CELL;  // 60
  static constexpr int BOARD_H = H8 * CELL;  // 120
  static constexpr int OX = (240 - BOARD_W) / 2; // 90
  static constexpr int OY = (135 - BOARD_H) / 2; // 7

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
    if (!collides(_piece, _px + dx, _py + dy)) {
      _px += dx; _py += dy;
      return true;
    }
    return false;
  }

  void rotate() {
    uint8_t r[4][4] = {};
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++)
        r[x][3 - y] = _piece[y][x];
    if (!collides(r, _px, _py)) { memcpy(_piece, r, 16); AudioFX::click(); }
    else if (!collides(r, _px - 1, _py)) { memcpy(_piece, r, 16); _px--; AudioFX::click(); }
    else if (!collides(r, _px + 1, _py)) { memcpy(_piece, r, 16); _px++; AudioFX::click(); }
  }

  void hardDrop() {
    while (tryMove(0, 1)) _score += 2;
    lockPiece();
    AudioFX::click();
  }

  void spawn() {
    _ptype = _nextType;
    _nextType = random(0, 7);
    makePiece(_ptype, _piece);
    _px = 3; _py = -1;
    if (collides(_piece, _px, _py + 1)) {
      _over = true;
      ScoreMgr::submit("tetris", _score);
      AudioFX::err();
    }
  }

  void lockPiece() {
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++) {
        if (!_piece[y][x]) continue;
        int bx = _px + x, by = _py + y;
        if (by >= 0 && by < H8 && bx >= 0 && bx < W8) _board[by][bx] = (uint8_t)(_ptype + 1);
      }
    clearLines();
    spawn();
  }

  void clearLines() {
    int cleared = 0;
    for (int y = H8 - 1; y >= 0; y--) {
      bool full = true;
      for (int x = 0; x < W8; x++) if (!_board[y][x]) { full = false; break; }
      if (full) {
        cleared++;
        for (int yy = y; yy > 0; yy--) memcpy(_board[yy], _board[yy - 1], W8);
        memset(_board[0], 0, W8);
        y++;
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
    _lastDrop = millis();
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
        if (p[y][x]) CANVAS->fillRoundRect(ox + x * 7, oy + y * 7, 6, 6, 1, PCOLORS[_nextType]);
  }

  void draw() {
    const Theme& t = th();
    CANVAS->fillScreen(t.surfaceContainerLowest);

    // Carte gauche : controles (x = 8..80)
    cardOutlined(8, 12, 72, 110, t.surfaceContainer, t.outlineVariant, Shape::CARD);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextDatum(top_left);
    CANVAS->setTextColor(t.primary);
    CANVAS->drawString("TETRIS", 14, 18);
    CANVAS->drawFastHLine(14, 30, 60, t.outlineVariant);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("A / D", 14, 36);
    CANVAS->drawString(L3("Bouger", "Move", "Muovi"), 14, 46);
    CANVAS->drawString("W / ENT", 14, 60);
    CANVAS->drawString(L3("Tourner", "Rotate", "Ruota"), 14, 70);
    CANVAS->drawString(L3("S : Vite", "S : Fast", "S : Giu"), 14, 84);
    CANVAS->drawString("SPC:Drop", 14, 96);
    CANVAS->drawString(L3("ESC:Quit", "ESC:Exit", "ESC:Esci"), 14, 108);

    // Plateau central (x = 86..154, y = 3..131)
    cardOutlined(OX - 4, OY - 4, BOARD_W + 8, BOARD_H + 8,
                 t.surfaceContainerLow, t.primary, Shape::CARD);
    // Grille subtile
    for (int y = 1; y < H8; y++)
      CANVAS->drawFastHLine(OX, OY + y * CELL - 1, BOARD_W, t.surfaceContainer);

    for (int y = 0; y < H8; y++)
      for (int x = 0; x < W8; x++)
        if (_board[y][x]) cell(x, y, PCOLORS[_board[y][x] - 1]);

    // Piece fantome
    int gy = _py;
    while (!collides(_piece, _px, gy + 1)) gy++;
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++)
        if (_piece[y][x] && gy + y >= 0 && gy + y < H8)
          CANVAS->drawRoundRect(OX + (_px + x) * CELL, OY + (gy + y) * CELL,
                                CELL - 1, CELL - 1, 1,
                                mixColor(PCOLORS[_ptype], t.surfaceContainerLow, 0.45f));

    // Piece active
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 4; x++)
        if (_piece[y][x] && _py + y >= 0 && _py + y < H8)
          cell(_px + x, _py + y, PCOLORS[_ptype]);

    // Carte droite : stats (x = 160..232)
    int rx = OX + BOARD_W + 10;
    int rw = scrW() - rx - 8;
    cardOutlined(rx, 12, rw, 110, t.surfaceContainer, t.outlineVariant, Shape::CARD);
    char b[16];
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextDatum(top_center);
    int rcx = rx + rw / 2;

    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(L3("SCORE", "SCORE", "PUNTI"), rcx, 17);
    snprintf(b, sizeof(b), "%d", _score);
    CANVAS->setTextColor(t.primary);
    CANVAS->drawString(b, rcx, 28);

    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(L3("LIGNES", "LINES", "LINEE"), rcx, 44);
    snprintf(b, sizeof(b), "%d", _lines);
    CANVAS->setTextColor(t.text);
    CANVAS->drawString(b, rcx, 55);

    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(L3("NIVEAU", "LEVEL", "LIVELLO"), rcx, 70);
    snprintf(b, sizeof(b), "%d", _level);
    CANVAS->setTextColor(t.text);
    CANVAS->drawString(b, rcx, 81);

    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(L3("SUIVANT", "NEXT", "PROSS."), rcx, 95);
    drawNextPiece(rx + (rw - 28) / 2, 105);
    CANVAS->setTextDatum(top_left);

    if (_over) {
      CANVAS->fillRoundRect(42, 44, 156, 48, Shape::SHEET, t.surfaceContainerHighest);
      CANVAS->drawRoundRect(42, 44, 156, 48, Shape::SHEET, t.danger);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.danger);
      CANVAS->drawString("Game Over", scrW() / 2, 60);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      char gb[40];
      snprintf(gb, sizeof(gb), L3("Score %d - ENT rejouer", "Score %d - ENT retry", "Punti %d - ENT rigioca"), _score);
      CANVAS->drawString(gb, scrW() / 2, 78);
      CANVAS->setTextDatum(top_left);
    }
  }
};

const char* TetrisApp::SHAPES[7] = {
  "....####........",
  ".##..##.........",
  ".##.##..........",
  "##...##.........",
  "#...###.........",
  "...#.###........",
  ".#..###.........",
};
const uint32_t TetrisApp::PCOLORS[7] = {
  0x4FC3F7, 0xFFF176, 0x81C995, 0xF28B82, 0x8AB4F8, 0xFFAB91, 0xCE93D8
};

AppBase* createTetrisApp() { return new TetrisApp(); }
