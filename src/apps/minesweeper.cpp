#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/audio.h"
#include "core/extras.h"
#include <esp_system.h>
#include <stdio.h>

class MinesweeperApp : public AppBase {
public:
  const char* title() const override { return L3("Demineur", "Mines", "Prato"); }
  bool wantsEsc() const override { return true; }

  void onEnter() override { reset(); }

  void reset() {
    memset(_mine, 0, sizeof(_mine));
    memset(_open, 0, sizeof(_open));
    memset(_flag, 0, sizeof(_flag));
    int placed = 0;
    while (placed < MINES) {
      int x = esp_random() % W;
      int y = esp_random() % H;
      if (!_mine[y][x]) { _mine[y][x] = true; placed++; }
    }
    _cx = W / 2; _cy = H / 2;
    _dead = false; _won = false;
    _t0 = millis();
  }

  int countAdj(int x, int y) const {
    int c = 0;
    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
      int nx = x + dx, ny = y + dy;
      if (nx >= 0 && nx < W && ny >= 0 && ny < H && _mine[ny][nx]) c++;
    }
    return c;
  }

  void flood(int x, int y) {
    if (x < 0 || x >= W || y < 0 || y >= H || _open[y][x] || _flag[y][x]) return;
    _open[y][x] = true;
    if (countAdj(x, y) == 0) {
      for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
        if (dx || dy) flood(x + dx, y + dy);
      }
    }
  }

  void checkWin() {
    int closed = 0;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (!_open[y][x]) closed++;
    if (closed == MINES && !_dead) {
      _won = true;
      int sec = (int)((millis() - _t0) / 1000);
      int score = max(10, 500 - sec * 2);
      ScoreMgr::submit("mines", score);
      AudioFX::ok();
    }
  }

  void onUpdate(const InputState& in) override {
    if (_dead || _won) {
      if (in.pEnter || in.pSpace) { reset(); AudioFX::click(); }
      draw();
      return;
    }
    if (in.pLeft && _cx > 0) { _cx--; AudioFX::navTick(); }
    if (in.pRight && _cx + 1 < W) { _cx++; AudioFX::navTick(); }
    if (in.pUp && _cy > 0) { _cy--; AudioFX::navTick(); }
    if (in.pDown && _cy + 1 < H) { _cy++; AudioFX::navTick(); }
    if (in.pressed('f') || in.pSpace) {
      if (!_open[_cy][_cx]) { _flag[_cy][_cx] = !_flag[_cy][_cx]; AudioFX::click(); }
    }
    if (in.pEnter) {
      if (!_flag[_cy][_cx]) {
        if (_mine[_cy][_cx]) { _dead = true; _open[_cy][_cx] = true; AudioFX::err(); }
        else { flood(_cx, _cy); checkWin(); AudioFX::navTick(); }
      }
    }
    draw();
  }

private:
  static constexpr int W = 12, H = 6, MINES = 10;
  bool _mine[H][W], _open[H][W], _flag[H][W];
  int _cx = 0, _cy = 0;
  bool _dead = false, _won = false;
  uint32_t _t0 = 0;

  void draw() {
    const Theme& t = th();
    clearBg();
    int cw = 18, ch = 15, ox = (scrW() - W * cw) / 2, oy = CONTENT_Y + 4;
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < W; x++) {
        int px = ox + x * cw, py = oy + y * ch;
        uint32_t bg = _open[y][x] ? t.surfaceContainerLowest : t.surfaceContainerHigh;
        if ((_dead || _won) && _mine[y][x]) bg = _dead ? t.danger : t.ok;
        CANVAS->fillRoundRect(px + 1, py + 1, cw - 2, ch - 2, 2, bg);
        if (x == _cx && y == _cy && !_dead && !_won) {
          CANVAS->drawRoundRect(px, py, cw, ch, 3, t.primary);
        }
        CANVAS->setFont(&fonts::Font0);
        CANVAS->setTextDatum(middle_center);
        if (_open[y][x] && !_mine[y][x]) {
          int adj = countAdj(x, y);
          if (adj > 0) {
            char nb[3]; snprintf(nb, sizeof(nb), "%d", adj);
            CANVAS->setTextColor(adj == 1 ? t.primary : (adj == 2 ? t.ok : t.danger));
            CANVAS->drawString(nb, px + cw / 2, py + ch / 2);
          }
        } else if (_flag[y][x]) {
          CANVAS->setTextColor(t.amber);
          CANVAS->drawString("F", px + cw / 2, py + ch / 2);
        }
      }
    }
    CANVAS->setTextDatum(top_left);
    if (_dead) drawFooterBar(L3("PERDU ! ENT:Rejouer", "BOOM! ENT:Retry", "PERSO! ENT:Rigioca"), t.danger);
    else if (_won) drawFooterBar(L3("GAGNE ! ENT:Rejouer", "WIN! ENT:Retry", "VINTA! ENT:Rigioca"), t.ok);
    else drawFooterBar(L3("ENT:Creuser  f/SPC:Drapeau", "ENT:Dig  f/SPC:Flag", "ENT:Scava  f/SPC:Band."));
  }
};

AppBase* createMinesweeperApp() { return new MinesweeperApp(); }
