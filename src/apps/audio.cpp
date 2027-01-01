#include "apps/apps.h"
#include "core/ui.h"
#include "core/storage.h"
#include "core/audio.h"
#include "core/system.h"
#include "core/wavplayer.h"
#include <ctype.h>
#include <stdio.h>
#include <vector>

// =============================================================================
// Audio Studio (corrige & repense pour ES8311 partage micro/HP sur ADV)
// - Dictaphone : enregistrement PCM 16 kHz mono + en-tete RIFF little-endian
//                exact + re-activation automatique du HP a l'arret.
// - Piano      : vrai clavier blanc/noir, retrigger propre canal 6, 4 ondes.
// - Rythme     : boite a rythmes 16 pas multi-canaux (Kick/Snare/Hat/Clap),
//                tempo reglable (80..180 BPM) + pads directs 1..4.
// - Ecouter    : streaming WAV triple-buffer (zero bip parasite au lancement),
//                indique clairement le volume et le temps ecoule / total.
// =============================================================================

static void putLe16(uint8_t* p, uint16_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
}
static void putLe32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFF);
  p[1] = (uint8_t)((v >> 8) & 0xFF);
  p[2] = (uint8_t)((v >> 16) & 0xFF);
  p[3] = (uint8_t)((v >> 24) & 0xFF);
}

class AudioApp : public AppBase {
public:
  const char* title() const override { return "Audio"; }
  bool wantsEsc() const override { return !_recording; }
  bool wantsTextInput() const override { return _tab == 1 || _tab == 2; }

  void onEnter() override {
    _tab = 1;
    _recording = false;
    _patternRun = false;
    _lastMidi = -1;
    _lastNoteMs = 0;
    _bpm = 120;
    AudioFX::ensureSpeaker();
    reloadWavs();
  }

  void onExit() override {
    stopRecording(false);
    stopPlayback();
    AudioFX::pianoStop();
    AudioFX::ensureSpeaker();
  }

  void onUpdate(const InputState& in) override {
    if (_recording && in.pEsc) {
      stopRecording(true);
      draw();
      return;
    }
    if (!_recording) {
      if (in.pTab) {
        int next = (_tab + 1) % 4;
        switchTab(next);
      } else if (in.pShiftTab) {
        int prev = (_tab + 3) % 4;
        switchTab(prev);
      }
    }
    switch (_tab) {
      case 0: updateRecord(in); break;
      case 1: updatePiano(in); break;
      case 2: updateDrums(in); break;
      case 3: updatePlay(in); break;
    }
    draw();
  }

private:
  int _tab = 1; // 0=Dicta 1=Piano 2=Rythme 3=Ecouter

  // --- Dictaphone ---
  bool _recording = false;
  File _recFile;
  String _recPath;
  uint32_t _recSamples = 0;
  uint32_t _recStartMs = 0;
  int _vuLevel = 0;
  int16_t* _recBuf = nullptr;

  // --- Piano ---
  int _octave = 4;
  int _wave = 0;
  int _lastMidi = -1;
  uint32_t _lastNoteMs = 0;

  // --- Rythme ---
  bool _patternRun = false;
  int _step = 0;
  int _bpm = 120;
  uint32_t _nextStepMs = 0;
  static const bool STEP_KICK[16], STEP_SNARE[16], STEP_HAT[16], STEP_CLAP[16];

  // --- Lecture ---
  std::vector<FSEntry> _wavs;
  int _sel = 0, _scroll = 0;
  WavStreamer _wav;
  String _playStatus;

  void switchTab(int nt) {
    if (nt == _tab) return;
    if (_tab == 1) AudioFX::pianoStop();
    if (_tab == 2) _patternRun = false;
    if (_tab == 3 && nt != 3) stopPlayback();
    _tab = nt;
    if (_tab == 3) reloadWavs();
    AudioFX::tabSwitch();
  }

  void reloadWavs() {
    _wavs.clear();
    fs::FS* fs = STO.defaultFs();
    if (!fs) return;
    auto all = STO.list(fs, DIR_MUSIC);
    for (size_t i = 0; i < all.size(); i++) {
      if (!all[i].isDir && STO.hasExt(all[i].name, ".wav")) _wavs.push_back(all[i]);
    }
    if (_wavs.empty() || _sel >= (int)_wavs.size()) _sel = 0;
    _scroll = 0;
  }

  static void buildWavHeader(uint8_t h[44], uint32_t dataBytes, uint32_t sr = 16000) {
    memcpy(h + 0,  "RIFF", 4);
    putLe32(h + 4,  36u + dataBytes);
    memcpy(h + 8,  "WAVE", 4);
    memcpy(h + 12, "fmt ", 4);
    putLe32(h + 16, 16u);
    putLe16(h + 20, 1u);       // PCM
    putLe16(h + 22, 1u);       // mono
    putLe32(h + 24, sr);       // sampleRate
    putLe32(h + 28, sr * 2u);  // byteRate
    putLe16(h + 32, 2u);       // blockAlign
    putLe16(h + 34, 16u);      // bitsPerSample
    memcpy(h + 36, "data", 4);
    putLe32(h + 40, dataBytes);
  }

  void startRecording() {
    if (_recording) return;
    stopPlayback();
    AudioFX::pianoStop();
    fs::FS* fs = STO.defaultFs();
    if (!fs) { toast("Stockage indisponible"); AudioFX::err(); return; }
    _recBuf = (int16_t*)malloc(512 * sizeof(int16_t));
    if (!_recBuf) { toast("RAM insuffisante"); AudioFX::err(); return; }
    int idx = 0;
    do {
      char buf[48];
      snprintf(buf, sizeof(buf), "%s/rec_%03d.wav", DIR_MUSIC, idx++);
      _recPath = buf;
    } while (fs->exists(_recPath.c_str()) && idx < 500);
    STO.ensureParentDirs(fs, _recPath);
    _recFile = fs->open(_recPath.c_str(), FILE_WRITE);
    if (!_recFile) {
      free(_recBuf); _recBuf = nullptr;
      toast("SD inaccessible");
      AudioFX::err();
      return;
    }
    uint8_t blank[44] = {0};
    _recFile.write(blank, 44);
    // Codec ES8311 partage : arreter Speaker AVANT d'ouvrir Mic
    M5Cardputer.Speaker.stop();
    M5Cardputer.Speaker.end();
    auto mcfg = M5Cardputer.Mic.config();
    mcfg.sample_rate = 16000;
    M5Cardputer.Mic.config(mcfg);
    if (!M5Cardputer.Mic.begin()) {
      _recFile.close();
      fs->remove(_recPath.c_str());
      free(_recBuf); _recBuf = nullptr;
      AudioFX::ensureSpeaker();
      toast("Micro indisponible");
      AudioFX::err();
      return;
    }
    _recording = true;
    _recSamples = 0;
    _vuLevel = 0;
    _recStartMs = millis();
  }

  void stopRecording(bool notifyUser) {
    if (!_recording) return;
    _recording = false;
    M5Cardputer.Mic.end();
    uint32_t dataBytes = _recSamples * 2u;
    uint8_t hdr[44];
    buildWavHeader(hdr, dataBytes, 16000);
    _recFile.seek(0);
    _recFile.write(hdr, 44);
    _recFile.flush();
    _recFile.close();
    if (_recBuf) { free(_recBuf); _recBuf = nullptr; }
    // Reactive IMMEDIATEMENT le haut-parleur + restaure le volume !
    AudioFX::ensureSpeaker();
    reloadWavs();
    if (notifyUser) {
      toast("Sauve: " + STO.fmtSize(dataBytes + 44), 1600);
      AudioFX::ok();
    }
  }

  void pumpRecording() {
    if (!_recording || !_recBuf) return;
    // record() est synchrone et renvoie true quand 512 samples sont prets
    if (M5Cardputer.Mic.record(_recBuf, 512, 16000)) {
      int peak = 0;
      for (int i = 0; i < 512; i++) {
        int v = abs(_recBuf[i]);
        if (v > peak) peak = v;
      }
      _vuLevel = peak;
      _recFile.write((const uint8_t*)_recBuf, 512 * sizeof(int16_t));
      _recSamples += 512;
      if (_recSamples >= 16000u * 60u * 3u) stopRecording(true); // max 3 min
    }
  }

  void updateRecord(const InputState& in) {
    if (in.pEnter || in.pSpace) {
      if (_recording) stopRecording(true);
      else startRecording();
    }
    pumpRecording();
  }

  // ---------- Piano ----------
  static const char* noteName(int midi) {
    static const char* const N[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    return N[((midi % 12) + 12) % 12];
  }

  void updatePiano(const InputState& in) {
    if (in.pLeft)  { _octave = max(2, _octave - 1); }
    if (in.pRight) { _octave = min(6, _octave + 1); }
    if (in.pUp)    { _wave = (_wave + 1) % 4; }
    if (in.pDown)  { _wave = (_wave + 3) % 4; }

    // Clavier logique : 10 touches blanches + 7 dieses (1 octave 1/2)
    static const char* KEYS = "awsedftgyhujkolp;";
    for (size_t i = 0; i < in.chars.length(); i++) {
      char c = (char)tolower((unsigned char)in.chars[i]);
      if (c == '-') { _octave = max(2, _octave - 1); continue; }
      if (c == '=' || c == '+') { _octave = min(6, _octave + 1); continue; }
      const char* pos = strchr(KEYS, c);
      if (pos) {
        int semi = (int)(pos - KEYS);
        int midi = (_octave + 1) * 12 + semi;
        AudioFX::pianoNote(midi, _wave, 340);
        _lastMidi = midi;
        _lastNoteMs = millis();
      }
    }
    if (_lastMidi >= 0 && millis() - _lastNoteMs > 360) _lastMidi = -1;
  }

  // ---------- Boite a rythmes ----------
  void updateDrums(const InputState& in) {
    if (in.pressed('1')) AudioFX::drum(0);
    if (in.pressed('2')) AudioFX::drum(1);
    if (in.pressed('3')) AudioFX::drum(2);
    if (in.pressed('4')) AudioFX::drum(3);
    if (in.pRight || in.pressed('+')) _bpm = min(180, _bpm + 5);
    if (in.pLeft  || in.pressed('-')) _bpm = max(70, _bpm - 5);
    if (in.pEnter || in.pSpace) {
      _patternRun = !_patternRun;
      _step = 0;
      _nextStepMs = millis();
      if (_patternRun) AudioFX::ensureSpeaker();
    }
    if (_patternRun) {
      uint32_t stepMs = (uint32_t)(60000 / (_bpm * 4)); // double-croches
      if ((int32_t)(millis() - _nextStepMs) >= 0) {
        _nextStepMs += stepMs;
        if (STEP_KICK[_step])  AudioFX::drum(0);
        if (STEP_SNARE[_step]) AudioFX::drum(1);
        if (STEP_HAT[_step])   AudioFX::drum(2);
        if (STEP_CLAP[_step])  AudioFX::drum(3);
        _step = (_step + 1) % 16;
      }
    }
  }

  // ---------- Lecture WAV ----------
  void stopPlayback() {
    _wav.stop();
  }

  void togglePlay() {
    if (_wav.isPlaying()) {
      stopPlayback();
      _playStatus = "Arrete";
      return;
    }
    if (_wavs.empty()) {
      _playStatus = "Aucun fichier .wav";
      toast(_playStatus, 1400);
      return;
    }
    String p = String(DIR_MUSIC) + "/" + _wavs[(size_t)_sel].name;
    // IMPORTANT : NE PAS appeler AudioFX::ok() apres _wav.open() (perturbe l'I2S) !
    if (_wav.open(STO.defaultFs(), p, 5)) {
      _playStatus = (SYS.s.volume == 0) ? "Volume a 0% !" : _wavs[(size_t)_sel].name;
    } else {
      _playStatus = _wav.lastError();
      toast(_playStatus, 1800);
      AudioFX::err();
    }
  }

  void updatePlay(const InputState& in) {
    _wav.update();
    if (in.pressed('r')) { reloadWavs(); toast("Liste actualisee", 900); }
    int n = (int)_wavs.size();
    if (n > 0) {
      if (in.pDown && _sel < n - 1) { _sel++; AudioFX::navTick(); }
      if (in.pUp   && _sel > 0)     { _sel--; AudioFX::navTick(); }
      if (in.pEnter || in.pSpace) togglePlay();
    }
    if (in.pLeft) {
      SYS.setVolume((uint8_t)max(0, (int)SYS.s.volume - 16));
    }
    if (in.pRight) {
      SYS.setVolume((uint8_t)min(255, (int)SYS.s.volume + 16));
    }
  }

  void draw() {
    const Theme& t = th();
    clearBg();
    static const char* const TABS[4] = {"Dicta.", "Piano", "Rythme", "Ecouter"};
    drawTabBar(TABS, 4, _tab, CONTENT_Y + 1);
    int y0 = CONTENT_Y + 20;

    if (_tab == 0) {
      cardOutlined(8, y0 + 2, scrW() - 16, 62, t.surfaceContainer,
                   _recording ? t.danger : t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextDatum(middle_center);
      if (_recording) {
        if ((millis() / 350) % 2 == 0) CANVAS->fillCircle(scrW() / 2 - 54, y0 + 22, 5, t.danger);
        char buf[32];
        uint32_t s = _recSamples / 16000u;
        snprintf(buf, sizeof(buf), "REC %02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
        CANVAS->setTextColor(t.danger);
        CANVAS->drawString(buf, scrW() / 2 + 6, y0 + 22);
      } else {
        CANVAS->setTextColor(t.text);
        CANVAS->drawString("Dictaphone pret", scrW() / 2, y0 + 22);
      }
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("16 kHz mono -> /cardos/music", scrW() / 2, y0 + 40);
      float frac = _recording ? min(1.f, _vuLevel / 18000.f) : 0.f;
      progressBar(22, y0 + 51, scrW() - 44, 6, frac, _recording ? t.danger : t.surfaceContainerHighest);
      CANVAS->setTextDatum(bottom_center);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(_recording ? "ENT/ESC = arreter & sauver" : "ENT = enregistrer", scrW() / 2, scrH() - 3);
      CANVAS->setTextDatum(top_left);

    } else if (_tab == 1) {
      static const char* const WAVE_NAMES[4] = {"Sine", "Square", "Saw", "Noise"};
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      char hdr[48];
      snprintf(hdr, sizeof(hdr), "C%d  %s  %s%s", _octave, WAVE_NAMES[_wave],
               _lastMidi >= 0 ? noteName(_lastMidi) : "--",
               _lastMidi >= 0 ? "" : "");
      CANVAS->drawString(hdr, 8, y0 + 1);
      CANVAS->setTextDatum(top_right);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("-/+ Oct  Haut/Bas Onde", scrW() - 8, y0 + 1);
      CANVAS->setTextDatum(top_left);

      // Vrai clavier piano : 10 touches blanches + 7 touches noires superposees
      static const int WHITE_SEMI[10] = {0,2,4,5,7,9,11,12,14,16};
      static const char* WHITE_KEY = "asdfghjkl;";
      static const int BLACK_POS[7] = {0,1,3,4,5,7,8};
      static const int BLACK_SEMI[7] = {1,3,6,8,10,13,15};
      static const char* BLACK_KEY = "wetyuop";
      int wx = 10, wy = y0 + 18, ww = 21, wh = 54;
      for (int i = 0; i < 10; i++) {
        int x = wx + i * (ww + 1);
        int midi = (_octave + 1) * 12 + WHITE_SEMI[i];
        bool act = (_lastMidi == midi);
        CANVAS->fillRoundRect(x, wy, ww, wh, 3, act ? t.primary : 0xF1F5F9);
        CANVAS->drawRoundRect(x, wy, ww, wh, 3, t.outlineVariant);
        char kb[2] = {WHITE_KEY[i], 0};
        CANVAS->setTextColor(act ? t.onPrimary : 0x1E293B);
        CANVAS->setTextDatum(bottom_center);
        CANVAS->drawString(kb, x + ww / 2, wy + wh - 3);
      }
      int bw = 13, bh = 31;
      for (int i = 0; i < 7; i++) {
        int x = wx + (BLACK_POS[i] + 1) * (ww + 1) - bw / 2 - 1;
        int midi = (_octave + 1) * 12 + BLACK_SEMI[i];
        bool act = (_lastMidi == midi);
        CANVAS->fillRoundRect(x, wy, bw, bh, 3, act ? t.secondary : 0x1E293B);
        CANVAS->drawRoundRect(x, wy, bw, bh, 3, t.outline);
        char kb[2] = {BLACK_KEY[i], 0};
        CANVAS->setTextColor(act ? t.onPrimary : 0xCBD5E1);
        CANVAS->setTextDatum(bottom_center);
        CANVAS->drawString(kb, x + bw / 2, wy + bh - 2);
      }
      CANVAS->setTextDatum(bottom_center);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("a-;=blanches   w e t y u o p=noires", scrW() / 2, scrH() - 3);
      CANVAS->setTextDatum(top_left);

    } else if (_tab == 2) {
      CANVAS->setFont(&fonts::Font2);
      char hdr[40];
      snprintf(hdr, sizeof(hdr), "%s  %d BPM", _patternRun ? "EN COURS" : "PAUSE", _bpm);
      CANVAS->setTextColor(_patternRun ? t.ok : t.text);
      CANVAS->drawString(hdr, 8, y0 + 1);
      CANVAS->setTextDatum(top_right);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("1-4 Pads  -/+ BPM", scrW() - 8, y0 + 1);
      CANVAS->setTextDatum(top_left);

      int sy = y0 + 18;
      static const char* const LBL[4] = {"K", "S", "H", "C"};
      const bool* pat[4] = {STEP_KICK, STEP_SNARE, STEP_HAT, STEP_CLAP};
      uint32_t cols[4] = {t.primary, t.secondary, t.amber, t.danger};
      for (int r = 0; r < 4; r++) {
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(LBL[r], 8, sy + r * 13);
        for (int c = 0; c < 16; c++) {
          int x = 22 + c * 13;
          bool on = pat[r][c];
          bool cur = _patternRun && ((_step + 15) % 16) == c;
          uint32_t bg = cur ? 0xFFFFFF : (on ? cols[r] : t.surfaceContainer);
          CANVAS->fillRoundRect(x, sy + r * 13, 11, 10, 3, bg);
        }
      }
      CANVAS->setTextColor(t.sub);
      CANVAS->setTextDatum(bottom_center);
      CANVAS->drawString("ENT = Play/Stop", scrW() / 2, scrH() - 3);
      CANVAS->setTextDatum(top_left);

    } else {
      std::vector<String> labels;
      for (size_t i = 0; i < _wavs.size(); i++) {
        labels.push_back(_wavs[i].name + "  " + STO.fmtSize(_wavs[i].size));
      }
      if (labels.empty()) labels.push_back("(aucun .wav dans /cardos/music)");
      _scroll = drawMenuList(4, y0, scrW() - 8, 13, labels, _sel, _scroll, t.primaryContainer, 24);
      CANVAS->setFont(&fonts::Font2);
      if (_wav.isPlaying()) {
        progressBar(6, scrH() - 22, scrW() - 12, 4, _wav.progress(), t.primary);
        char info[40];
        uint32_t el = _wav.elapsedSec();
        uint32_t du = _wav.durationSec();
        snprintf(info, sizeof(info), "%02u:%02u/%02u:%02u  VOL %d%%",
                 (unsigned)(el / 60), (unsigned)(el % 60),
                 (unsigned)(du / 60), (unsigned)(du % 60),
                 (int)(SYS.s.volume * 100 / 255));
        CANVAS->setTextColor(t.ok);
        CANVAS->setTextDatum(bottom_left);
        CANVAS->drawString(info, 6, scrH() - 3);
      } else {
        CANVAS->setTextColor(_playStatus.length() ? t.amber : t.sub);
        CANVAS->setTextDatum(bottom_left);
        char fb[44];
        snprintf(fb, sizeof(fb), "ENT:Lire  < >:Vol %d%%  r:Maj", (int)(SYS.s.volume * 100 / 255));
        CANVAS->drawString(fb, 6, scrH() - 3);
      }
      CANVAS->setTextDatum(top_left);
    }
  }
};

const bool AudioApp::STEP_KICK[16]  = {1,0,0,0, 1,0,0,0, 1,0,0,0, 1,0,0,0};
const bool AudioApp::STEP_SNARE[16] = {0,0,0,0, 1,0,0,0, 0,0,0,0, 1,0,0,0};
const bool AudioApp::STEP_HAT[16]   = {1,0,1,0, 1,0,1,0, 1,0,1,0, 1,0,1,1};
const bool AudioApp::STEP_CLAP[16]  = {0,0,0,0, 0,0,0,0, 0,0,0,0, 1,0,0,1};

AppBase* createAudioApp() { return new AudioApp(); }
