#include "apps/apps.h"
#include "core/ui.h"
#include "core/storage.h"
#include "core/audio.h"
#include <string.h>
#include <vector>
#include "core/i18n.h"

// Emulateur CHIP-8 complet (35 opcodes) : ROM .ch8 depuis /roms sur SD.
// Clavier : rangees 1234 / QWER / ASDF / ZXCV = touches hex 1..F.
class Chip8App : public AppBase {
public:
  const char* title() const override { return "CHIP-8"; }
  bool fullscreen() const override { return true; }
  bool wantsEsc() const override { return _mode == Mode::List; }
  bool wantsTextInput() const override { return _mode == Mode::Game; }

  void onEnter() override { reload(); }
  void onExit() override { freeRom(); }

  void onUpdate(const InputState& in) override {
    if (_mode == Mode::List) {
      int n = (int)_roms.size();
      if (in.pDown && _sel < n - 1) { _sel++; AudioFX::click(); }
      if (in.pUp && _sel > 0) { _sel--; AudioFX::click(); }
      if (in.pEnter && n > 0) loadRom(String(DIR_ROMS) + "/" + _roms[_sel].name);
      drawList();
      return;
    }
    // Mode jeu
    static const char* MAP = "1234qwerasdfzxcv";
    for (int i = 0; i < 16; i++) {
      char c = MAP[i];
      _keys[i] = in.held(c);
    }
    if (in.pEsc) { freeRom(); _mode = Mode::List; reload(); resetInputEdges(); AudioFX::back(); return; }
    uint32_t now = millis();
    // ~600 cycles/s
    for (int cyc = 0; cyc < 10; cyc++) step();
    if (now - _lastTimer >= 17) { // 60 Hz
      _lastTimer = now;
      if (_delay > 0) _delay--;
      if (_sound > 0) {
        _sound--;
        if (millis() - _lastBeep >= 120) {
          _lastBeep = millis();
          AudioFX::toneMidi(76, 90, 1);
        }
      }
    }
    drawGame();
  }

private:
  enum class Mode { List, Game };
  Mode _mode = Mode::List;
  std::vector<FSEntry> _roms;
  int _sel = 0, _scroll = 0;
  uint8_t* _rom = nullptr;
  size_t _romSize = 0;

  // --- etat CHIP-8 ---
  static constexpr int MEM = 4096, W = 64, H = 32;
  uint8_t _mem[MEM];
  uint8_t _gfx[W * H];
  uint8_t _v[16];
  uint16_t _i = 0, _pc = 0x200;
  uint16_t _stack[16];
  uint8_t _sp = 0;
  uint8_t _delay = 0, _sound = 0;
  bool _keys[16] = {false};
  bool _drawFlag = false;
  uint32_t _lastTimer = 0, _lastBeep = 0;
  static const uint8_t FONTSET[80];

  void reload() {
    _roms.clear();
    fs::FS* fs = STO.defaultFs();
    auto all = STO.list(fs, DIR_ROMS);
    for (auto& e : all) if (!e.isDir && STO.hasExt(e.name, ".ch8")) _roms.push_back(e);
    if (_roms.empty() || _sel >= (int)_roms.size()) _sel = 0;
    _scroll = 0;
  }
  void freeRom() {
    if (_rom) { free(_rom); _rom = nullptr; _romSize = 0; }
  }
  void loadRom(const String& path) {
    freeRom();
    File f = STO.defaultFs()->open(path.c_str());
    if (!f) { toast(L3("ROM illisible", "Unreadable ROM", "ROM illeggibile")); AudioFX::err(); return; }
    size_t n = f.size();
    if (n > MEM - 0x200) n = MEM - 0x200;
    _rom = (uint8_t*)malloc(n);
    if (!_rom) { f.close(); return; }
    f.readBytes((char*)_rom, n);
    f.close();
    _romSize = n;
    memset(_mem, 0, sizeof(_mem));
    memcpy(_mem, FONTSET, sizeof(FONTSET));
    memcpy(_mem + 0x200, _rom, n);
    memset(_gfx, 0, sizeof(_gfx));
    memset(_v, 0, sizeof(_v));
    memset(_stack, 0, sizeof(_stack));
    _i = 0; _pc = 0x200; _sp = 0; _delay = _sound = 0;
    _drawFlag = true;
    _mode = Mode::Game;
    toast(String(L3("ROM chargee: ", "ROM loaded: ", "ROM caricata: ")) + path.substring(6));
  }

  void step() {
    if (_pc + 1 >= MEM) return;
    uint16_t op = (_mem[_pc] << 8) | _mem[_pc + 1];
    _pc += 2;
    uint8_t x = (op >> 8) & 0xF, y = (op >> 4) & 0xF;
    uint8_t kk = op & 0xFF;
    uint16_t nnn = op & 0xFFF;
    switch ((op >> 12) & 0xF) {
      case 0x0:
        if (op == 0x00E0) { memset(_gfx, 0, sizeof(_gfx)); _drawFlag = true; }
        else if (op == 0x00EE) { if (_sp > 0) _pc = _stack[--_sp]; }
        break;
      case 0x1: _pc = nnn; break;
      case 0x2:
        if (_sp < 16) _stack[_sp++] = _pc;
        _pc = nnn;
        break;
      case 0x3: if (_v[x] == kk) _pc += 2; break;
      case 0x4: if (_v[x] != kk) _pc += 2; break;
      case 0x5: if (_v[x] == _v[y]) _pc += 2; break;
      case 0x6: _v[x] = kk; break;
      case 0x7: _v[x] += kk; break;
      case 0x8: {
        uint8_t vx = _v[x], vy = _v[y];
        switch (op & 0xF) {
          case 0x0: _v[x] = vy; break;
          case 0x1: _v[x] |= vy; break;
          case 0x2: _v[x] &= vy; break;
          case 0x3: _v[x] ^= vy; break;
          case 0x4: { uint16_t s = vx + vy; _v[x] = (uint8_t)s; _v[0xF] = (s > 0xFF); } break;
          case 0x5: _v[x] = vx - vy; _v[0xF] = (vx >= vy); break;
          case 0x6: _v[x] = vx >> 1; _v[0xF] = vx & 1; break;
          case 0x7: _v[x] = vy - vx; _v[0xF] = (vy >= vx); break;
          case 0xE: _v[x] = vx << 1; _v[0xF] = (vx >> 7) & 1; break;
        }
        (void)vx; (void)vy;
      } break;
      case 0x9: if (_v[x] != _v[y]) _pc += 2; break;
      case 0xA: _i = nnn; break;
      case 0xB: _pc = nnn + _v[0]; break;
      case 0xC: _v[x] = (uint8_t)random(0, 256) & kk; break;
      case 0xD: {
        int height = op & 0xF;
        _v[0xF] = 0;
        for (int row = 0; row < height; row++) {
          uint8_t sprite = _mem[(_i + row) % MEM];
          int yy = (_v[y] + row) % H;
          for (int col = 0; col < 8; col++) {
            int xx = (_v[x] + col) % W;
            if (sprite & (0x80 >> col)) {
              int idx = yy * W + xx;
              if (_gfx[idx]) _v[0xF] = 1;
              _gfx[idx] ^= 1;
            }
          }
        }
        _drawFlag = true;
      } break;
      case 0xE: {
        if (kk == 0x9E) { if (_v[x] < 16 && _keys[_v[x]]) _pc += 2; }
        else if (kk == 0xA1) { if (_v[x] >= 16 || !_keys[_v[x]]) _pc += 2; }
      } break;
      case 0xF: {
        switch (kk) {
          case 0x07: _v[x] = _delay; break;
          case 0x0A: {
            int found = -1;
            for (int i = 0; i < 16; i++) if (_keys[i]) found = i;
            if (found >= 0) { _v[x] = (uint8_t)found; }
            else _pc -= 2; // bloque en attente d'une touche
          } break;
          case 0x15: _delay = _v[x]; break;
          case 0x18: _sound = _v[x]; break;
          case 0x1E: _i += _v[x]; break;
          case 0x29: _i = (_v[x] & 0xF) * 5; break;
          case 0x33: {
            uint8_t val = _v[x];
            _mem[_i % MEM] = val / 100;
            _mem[(_i + 1) % MEM] = (val / 10) % 10;
            _mem[(_i + 2) % MEM] = val % 10;
          } break;
          case 0x55: for (int i = 0; i <= x; i++) _mem[(_i + i) % MEM] = _v[i]; break;
          case 0x65: for (int i = 0; i <= x; i++) _v[i] = _mem[(_i + i) % MEM]; break;
          default: break;
        }
      } break;
      default: break;
    }
  }

  void drawList() {
    const Theme& t = th();
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(top_left);
    CANVAS->drawString(String(DIR_ROMS) + L3(" (.ch8) - Entree jouer", " (.ch8) - Enter to play", " (.ch8) - Invio gioca"), 6, CONTENT_Y + 1);
    CANVAS->setTextDatum(top_left);
    std::vector<String> labels;
    for (auto& e : _roms) labels.push_back(e.name + "  " + STO.fmtSize(e.size));
    if (labels.empty()) labels.push_back(L3("(aucune ROM - copiez des .ch8)", "(no ROM - copy .ch8 files)", "(nessuna ROM - copia .ch8)"));
    _scroll = drawMenuList(4, CONTENT_Y + 13, scrW() - 8, 13, labels, _sel, _scroll, t.primaryContainer, 14);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(bottom_left);
    drawFooterBar(L3("1234 QWER ASDF ZXCV  ENT:Lancer", "1234 QWER ASDF ZXCV  ENT:Run", "1234 QWER ASDF ZXCV  ENT:Avvia"));
    CANVAS->setTextDatum(top_left);
  }

  void drawGame() {
    const Theme& t = th();
    CANVAS->fillScreen(t.bg);
    int cell = 3;
    int ox = (scrW() - W * cell) / 2, oy = 14;
    CANVAS->fillRoundRect(ox - 4, oy - 4, W * cell + 8, H * cell + 8, 8, t.surface);
    for (int yy = 0; yy < H; yy++)
      for (int xx = 0; xx < W; xx++)
        if (_gfx[yy * W + xx]) CANVAS->fillRect(ox + xx * cell, oy + yy * cell, cell - 1, cell - 1, t.accent);
    _drawFlag = false;
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(bottom_center);
    drawFooterBar("ESC:ROMs  1234/QWER/ASDF/ZXCV");
    CANVAS->setTextDatum(top_left);
  }
};

const uint8_t Chip8App::FONTSET[80] = {
  0xF0,0x90,0x90,0x90,0xF0,  // 0
  0x20,0x60,0x20,0x20,0x70,  // 1
  0xF0,0x10,0xF0,0x80,0xF0,  // 2
  0xF0,0x10,0xF0,0x10,0xF0,  // 3
  0x90,0x90,0xF0,0x10,0x10,  // 4
  0xF0,0x80,0xF0,0x10,0xF0,  // 5
  0xF0,0x80,0xF0,0x90,0xF0,  // 6
  0xF0,0x10,0x20,0x40,0x40,  // 7
  0xF0,0x90,0xF0,0x90,0xF0,  // 8
  0xF0,0x90,0xF0,0x10,0xF0,  // 9
  0xF0,0x90,0xF0,0x90,0x90,  // A
  0xE0,0x90,0xE0,0x90,0xE0,  // B
  0xF0,0x80,0x80,0x80,0xF0,  // C
  0xE0,0x90,0x90,0x90,0xE0,  // D
  0xF0,0x80,0xF0,0x80,0xF0,  // E
  0xF0,0x80,0xF0,0x80,0x80,  // F
};

AppBase* createChip8App() { return new Chip8App(); }
