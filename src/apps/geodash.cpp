#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include "core/extras.h"
#include "core/logic.h"
#include <Preferences.h>
#include <math.h>
#include <stdio.h>
#include "core/i18n.h"

// GeoDash : runner rythmique inspire de Geometry Dash (60 FPS, zero alloc dans draw())
// - Cube rotatif avec trainee lumineuse
// - Coyote time + jump buffering (gameplay nerveux et juste)
// - Piques, doubles piques, plateformes, pads de saut, portails de vitesse
// - Pourcentage de progression + meilleur score sauvegarde en NVS
class GeoDashApp : public AppBase {
public:
  const char* title() const override { return "GeoDash"; }
  bool fullscreen() const override { return true; }

  void onEnter() override {
    loadBest();
    reset();
  }

  void onUpdate(const InputState& in) override {
    uint32_t dtMs = in.dtMs;
    if (dtMs > 40) dtMs = 40;
    float dt = dtMs * 0.001f;

    bool jumpPressed = in.pSpace || in.pUp || in.pEnter;
    bool jumpHeld = in.space || in.up || in.enter || in.held('w');

    if (_state == 0) {
      if (jumpPressed) {
        _state = 1;
        _bufferMs = 110;
        AudioFX::ok();
      }
      draw();
      return;
    }

    if (_state == 2) {
      _crashTimer += dt;
      if ((jumpPressed || in.pEnter) && _crashTimer > 0.25f) {
        reset();
        _state = 1;
        AudioFX::click();
      }
      draw();
      return;
    }

    if (_state == 3) {
      if (jumpPressed) {
        reset();
        _state = 1;
        AudioFX::ok();
      }
      draw();
      return;
    }

    // Jump buffer & coyote time
    if (jumpPressed || jumpHeld) _bufferMs = 110;
    else if (_bufferMs > dtMs) _bufferMs -= dtMs;
    else _bufferMs = 0;

    if (_onGround) _coyoteMs = 85;
    else if (_coyoteMs > dtMs) _coyoteMs -= dtMs;
    else _coyoteMs = 0;

    if (CardLogic::geoCanJump(_onGround, _coyoteMs, _bufferMs)) {
      _vy = -238.f;
      _onGround = false;
      _coyoteMs = 0;
      _bufferMs = 0;
      AudioFX::toneMidi(72, 35, 0);
    }

    // Deplacement horizontal
    _x += _speed * dt;
    // Gravite
    float prevBottom = _y + CUBE_SZ;
    _vy += 760.f * dt;
    if (_vy > 360.f) _vy = 360.f;
    _y += _vy * dt;
    _onGround = false;

    // Collision sol
    if (_y + CUBE_SZ >= GROUND_Y) {
      _y = GROUND_Y - CUBE_SZ;
      _vy = 0;
      _onGround = true;
    }

    // Rotation du cube
    if (_onGround) {
      float snap = roundf(_angle / 90.f) * 90.f;
      _angle += (snap - _angle) * min(1.f, dt * 18.f);
    } else {
      _angle += 360.f * dt * (_speed / 128.f);
    }

    // Trainee
    _trail[_trailHead] = {_x, _y};
    _trailHead = (_trailHead + 1) % TRAIL_LEN;

    // Obstacles
    const float px0 = _x + 3.f, px1 = _x + CUBE_SZ - 3.f;
    const float py0 = _y + 2.f, py1 = _y + CUBE_SZ;
    for (int i = 0; i < OBS_COUNT; i++) {
      const Obs& o = _level[i];
      if (o.x + o.w < _x - 10.f || o.x > _x + 40.f) continue;

      if (o.kind == 0) {
        // Pique (hitbox indulgente)
        float sx0 = o.x + 3.f, sx1 = o.x + o.w - 3.f;
        float sy0 = o.y + 4.f, sy1 = o.y + o.h;
        if (px1 > sx0 && px0 < sx1 && py1 > sy0 && py0 < sy1) {
          crash();
          return;
        }
      } else if (o.kind == 1) {
        // Plateforme / bloc solide
        if (px1 > o.x && px0 < o.x + o.w && py1 > o.y && py0 < o.y + o.h) {
          if (prevBottom <= o.y + 5.f && _vy >= 0.f) {
            _y = o.y - CUBE_SZ;
            _vy = 0.f;
            _onGround = true;
          } else {
            crash();
            return;
          }
        }
      } else if (o.kind == 2) {
        // Jump pad (propulsion jaune)
        if (px1 > o.x && px0 < o.x + o.w && py1 > o.y - 2.f && py0 < o.y + o.h) {
          _vy = -315.f;
          _onGround = false;
          AudioFX::toneMidi(84, 50, 0);
        }
      } else if (o.kind == 3) {
        // Portail vitesse rapide
        if (px1 > o.x && px0 < o.x + o.w) {
          _speed = (o.w > 10) ? 158.f : 126.f;
        }
      }
    }

    int pct = (int)((_x / LEVEL_END_X) * 100.f);
    if (pct > 100) pct = 100;
    if (pct > _bestPct) { _bestPct = pct; }

    if (_x >= LEVEL_END_X) {
      _bestPct = 100;
      saveBest();
      _state = 3;
      AudioFX::notify();
    }
    draw();
  }

private:
  static constexpr float GROUND_Y = 108.f;
  static constexpr float CUBE_SZ = 14.f;
  static constexpr float SCREEN_CUBE_X = 48.f;
  static constexpr float LEVEL_END_X = 2400.f;
  static constexpr int TRAIL_LEN = 8;

  struct Obs { float x, y, w, h; uint8_t kind; }; // 0=spike 1=block 2=pad 3=speed portal
  struct TrailPt { float x, y; };

  static constexpr int OBS_COUNT = 26;
  static const Obs _level[OBS_COUNT];

  int _state = 0; // 0=titre, 1=jeu, 2=crash, 3=victoire
  float _x = 0.f, _y = GROUND_Y - CUBE_SZ, _vy = 0.f;
  float _speed = 126.f;
  float _angle = 0.f;
  float _crashTimer = 0.f;
  bool _onGround = true;
  uint32_t _coyoteMs = 0, _bufferMs = 0;
  int _bestPct = 0;
  int _attempts = 1;
  TrailPt _trail[TRAIL_LEN];
  int _trailHead = 0;

  void loadBest() {
    Preferences p;
    if (!p.begin("cardos", true)) return;
    _bestPct = p.getInt("gd_best", 0);
    p.end();
  }

  void saveBest() {
    Preferences p;
    if (!p.begin("cardos", false)) return;
    p.putInt("gd_best", _bestPct);
    p.end();
    ScoreMgr::submit("geodash", _bestPct);
  }

  void crash() {
    _state = 2;
    _crashTimer = 0.f;
    _attempts++;
    saveBest();
    AudioFX::err();
  }

  void reset() {
    _x = 0.f;
    _y = GROUND_Y - CUBE_SZ;
    _vy = 0.f;
    _speed = 126.f;
    _angle = 0.f;
    _onGround = true;
    _coyoteMs = 0;
    _bufferMs = 0;
    _crashTimer = 0.f;
    for (int i = 0; i < TRAIL_LEN; i++) _trail[i] = {_x, _y};
    _trailHead = 0;
  }

  void drawRotatedCube(float cx, float cy, float size, float deg, uint32_t fill, uint32_t border) {
    float rad = deg * 0.0174532925f;
    float cs = cosf(rad), sn = sinf(rad);
    float r = size * 0.5f;
    float px[4], py[4];
    const float lx[4] = {-r, r, r, -r};
    const float ly[4] = {-r, -r, r, r};
    for (int i = 0; i < 4; i++) {
      px[i] = cx + lx[i] * cs - ly[i] * sn;
      py[i] = cy + lx[i] * sn + ly[i] * cs;
    }
    CANVAS->fillTriangle((int)px[0], (int)py[0], (int)px[1], (int)py[1], (int)px[2], (int)py[2], fill);
    CANVAS->fillTriangle((int)px[0], (int)py[0], (int)px[2], (int)py[2], (int)px[3], (int)py[3], fill);
    for (int i = 0; i < 4; i++) {
      int j = (i + 1) % 4;
      CANVAS->drawLine((int)px[i], (int)py[i], (int)px[j], (int)py[j], border);
    }
    CANVAS->fillCircle((int)cx, (int)cy, 2, border);
  }

  void draw() {
    const Theme& t = th();
    // Fond degrade / grille rythmique style Bruce neon
    CANVAS->fillScreen(t.surfaceContainerLowest);
    int gridOff = ((int)(_x * 0.45f)) % 24;
    uint32_t gCol = mixColor(t.primary, t.surfaceContainerLowest, 0.87f);
    for (int gx = -gridOff; gx < scrW(); gx += 24) CANVAS->drawFastVLine(gx, 0, (int)GROUND_Y, gCol);
    for (int gy = 18; gy < (int)GROUND_Y; gy += 24) CANVAS->drawFastHLine(0, gy, scrW(), gCol);

    // Sol
    CANVAS->fillRect(0, (int)GROUND_Y, scrW(), scrH() - (int)GROUND_Y, t.surfaceContainerHigh);
    CANVAS->drawFastHLine(0, (int)GROUND_Y, scrW(), t.primary);
    int gTile = ((int)_x) % 18;
    for (int gx = -gTile; gx < scrW(); gx += 18) {
      CANVAS->drawFastVLine(gx, (int)GROUND_Y + 1, 26, t.outlineVariant);
    }

    float camX = _x - SCREEN_CUBE_X;

    // Obstacles visibles
    for (int i = 0; i < OBS_COUNT; i++) {
      const Obs& o = _level[i];
      int sx = (int)(o.x - camX);
      if (sx + (int)o.w < -12 || sx > scrW() + 12) continue;
      if (o.kind == 0) {
        // Pique neon
        int x1 = sx, x2 = sx + (int)o.w / 2, x3 = sx + (int)o.w;
        int yb = (int)(o.y + o.h), yt = (int)o.y;
        CANVAS->fillTriangle(x1, yb, x2, yt, x3, yb, t.danger);
        CANVAS->drawLine(x1, yb, x2, yt, t.text);
        CANVAS->drawLine(x2, yt, x3, yb, t.text);
      } else if (o.kind == 1) {
        CANVAS->fillRoundRect(sx, (int)o.y, (int)o.w, (int)o.h, 2, t.surfaceContainerHighest);
        CANVAS->drawRoundRect(sx, (int)o.y, (int)o.w, (int)o.h, 2, t.primary);
      } else if (o.kind == 2) {
        CANVAS->fillRoundRect(sx, (int)o.y, (int)o.w, (int)o.h, 2, t.amber);
        CANVAS->drawFastHLine(sx + 1, (int)o.y - 1, (int)o.w - 2, 0xFFFFFF);
      } else if (o.kind == 3) {
        uint32_t pc = (o.w > 10) ? t.amber : t.ok;
        CANVAS->drawEllipse(sx + 5, (int)GROUND_Y - 28, 5, 22, pc);
        CANVAS->drawEllipse(sx + 5, (int)GROUND_Y - 28, 3, 18, t.text);
      }
    }

    // Ligne d'arrivee
    int fx = (int)(LEVEL_END_X - camX);
    if (fx >= -10 && fx <= scrW() + 10) {
      CANVAS->fillRect(fx, 0, 4, (int)GROUND_Y, t.ok);
    }

    // Trainee lumineuse
    for (int i = 0; i < TRAIL_LEN; i++) {
      const TrailPt& pt = _trail[(_trailHead + i) % TRAIL_LEN];
      int tx = (int)(pt.x - camX + CUBE_SZ * 0.5f);
      int ty = (int)(pt.y + CUBE_SZ * 0.5f);
      int sz = 2 + (i / 2);
      CANVAS->fillRect(tx - sz / 2, ty - sz / 2, sz, sz,
                       mixColor(t.primary, t.surfaceContainerLowest, 0.72f - i * 0.08f));
    }

    // Cube joueur
    if (_state != 2) {
      drawRotatedCube(SCREEN_CUBE_X + CUBE_SZ * 0.5f, _y + CUBE_SZ * 0.5f,
                      CUBE_SZ, _angle, t.primary, t.onPrimary);
    }

    // Barre de progression en haut
    float frac = _x / LEVEL_END_X;
    if (frac > 1.f) frac = 1.f;
    progressBar(32, 6, scrW() - 64, 5, frac, t.primary);
    char pbuf[24];
    snprintf(pbuf, sizeof(pbuf), "%d%%", (int)(frac * 100.f));
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.text);
    CANVAS->setTextDatum(middle_right);
    CANVAS->drawString(pbuf, scrW() - 4, 9);
    CANVAS->setTextDatum(middle_left);
    snprintf(pbuf, sizeof(pbuf), "R:%d%%", _bestPct);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(pbuf, 4, 9);
    CANVAS->setTextDatum(top_left);

    if (_state == 0) {
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.primary);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString("GEODASH", scrW() / 2, 48);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(L3("Espace / Entree pour sauter", "Space / Enter to jump", "Spazio / Invio per saltare"), scrW() / 2, 68);
      CANVAS->setTextDatum(top_left);
    } else if (_state == 2) {
      CANVAS->fillRoundRect(46, 36, 148, 48, Shape::SHEET, t.surfaceContainerHighest);
      CANVAS->drawRoundRect(46, 36, 148, 48, Shape::SHEET, t.danger);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.danger);
      CANVAS->drawString("Crash !", scrW() / 2, 52);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      snprintf(pbuf, sizeof(pbuf), L3("Essai %d  |  ENT:Rejouer", "Attempt %d  |  ENT:Retry", "Tent. %d  |  ENT:Rigioca"), _attempts);
      CANVAS->drawString(pbuf, scrW() / 2, 70);
      CANVAS->setTextDatum(top_left);
    } else if (_state == 3) {
      CANVAS->fillRoundRect(40, 36, 160, 48, Shape::SHEET, t.surfaceContainerHighest);
      CANVAS->drawRoundRect(40, 36, 160, 48, Shape::SHEET, t.ok);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.ok);
      CANVAS->drawString(L3("NIVEAU REUSSI !", "LEVEL CLEAR!", "LIVELLO SUPERATO!"), scrW() / 2, 52);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(L3("100%  |  ENT:Rejouer", "100%  |  ENT:Retry", "100%  |  ENT:Rigioca"), scrW() / 2, 70);
      CANVAS->setTextDatum(top_left);
    }
  }
};

// Parcours equilibre (2400 px ≈ 17-19 s) : piques, plateformes, pads, portail rapide
const GeoDashApp::Obs GeoDashApp::_level[GeoDashApp::OBS_COUNT] = {
  { 260,  94, 14, 14, 0},
  { 390,  94, 14, 14, 0},
  { 510,  90, 36, 18, 1},
  { 546,  94, 14, 14, 0},
  { 670,  94, 14, 14, 0},
  { 685,  94, 14, 14, 0},
  { 800, 102, 16,  6, 2}, // pad de saut
  { 840,  70, 56, 12, 1}, // plateforme haute
  { 910,  94, 14, 14, 0},
  { 990,  62, 12, 46, 3}, // portail rapide
  {1090,  94, 14, 14, 0},
  {1210,  94, 14, 14, 0},
  {1225,  94, 14, 14, 0},
  {1360,  90, 44, 18, 1},
  {1420,  76, 44, 14, 1},
  {1500,  94, 14, 14, 0},
  {1620, 102, 16,  6, 2},
  {1665,  64, 62, 12, 1},
  {1740,  94, 14, 14, 0},
  {1755,  94, 14, 14, 0},
  {1880,  62,  9, 46, 3}, // retour vitesse normale
  {1970,  94, 14, 14, 0},
  {2060,  88, 38, 20, 1},
  {2115,  94, 14, 14, 0},
  {2210,  94, 14, 14, 0},
  {2225,  94, 14, 14, 0},
};

AppBase* createGeoDashApp() { return new GeoDashApp(); }
