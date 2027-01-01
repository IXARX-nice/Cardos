#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/audio.h"
#include "core/logic2.h"
#include <M5Cardputer.h>
#include <math.h>
#include <stdio.h>

// Suite d'analyse audio ES8311 (GPIO46) : Spectre FFT, Accordeur, Sonometre dB
class AudioLabApp : public AppBase {
public:
  const char* title() const override { return L3("Audio Lab", "Audio Lab", "Audio Lab"); }
  bool wantsEsc() const override { return true; }

  void onEnter() override {
    _tab = 0;
    _micOk = AudioFX::beginMic(8000);
    _peakDb = 30.0f;
    _curDb = 30.0f;
    _histPos = 0;
    for (int i = 0; i < HIST_N; i++) _dbHist[i] = 30.0f;
    for (int i = 0; i < 32; i++) _bars[i] = 0.0f;
  }

  void onExit() override {
    if (_micOk) { AudioFX::endMic(); _micOk = false; }
  }

  void onUpdate(const InputState& in) override {
    if (in.pTab || in.pShiftTab) {
      _tab = (_tab + (in.pTab ? 1 : 2)) % 3;
      AudioFX::tabSwitch();
    }
    if (in.pressed('r')) { _peakDb = 30.0f; AudioFX::click(); }

    if (_micOk && !M5Cardputer.Mic.isRecording()) {
      M5Cardputer.Mic.record(_buf, N, 8000);
      // Analyse du tampon precedent (filtrage DC)
      double mean = 0;
      for (int i = 0; i < N; i++) mean += _buf[i];
      mean /= (double)N;
      float fbuf[N];
      double sumSq = 0;
      int crossings = 0;
      float prev = 0;
      for (int i = 0; i < N; i++) {
        float v = (float)(_buf[i] - mean);
        fbuf[i] = v;
        sumSq += (double)v * (double)v;
        if (i > 0 && prev < 0 && v >= 0) crossings++;
        prev = v;
      }
      float rms = sqrtf((float)(sumSq / (double)N));
      _curDb = CardLogic2::rmsToDb(rms);
      if (_curDb > _peakDb) _peakDb = _curDb;
      _dbHist[_histPos] = _curDb;
      _histPos = (_histPos + 1) % HIST_N;

      // FFT 64-pt
      float mag[32];
      CardLogic2::fft64Mag(fbuf, mag);
      for (int i = 0; i < 32; i++) {
        float nm = mag[i] / 60000.0f;
        if (nm > 1.0f) nm = 1.0f;
        _bars[i] = _bars[i] * 0.65f + nm * 0.35f;
      }

      // Frequence dominante par zero-crossings (simple et reactive pour accordeur)
      if (rms > 180.0f && crossings > 0) {
        _estHz = (float)crossings * (8000.0f / (float)N);
      } else {
        _estHz = 0.0f;
      }
    }
    draw();
  }

private:
  static constexpr int N = 64;
  static constexpr int HIST_N = 56;
  int _tab = 0;
  bool _micOk = false;
  int16_t _buf[N];
  float _bars[32];
  float _curDb = 30.0f;
  float _peakDb = 30.0f;
  float _dbHist[HIST_N];
  int _histPos = 0;
  float _estHz = 0.0f;

  void draw() {
    const Theme& t = th();
    const char* TABS[3] = {"FFT", L3("Accordeur", "Tuner", "Accordat."), "dB"};
    drawTabBar(TABS, 3, _tab);
    int y0 = CONTENT_Y + 21;

    if (!_micOk) {
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.danger);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString(L3("Micro ES8311 KO", "ES8311 mic failed", "Mic ES8311 KO"), scrW() / 2, y0 + 38);
      CANVAS->setTextDatum(top_left);
      drawFooterBar(L3("ESC:Retour", "ESC:Back", "ESC:Indietro"));
      return;
    }

    if (_tab == 0) { // FFT Bars
      int bw = 6, gx = 24, maxH = 68;
      for (int i = 1; i < 32; i++) {
        int h = (int)(_bars[i] * maxH);
        if (h < 2) h = 2;
        uint32_t col = (h > 50) ? t.danger : ((h > 30) ? t.amber : t.primary);
        CANVAS->fillRoundRect(gx + (i - 1) * (bw + 1), y0 + maxH + 4 - h, bw, h, 2, col);
      }
      drawFooterBar(L3("Spectre ES8311  Tab:Onglet", "ES8311 Spectrum  Tab:Tab", "Spettro ES8311  Tab:Sch."));
    } else if (_tab == 1) { // Tuner
      char note[8];
      int cents = 0;
      CardLogic2::freqToNote(_estHz, note, sizeof(note), cents);
      cardOutlined(14, y0 + 4, scrW() - 28, 66, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setFont(&fonts::Font4);
      bool inTune = (_estHz > 40.f && cents >= -8 && cents <= 8);
      CANVAS->setTextColor(inTune ? t.ok : t.primary);
      CANVAS->drawString(note, scrW() / 2, y0 + 28);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.sub);
      char hzBuf[32];
      if (_estHz > 40.f) snprintf(hzBuf, sizeof(hzBuf), "%.1f Hz   %+d cents", _estHz, cents);
      else snprintf(hzBuf, sizeof(hzBuf), "%s", L3("Jouez une note...", "Play a note...", "Suona una nota..."));
      CANVAS->drawString(hzBuf, scrW() / 2, y0 + 50);
      CANVAS->setTextDatum(top_left);
      // Barre d'ecart cents (-50..+50)
      int cx = scrW() / 2;
      CANVAS->fillRect(cx - 60, y0 + 60, 120, 4, t.surfaceContainerHighest);
      int pos = cx + (int)max(-55, min(55, cents));
      CANVAS->fillRoundRect(pos - 3, y0 + 58, 6, 8, 2, inTune ? t.ok : t.amber);
      drawFooterBar(L3("Accordeur micro  Tab:Onglet", "Mic tuner  Tab:Tab", "Accordatore mic  Tab:Sch."));
    } else { // dB Meter
      char dbBuf[24];
      snprintf(dbBuf, sizeof(dbBuf), "%.0f dB", _curDb);
      CANVAS->setFont(&fonts::Font4);
      CANVAS->setTextColor(_curDb > 85 ? t.danger : (_curDb > 70 ? t.amber : t.ok));
      CANVAS->drawString(dbBuf, 10, y0 + 2);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.sub);
      char pkBuf[24];
      snprintf(pkBuf, sizeof(pkBuf), L3("PIC: %.0f dB", "PEAK: %.0f dB", "PICCO: %.0f dB"), _peakDb);
      CANVAS->setTextDatum(top_right);
      CANVAS->drawString(pkBuf, scrW() - 10, y0 + 8);
      CANVAS->setTextDatum(top_left);
      int gx = 10, gw = scrW() - 20, gh = 42, gy = y0 + 30;
      CANVAS->drawRoundRect(gx, gy, gw, gh, 4, t.outlineVariant);
      for (int i = 0; i < HIST_N; i++) {
        int idx = (_histPos + i) % HIST_N;
        float frac = (_dbHist[idx] - 30.0f) / 80.0f;
        if (frac < 0.02f) frac = 0.02f;
        if (frac > 1.0f) frac = 1.0f;
        int bh = (int)(frac * (gh - 4));
        CANVAS->fillRect(gx + 2 + i * (gw - 4) / HIST_N, gy + gh - 2 - bh, 3, bh, t.primary);
      }
      drawFooterBar(L3("r:Reset pic  Tab:Onglet", "r:Reset peak  Tab:Tab", "r:Azzera picco  Tab:Sch."));
    }
  }
};

AppBase* createAudioLabApp() { return new AudioLabApp(); }
