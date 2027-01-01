#include "core/audio.h"
#include "core/system.h"
#include <M5Cardputer.h>
#include <driver/gpio.h>
#include <math.h>

namespace AudioFX {

static uint8_t _waveSine[128], _waveSquare[128], _waveSaw[128], _waveNoise[128];
static int16_t _drumSnare[512];
static int16_t _drumHat[256];
static int16_t _drumClap[384];
static bool _wavesReady = false;

static void makeWaves() {
  if (_wavesReady) return;
  uint32_t seed = 22222;
  for (int i = 0; i < 128; i++) {
    float p = i / 128.f;
    float s = sinf(2.f * PI * p);
    _waveSine[i] = (uint8_t)(128 + 110 * s);
    _waveSquare[i] = (p < 0.5f) ? 230 : 26;
    _waveSaw[i] = (uint8_t)(26 + 204 * p);
    seed = seed * 1103515245u + 12345u;
    _waveNoise[i] = (uint8_t)(18u + ((seed >> 16) % 220u));
  }
  for (int i = 0; i < 512; i++) {
    seed = seed * 1103515245u + 12345u;
    float env = expf(-(float)i / 140.f);
    float n = (float)((int32_t)((seed >> 16) & 0xFFFFu) - 32768) / 32768.f;
    float body = sinf(2.f * PI * 180.f * ((float)i / 16000.f)) * expf(-(float)i / 70.f);
    _drumSnare[i] = (int16_t)((n * 0.65f + body * 0.55f) * env * 22000.f);
  }
  for (int i = 0; i < 256; i++) {
    seed = seed * 1103515245u + 12345u;
    float env = expf(-(float)i / 52.f);
    float n = (float)((int32_t)((seed >> 16) & 0xFFFFu) - 32768) / 32768.f;
    _drumHat[i] = (int16_t)(n * env * 14000.f);
  }
  for (int i = 0; i < 384; i++) {
    seed = seed * 1103515245u + 12345u;
    float burst = (i < 60 || (i >= 110 && i < 165) || i >= 215) ? 1.f : 0.25f;
    float env = expf(-(float)i / 130.f) * burst;
    float n = (float)((int32_t)((seed >> 16) & 0xFFFFu) - 32768) / 32768.f;
    _drumClap[i] = (int16_t)(n * env * 21000.f);
  }
  _wavesReady = true;
}

// Re-bascule proprement ES8311 vers le haut-parleur (apres arret complet du micro)
void ensureSpeaker() {
  if (M5Cardputer.Mic.isEnabled()) {
    uint32_t t0 = millis();
    while (M5Cardputer.Mic.isRecording() && (millis() - t0 < 200)) delay(1);
    M5Cardputer.Mic.end();
    delay(50); // Stabilisation codec ES8311
  }
  if (!M5Cardputer.Speaker.isEnabled()) {
    auto scfg = M5Cardputer.Speaker.config();
    scfg.sample_rate = 44100;
    scfg.dma_buf_count = 8;
    scfg.dma_buf_len = 256;
    scfg.task_priority = 4;
    M5Cardputer.Speaker.config(scfg);
    M5Cardputer.Speaker.begin();
    delay(20);
  }
  M5Cardputer.Speaker.setVolume(SYS.s.volume);
}

// Bascule propre ES8311 vers le micro avec correctif GPIO46 ASDOUT (M5Unified #456)
bool beginMic(uint32_t sampleRate) {
  if (M5Cardputer.Speaker.isEnabled()) {
    M5Cardputer.Speaker.stop();
    M5Cardputer.Speaker.end();
    delay(50);
  }
  // Correctif materiel Cardputer ADV : M5.begin() peut laisser GPIO46 (ES8311 ASDOUT)
  // force en sortie HIGH -> echantillons figes a 0xFFFF / 0xFFF8 !
  gpio_reset_pin(GPIO_NUM_46);
  gpio_set_direction(GPIO_NUM_46, GPIO_MODE_INPUT);
  delay(10);

  auto mcfg = M5Cardputer.Mic.config();
  mcfg.sample_rate = sampleRate;
  mcfg.over_sampling = 2;
  mcfg.magnification = 16;
  mcfg.noise_filter_level = 64;
  mcfg.dma_buf_count = 8;
  mcfg.dma_buf_len = 256;
  mcfg.task_pinned_core = 0;
  M5Cardputer.Mic.config(mcfg);
  bool ok = M5Cardputer.Mic.begin();
  if (!ok) {
    ensureSpeaker();
    return false;
  }
  delay(30); // Warm-up ES8311 ADC
  return true;
}

void endMic() {
  if (M5Cardputer.Mic.isEnabled()) {
    uint32_t t0 = millis();
    while (M5Cardputer.Mic.isRecording() && (millis() - t0 < 200)) delay(1);
    M5Cardputer.Mic.end();
    delay(50);
  }
  ensureSpeaker();
}

void init() {
  makeWaves();
  ensureSpeaker();
}

bool silent() { return SYS.s.silent || SYS.s.dnd || SYS.s.volume == 0; }

float midiFreq(int midi) {
  return 440.f * powf(2.f, (midi - 69) / 12.f);
}

static void playTone(float f, uint16_t ms, int wave, int channel = 0) {
  if (silent()) return;
  makeWaves();
  ensureSpeaker();
  const uint8_t* w = (wave == 1) ? _waveSquare
                   : (wave == 2) ? _waveSaw
                   : (wave == 3) ? _waveNoise
                                 : _waveSine;
  M5Cardputer.Speaker.tone(f, ms, channel, true, w, 128, false);
}

void click()      { playTone(1650.f, 20, 0, 0); }
void navTick()    { playTone(2100.f, 12, 0, 0); }
void paneSwitch() { playTone(980.f,  20, 0, 0); playTone(1320.f, 24, 0, 0); }
void tabSwitch()  { playTone(1180.f, 18, 0, 0); }
void ok()         { playTone(880.f,  35, 0, 0); playTone(1320.f, 55, 0, 0); }
void err()        { playTone(260.f,  75, 1, 0); playTone(195.f,  100, 1, 0); }
void back()       { playTone(560.f,  28, 0, 0); }
void notify()     { playTone(1046.f, 45, 0, 0); playTone(1568.f, 95, 0, 0); }
void bootChime()  {
  if (silent()) return;
  makeWaves();
  ensureSpeaker();
  M5Cardputer.Speaker.tone(523.f, 80, 0, false, _waveSine, 128, false);
  M5Cardputer.Speaker.tone(659.f, 80, 0, false, _waveSine, 128, false);
  M5Cardputer.Speaker.tone(784.f, 150, 0, false, _waveSine, 128, false);
}
void lowBattery() { playTone(440.f, 90, 1, 0); playTone(415.f, 120, 1, 0); }

void toneMidi(int midi, uint16_t ms, int wave) {
  playTone(midiFreq(midi), ms, wave, 0);
}

void pianoNote(int midi, int wave, uint16_t ms) {
  if (silent()) return;
  makeWaves();
  ensureSpeaker();
  const uint8_t* w = (wave == 1) ? _waveSquare
                   : (wave == 2) ? _waveSaw
                   : (wave == 3) ? _waveNoise
                                 : _waveSine;
  M5Cardputer.Speaker.tone(midiFreq(midi), ms, 6, true, w, 128, false);
}

void pianoStop() {
  M5Cardputer.Speaker.stop(6);
}

void drum(int kind) {
  if (silent()) return;
  makeWaves();
  ensureSpeaker();
  switch (kind) {
    case 0: // Kick
      M5Cardputer.Speaker.tone(110.f, 90, 1, true, _waveSine, 128, false);
      M5Cardputer.Speaker.tone(65.f,  80, 1, false, _waveSine, 128, false);
      break;
    case 1: // Snare
      M5Cardputer.Speaker.playRaw(_drumSnare, 512, 16000, false, 1, 2, true);
      break;
    case 2: // Hi-hat
      M5Cardputer.Speaker.playRaw(_drumHat, 256, 22050, false, 1, 3, true);
      break;
    default: // Clap
      M5Cardputer.Speaker.playRaw(_drumClap, 384, 16000, false, 1, 4, true);
      break;
  }
}

} // namespace AudioFX
