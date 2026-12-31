#include "core/audio.h"
#include "core/system.h"
#include <M5Cardputer.h>
#include <math.h>

namespace AudioFX {

static uint8_t _waveSine[128], _waveSquare[128], _waveSaw[128], _waveNoise[128];
static bool _wavesReady = false;

static void makeWaves() {
  if (_wavesReady) return;
  uint32_t seed = 22222;
  for (int i = 0; i < 128; i++) {
    float p = i / 128.f;
    float s = sinf(2.f * PI * p);
    _waveSine[i] = (uint8_t)(128 + 110 * s);
    _waveSquare[i] = (p < 0.5f) ? 235 : 21;
    _waveSaw[i] = (uint8_t)(21 + 214 * p);
    seed = seed * 1103515245 + 12345;
    _waveNoise[i] = (uint8_t)(21 + ((seed >> 16) & 0x7F) * 3);
  }
  _wavesReady = true;
}

void init() {
  makeWaves();
  M5Cardputer.Speaker.setVolume(SYS.s.volume);
}

bool silent() { return SYS.s.silent; }
float midiFreq(int midi) { return 440.f * powf(2.f, (midi - 69) / 12.f); }

static void tone(float f, uint16_t ms, int wave, int channel = -1) {
  if (silent()) return;
  makeWaves();
  const uint8_t* w = wave == 1 ? _waveSquare : wave == 2 ? _waveSaw : wave == 3 ? _waveNoise : _waveSine;
  M5Cardputer.Speaker.tone(f, ms, channel, true, w, 128, false);
}

void click() { tone(1650.f, 22, 0); }
void navTick() { tone(2100.f, 14, 0); }
void paneSwitch() {
  tone(920.f, 22, 0);
  tone(1320.f, 28, 0);
}
void tabSwitch() { tone(1240.f, 20, 0); }
void ok() {
  tone(640.f, 45, 0);
  tone(1020.f, 70, 0);
}
void err() { tone(180.f, 140, 1); }
void back() { tone(520.f, 42, 0); }
void notify() {
  tone(880.f, 70, 0);
  tone(1320.f, 110, 0);
}
void bootChime() {
  tone(523.f, 95, 0);
  tone(659.f, 95, 0);
  tone(784.f, 180, 0);
}
void lowBattery() {
  tone(440.f, 100, 1);
  tone(415.f, 150, 1);
}
void toneMidi(int midi, uint16_t ms, int wave) { tone(midiFreq(midi), ms, wave); }
void pianoNote(int midi, int wave) { tone(midiFreq(midi), 900, wave, 6); }
void pianoStop() { M5Cardputer.Speaker.stop(6); }

void drum(int kind) {
  if (silent()) return;
  makeWaves();
  switch (kind) {
    case 0: tone(95.f, 140, 0); break;
    case 1: M5Cardputer.Speaker.playRaw(_waveNoise, 128, 22050, false, 3, -1, true); break;
    case 2: M5Cardputer.Speaker.playRaw(_waveNoise, 128, 32000, false, 1, -1, true); break;
    default: M5Cardputer.Speaker.playRaw(_waveNoise, 128, 16000, false, 2, -1, true); break;
  }
}

} // namespace AudioFX
