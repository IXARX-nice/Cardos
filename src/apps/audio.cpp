#include "apps/apps.h"
#include "core/ui.h"
#include "core/storage.h"
#include "core/audio.h"
#include "core/system.h"
#include <vector>

// Studio audio : dictaphone WAV (micro ES8311), piano/synthe (4 formes d'onde),
// boite a rythmes (pads + pattern 16 pas @120 BPM) et lecteur WAV.
class AudioApp : public AppBase {
public:
  const char* title() const override { return "Audio Studio"; }
  bool wantsEsc() const override { return _tab != 0 || !_recording; }
  bool wantsTextInput() const override { return _tab == 1 || _tab == 2; }

  void onEnter() override { reloadWavs(); }
  void onExit() override {
    stopRecording(false);
    stopPlayback();
    AudioFX::pianoStop();
  }

  void onUpdate(const InputState& in) override {
    if (!_recording) {
      if (in.pTab) { _tab = (_tab + 1) % 4; AudioFX::tabSwitch(); }
      else if (in.pShiftTab) { _tab = (_tab + 3) % 4; AudioFX::tabSwitch(); }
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
  int _tab = 1; // 0 rec 1 piano 2 drums 3 play (demarre sur piano)
  // --- enregistrement ---
  bool _recording = false;
  File _recFile;
  uint32_t _recSamples = 0;
  uint32_t _recStartMs = 0;
  int _vuLevel = 0;
  uint32_t _lastChunk = 0;
  int16_t* _recBuf = nullptr;
  // --- piano ---
  int _octave = 4;       // C4 = midi 60
  int _wave = 0;         // 0 sine 1 square 2 saw 3 noise
  int _lastMidi = -1;
  // --- drums ---
  bool _patternRun = false;
  int _step = 0;
  uint32_t _nextStepMs = 0;
  static const bool STEP_KICK[16], STEP_SNARE[16], STEP_HAT[16];
  // --- lecture ---
  std::vector<FSEntry> _wavs;
  int _sel = 0, _scroll = 0;
  uint8_t* _playBuf = nullptr;
  size_t _playSize = 0;
  bool _playing = false;

  void reloadWavs() {
    _wavs.clear();
    auto all = STO.list(STO.defaultFs(), DIR_MUSIC);
    for (auto& e : all) if (!e.isDir && STO.hasExt(e.name, ".wav")) _wavs.push_back(e);
    if (_wavs.empty() || _sel >= (int)_wavs.size()) _sel = 0;
    _scroll = 0;
  }

  // ---------- Enregistrement WAV 16 kHz mono 16 bits ----------
  void writeWavHeader(File& f, uint32_t dataBytes) {
    // header 44 octets
    struct H {
      char riff[4] = {'R','I','F','F'};
      uint32_t riffSize;
      char wave[4] = {'W','A','V','E'};
      char fmt[4] = {'f','m','t',' '};
      uint32_t fmtSize = 16;
      uint16_t audioFmt = 1;
      uint16_t channels = 1;
      uint32_t sampleRate = 16000;
      uint32_t byteRate = 32000;
      uint16_t blockAlign = 2;
      uint16_t bits = 16;
      char data[4] = {'d','a','t','a'};
      uint32_t dataSize;
    } h;
    h.riffSize = 36 + dataBytes;
    h.dataSize = dataBytes;
    f.seek(0);
    f.write((uint8_t*)&h, sizeof(h));
  }

  void startRecording() {
    if (_recording) return;
    _recBuf = (int16_t*)malloc(1024 * sizeof(int16_t));
    if (!_recBuf) { toast("RAM insuffisante"); return; }
    fs::FS* fs = STO.defaultFs();
    int idx = 0;
    String path;
    do {
      char buf[48];
      snprintf(buf, sizeof(buf), "%s/rec_%03d.wav", DIR_MUSIC, idx++);
      path = buf;
    } while (fs->exists(path.c_str()) && idx < 500);
    _recFile = fs->open(path.c_str(), FILE_WRITE);
    if (!_recFile) { free(_recBuf); _recBuf = nullptr; toast("SD inaccessible"); AudioFX::err(); return; }
    uint8_t blank[44] = {0};
    _recFile.write(blank, 44); // placeholder, reecrit a l'arret
    M5Cardputer.Speaker.end(); // codec partage : le micro prend I2S
    M5Cardputer.Mic.setSampleRate(16000);
    if (!M5Cardputer.Mic.begin()) {
      toast("Micro indisponible");
      _recFile.close();
      free(_recBuf); _recBuf = nullptr;
      return;
    }
    _recording = true;
    _recSamples = 0;
    _recStartMs = millis();
    _lastChunk = 0;
    AudioFX::click();
  }

  void stopRecording(bool notifyUser) {
    if (!_recording) return;
    _recording = false;
    M5Cardputer.Mic.end();
    uint32_t dataBytes = _recSamples * 2;
    writeWavHeader(_recFile, dataBytes);
    _recFile.close();
    if (_recBuf) { free(_recBuf); _recBuf = nullptr; }
    reloadWavs();
    if (notifyUser) {
      toast("Enregistrement sauvegarde (" + STO.fmtSize(dataBytes) + ")");
      AudioFX::ok();
    }
  }

  void pumpRecording() {
    if (!_recording || !_recBuf) return;
    if (millis() - _lastChunk < 30) return;
    _lastChunk = millis();
    if (M5Cardputer.Mic.record(_recBuf, 1024, 16000)) {
      int peak = 0;
      for (int i = 0; i < 1024; i++) {
        int v = abs(_recBuf[i]);
        if (v > peak) peak = v;
      }
      _vuLevel = peak;
      _recFile.write((uint8_t*)_recBuf, 1024 * 2);
      _recSamples += 1024;
      if (_recFile.size() > 8 * 1024 * 1024) stopRecording(true); // garde-fou 8 Mo
    }
  }

  void updateRecord(const InputState& in) {
    if (in.pEnter) {
      if (_recording) stopRecording(true);
      else startRecording();
    }
    pumpRecording();
  }

  // ---------- Piano ----------
  void updatePiano(const InputState& in) {
    if (in.pTab) { /* gere plus haut */ }
    if (in.pLeft) { _octave = max(1, _octave - 1); AudioFX::click(); }
    if (in.pRight) { _octave = min(7, _octave + 1); AudioFX::click(); }
    if (in.pUp) { _wave = (_wave + 1) % 4; AudioFX::click(); }
    if (in.pDown) { _wave = (_wave + 3) % 4; AudioFX::click(); }
    static const char* KEYS = "awsedftgyhujkolp;'";
    static const int SEMI[18] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17};
    for (size_t i = 0; i < in.chars.length(); i++) {
      const char* pos = strchr(KEYS, in.chars[i]);
      if (pos) {
        int idx = (int)(pos - KEYS);
        int midi = (_octave + 1) * 12 + SEMI[idx]; // C de l'octave
        AudioFX::pianoNote(midi, _wave);
        _lastMidi = midi;
      }
    }
  }

  // ---------- Boite a rythmes ----------
  void updateDrums(const InputState& in) {
    if (in.pressed('1')) AudioFX::drum(0);
    if (in.pressed('2')) AudioFX::drum(1);
    if (in.pressed('3')) AudioFX::drum(2);
    if (in.pressed('4')) AudioFX::drum(3);
    if (in.pEnter) { _patternRun = !_patternRun; _step = 0; _nextStepMs = millis(); AudioFX::click(); }
    if (_patternRun && millis() >= _nextStepMs) {
      _nextStepMs += 250; // 120 BPM, double-croches
      if (STEP_KICK[_step]) AudioFX::drum(0);
      if (STEP_SNARE[_step]) AudioFX::drum(1);
      if (STEP_HAT[_step]) AudioFX::drum(2);
      if (_step == 14) AudioFX::drum(3);
      _step = (_step + 1) % 16;
    }
  }

  // ---------- Lecture ----------
  void stopPlayback() {
    if (_playing) { M5Cardputer.Speaker.stop(5); _playing = false; }
    if (_playBuf) { free(_playBuf); _playBuf = nullptr; _playSize = 0; }
  }
  void togglePlay() {
    if (_playing) { stopPlayback(); return; }
    if (_wavs.empty()) return;
    String p = String(DIR_MUSIC) + "/" + _wavs[_sel].name;
    File f = STO.defaultFs()->open(p.c_str());
    if (!f) { toast("Fichier illisible"); return; }
    size_t n = f.size();
    _playBuf = (uint8_t*)malloc(n);
    if (!_playBuf) { f.close(); toast("Fichier trop gros pour la RAM"); return; }
    f.readBytes((char*)_playBuf, n);
    f.close();
    _playSize = n;
    if (M5Cardputer.Speaker.playWav(_playBuf, _playSize, 1, 5, true)) {
      _playing = true;
      AudioFX::ok();
    } else {
      toast("WAV invalide");
      free(_playBuf); _playBuf = nullptr;
    }
  }
  void updatePlay(const InputState& in) {
    int n = (int)_wavs.size();
    if (in.pDown && _sel < n - 1) { _sel++; AudioFX::click(); }
    if (in.pUp && _sel > 0) { _sel--; AudioFX::click(); }
    if (in.pEnter) togglePlay();
    if (_playing && !M5Cardputer.Speaker.isPlaying(5)) {
      _playing = false; // fin de piste : buffer libere au prochain toggle/onExit
      // on garde le buffer tant que l'utilisateur reste sur ce fichier
      if (_playBuf) { /* libere au toggle suivant via stopPlayback si _playing... */ }
      free(_playBuf); _playBuf = nullptr; _playSize = 0;
    }
  }

  void drawTabs() {
    static const char* names[4] = {"Dicta.", "Piano", "Rythme", "Ecouter"};
    drawTabBar(names, 4, _tab);
  }

  void draw() {
    const Theme& t = th();
    drawTabs();
    int y0 = CONTENT_Y + 21;
    if (_tab == 0) {
      CANVAS->setTextFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(_recording ? t.danger : t.text);
      CANVAS->setTextDatum(middle_center);
      if (_recording) {
        CANVAS->fillCircle(scrW() / 2 - 52, 52, 5, t.danger);
        char buf[32];
        uint32_t s = (millis() - _recStartMs) / 1000;
        snprintf(buf, sizeof(buf), "REC %02u:%02u", s / 60, s % 60);
        CANVAS->drawString(buf, scrW() / 2 + 8, 52);
      } else {
        CANVAS->drawString("Dictaphone pret", scrW() / 2, 52);
      }
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("16 kHz mono -> " DIR_MUSIC, scrW() / 2, 70);
      CANVAS->drawString(_recording ? "Entree = arreter" : "Entree = enregistrer", scrW() / 2, 84);
      CANVAS->setTextDatum(top_left);
      // Vumetre
      float frac = _recording ? min(1.f, _vuLevel / 24000.f) : 0.f;
      progressBar(20, 98, scrW() - 40, 8, frac, _recording ? t.danger : t.surfaceHigh);
    } else if (_tab == 1) {
      static const char* waveNames[4] = {"Sine", "Square", "Saw", "Noise"};
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(top_left);
      char buf[48];
      snprintf(buf, sizeof(buf), "Octave C%d   Onde: %s (Haut/Bas)", _octave, waveNames[_wave]);
      CANVAS->drawString(buf, 8, y0 + 2);
      // Touches piano dessinees
      static const char* KEYS = "awsedftgyhujkolp;'";
      int kw = 12, x = 8, y = y0 + 18;
      CANVAS->setTextFont(&fonts::Font2);
      for (int i = 0; i < 18 && x + kw < scrW() - 6; i++, x += kw + 1) {
        int sm = i % 12;
        bool black = (sm == 1 || sm == 3 || sm == 6 || sm == 8 || sm == 10);
        int midi = (_octave + 1) * 12 + i;
        bool active = (_lastMidi == midi);
        CANVAS->fillRoundRect(x, y, kw, 34, 3, active ? t.accent : (black ? t.surfaceHigh : t.text));
        CANVAS->setTextColor(active ? 0x101418 : (black ? t.sub : 0x101418));
        CANVAS->setTextDatum(bottom_center);
        CANVAS->drawString(String(KEYS[i]), x + kw / 2, y + 34);
        CANVAS->setTextDatum(top_left);
      }
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("Jouez avec a w s e d f... Gauche/Droite = octave", 8, y + 46);
    } else if (_tab == 2) {
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(top_left);
      CANVAS->drawString(_patternRun ? "Pattern 16 pas @120BPM en cours..." : "Entree = lancer le pattern", 8, y0 + 2);
      CANVAS->drawString("Pads: 1=Kick 2=Snare 3=Hat 4=Clap", 8, y0 + 15);
      // Sequencur
      int sy = y0 + 34;
      const char* lbl[3] = {"K", "S", "H"};
      const bool* pat[3] = {STEP_KICK, STEP_SNARE, STEP_HAT};
      uint32_t cols[3] = {t.accent, t.secondary, t.amber};
      for (int r = 0; r < 3; r++) {
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(lbl[r], 8, sy + r * 14 + 2);
        for (int c = 0; c < 16; c++) {
          int x = 22 + c * 13;
          bool on = pat[r][c];
          bool cur = _patternRun && _step == c;
          CANVAS->fillRoundRect(x, sy + r * 14, 10, 10, 3, cur ? 0xFFFFFF : (on ? cols[r] : t.surface));
        }
      }
    } else {
      std::vector<String> labels;
      for (auto& w : _wavs) labels.push_back(w.name + "  " + STO.fmtSize(w.size));
      if (labels.empty()) labels.push_back("(aucun .wav dans " DIR_MUSIC ")");
      _scroll = drawMenuList(4, y0, scrW() - 8, 13, labels, _sel, _scroll, t.primaryContainer, 14);
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(_playing ? t.ok : t.sub);
      CANVAS->setTextDatum(bottom_left);
      CANVAS->drawString(_playing ? "Lecture en cours... Entree=Stop" : "Entree=Lire/Arreter", 6, scrH() - 2);
      CANVAS->setTextDatum(top_left);
    }
    (void)y0;
  }
};

const bool AudioApp::STEP_KICK[16]  = {1,0,0,0, 0,0,0,0, 1,0,0,0, 0,0,0,0};
const bool AudioApp::STEP_SNARE[16] = {0,0,0,0, 1,0,0,0, 0,0,0,0, 1,0,0,1};
const bool AudioApp::STEP_HAT[16]   = {1,0,1,0, 1,0,1,0, 1,0,1,0, 1,0,1,1};

AppBase* createAudioApp() { return new AudioApp(); }
