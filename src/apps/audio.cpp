#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/storage.h"
#include "core/audio.h"
#include "core/system.h"
#include "core/wavplayer.h"
#include <ctype.h>
#include <stdio.h>
#include <vector>

// =============================================================================
// Audio Studio v1.5 (ES8311 Cardputer ADV — double-buffer + GPIO46 fix)
// - Dictaphone : double buffer 2x512 samples synchronise via isRecording(),
//                correctif GPIO46 ASDOUT, filtre DC, detection saturation/flatline.
// - Piano      : vrai clavier blanc/noir, retrigger propre canal 6, 4 ondes.
// - Rythme     : boite a rythmes 16 pas multi-canaux (K/S/H/C), 70..180 BPM.
// - Ecouter    : streaming WAV triple-buffer (zero bip parasite au lancement).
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
  const char* title() const override { return tr(StrId::APP_AUDIO); }
  bool wantsEsc() const override { return !_recording; }
  bool wantsTextInput() const override { return _tab == 1 || _tab == 2; }

  void onEnter() override {
    _tab = 0;
    _recording = false;
    _patternRun = false;
    _lastMidi = -1;
    _lastNoteMs = 0;
    _bpm = 120;
    _flatWarn = false;
    _clipped = false;
    AudioFX::ensureSpeaker();
    reloadWavs();
  }

  void onExit() override {
    stopRecording(false);
    stopPlayback();
    AudioFX::pianoStop();
    AudioFX::endMic();
  }

  void onUpdate(const InputState& in) override {
    if (_recording && in.pEsc) {
      stopRecording(true);
      draw();
      return;
    }
    if (!_recording) {
      if (in.pTab) {
        switchTab((_tab + 1) % 4);
      } else if (in.pShiftTab) {
        switchTab((_tab + 3) % 4);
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
  int _tab = 0; // 0=Dicta 1=Piano 2=Rythme 3=Ecouter

  // --- Dictaphone (double buffer synchronise) ---
  static constexpr size_t REC_CHUNK = 512;
  bool _recording = false;
  File _recFile;
  String _recPath;
  uint32_t _recSamples = 0;
  uint32_t _recStartMs = 0;
  int _vuLevel = 0;
  int _dcOffset = 0;
  uint16_t _flatBlocks = 0;
  bool _flatWarn = false;
  bool _clipped = false;
  int16_t* _recBuf[2] = {nullptr, nullptr};
  uint8_t _curBuf = 0;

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

  void freeRecBufs() {
    for (int i = 0; i < 2; i++) {
      if (_recBuf[i]) { free(_recBuf[i]); _recBuf[i] = nullptr; }
    }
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
    if (!fs) { toast(L3("SD requise", "SD required", "SD richiesta")); AudioFX::err(); return; }

    for (int i = 0; i < 2; i++) {
      _recBuf[i] = (int16_t*)malloc(REC_CHUNK * sizeof(int16_t));
      if (!_recBuf[i]) {
        freeRecBufs();
        toast(L3("RAM insuffisante", "Low RAM", "RAM insufficiente"));
        AudioFX::err();
        return;
      }
    }

    int idx = 0;
    do {
      char buf[48];
      snprintf(buf, sizeof(buf), "%s/rec_%03d.wav", DIR_MUSIC, idx++);
      _recPath = buf;
    } while (fs->exists(_recPath.c_str()) && idx < 500);

    STO.ensureParentDirs(fs, _recPath);
    _recFile = fs->open(_recPath.c_str(), FILE_WRITE);
    if (!_recFile) {
      freeRecBufs();
      toast(L3("Erreur SD", "SD error", "Errore SD"));
      AudioFX::err();
      return;
    }
    uint8_t blank[44] = {0};
    _recFile.write(blank, 44);

    if (!AudioFX::beginMic(16000)) {
      _recFile.close();
      fs->remove(_recPath.c_str());
      freeRecBufs();
      toast(L3("Micro ES8311 KO", "ES8311 mic failed", "Mic ES8311 KO"));
      AudioFX::err();
      return;
    }

    _recSamples = 0;
    _recStartMs = millis();
    _vuLevel = 0;
    _dcOffset = 0;
    _flatBlocks = 0;
    _flatWarn = false;
    _clipped = false;
    _curBuf = 0;
    _recording = true;
    // Lance la 1re capture async dans buffer 0
    M5Cardputer.Mic.record(_recBuf[0], REC_CHUNK, 16000);
    toast(L3("Enregistrement...", "Recording...", "Registrazione..."), 900);
  }

  void stopRecording(bool announce) {
    if (!_recording) return;
    _recording = false;
    // Attend la fin propre de la DMA en cours avant de fermer ES8311
    AudioFX::endMic();
    uint32_t dataBytes = _recSamples * 2u;
    uint8_t hdr[44];
    buildWavHeader(hdr, dataBytes, 16000);
    if (_recFile) {
      _recFile.seek(0);
      _recFile.write(hdr, 44);
      _recFile.flush();
      _recFile.close();
    }
    freeRecBufs();
    if (_recSamples == 0) {
      fs::FS* fs = STO.defaultFs();
      if (fs && _recPath.length()) fs->remove(_recPath.c_str());
      if (announce) toast(L3("Enreg. vide", "Empty recording", "Reg. vuota"), 1400);
    } else if (announce) {
      toast(_flatWarn ? L3("Alerte: signal plat!", "Alert: flat signal!", "Allerta: segnale piatto!") : (String(L3("Sauve ", "Saved ", "Salvato ")) + STO.baseName(_recPath)), 1800);
      AudioFX::ok();
    }
    reloadWavs();
  }

  void updateRecord(const InputState& in) {
    if (in.pEnter || in.pSpace) {
      if (_recording) stopRecording(true);
      else startRecording();
      return;
    }
    if (!_recording || !_recBuf[0] || !_recBuf[1]) return;

    // Synchronisation double-buffer M5Unified :
    // n'ecrit un buffer QUE lorsque la capture precedente est 100% terminee !
    if (M5Cardputer.Mic.isRecording()) return;

    int16_t* done = _recBuf[_curBuf];
    uint8_t nextIdx = _curBuf ^ 1;
    // Relance immediatement la DMA sur l'autre buffer (zero trou audio !)
    M5Cardputer.Mic.record(_recBuf[nextIdx], REC_CHUNK, 16000);
    _curBuf = nextIdx;

    // Analyse DC / flatline (bug GPIO46 -> 0xFFFF/0xFFF8) + filtre passe-haut doux
    int32_t sum = 0;
    int16_t mn = 32767, mx = -32768;
    for (size_t i = 0; i < REC_CHUNK; i++) {
      int16_t s = done[i];
      sum += s;
      if (s < mn) mn = s;
      if (s > mx) mx = s;
    }
    int blockDc = sum / (int)REC_CHUNK;
    _dcOffset = (_dcOffset * 7 + blockDc) / 8;
    if ((mx - mn) < 6) {
      if (_flatBlocks < 200) _flatBlocks++;
      if (_flatBlocks > 12) _flatWarn = true;
    } else {
      _flatBlocks = 0;
      _flatWarn = false;
    }

    int peak = 0;
    bool clipNow = false;
    for (size_t i = 0; i < REC_CHUNK; i++) {
      int32_t v = (int32_t)done[i] - _dcOffset;
      if (v > 32767) { v = 32767; clipNow = true; }
      else if (v < -32768) { v = -32768; clipNow = true; }
      done[i] = (int16_t)v;
      int a = (v < 0) ? -v : v;
      if (a > peak) peak = a;
    }
    _clipped = clipNow;
    _vuLevel = (_vuLevel * 2 + peak) / 3;
    _recFile.write((const uint8_t*)done, REC_CHUNK * sizeof(int16_t));
    _recSamples += REC_CHUNK;
  }

  // ---------- Piano ----------
  static const char* noteName(int midi) {
    static const char* const N[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    return N[((midi % 12) + 12) % 12];
  }

  int pianoKeyToSemi(char c) {
    c = (char)tolower((unsigned char)c);
    switch (c) {
      case 'a': return 0;  case 'w': return 1;
      case 's': return 2;  case 'e': return 3;
      case 'd': return 4;
      case 'f': return 5;  case 't': return 6;
      case 'g': return 7;  case 'y': return 8;
      case 'h': return 9;  case 'u': return 10;
      case 'j': return 11;
      case 'k': return 12; case 'o': return 13;
      case 'l': return 14; case 'p': return 15;
      case ';': return 16;
      default:  return -1;
    }
  }

  void updatePiano(const InputState& in) {
    if (in.pUp)   { _wave = (_wave + 1) % 4; AudioFX::click(); }
    if (in.pDown) { _wave = (_wave + 3) % 4; AudioFX::click(); }
    for (size_t i = 0; i < in.chars.length(); i++) {
      char c = in.chars[i];
      if (c == '-' || c == '_') { if (_octave > 2) _octave--; continue; }
      if (c == '=' || c == '+') { if (_octave < 6) _octave++; continue; }
      int semi = pianoKeyToSemi(c);
      if (semi >= 0) {
        int midi = (_octave + 1) * 12 + semi;
        _lastMidi = midi;
        _lastNoteMs = millis();
        AudioFX::pianoNote(midi, _wave, 340);
      }
    }
    if (_lastMidi >= 0 && millis() - _lastNoteMs > 380) _lastMidi = -1;
  }

  // ---------- Rythme ----------
  void updateDrums(const InputState& in) {
    if (in.pEnter || in.pSpace) {
      _patternRun = !_patternRun;
      _step = 0;
      _nextStepMs = millis();
      return;
    }
    if (in.pRight || in.pressed('=') || in.pressed('+')) {
      if (_bpm < 180) _bpm += 5;
    }
    if (in.pLeft || in.pressed('-') || in.pressed('_')) {
      if (_bpm > 70) _bpm -= 5;
    }
    for (size_t i = 0; i < in.chars.length(); i++) {
      char c = in.chars[i];
      if (c == '1') AudioFX::drum(0);
      else if (c == '2') AudioFX::drum(1);
      else if (c == '3') AudioFX::drum(2);
      else if (c == '4') AudioFX::drum(3);
    }
    if (_patternRun) {
      uint32_t stepMs = (uint32_t)(15000 / _bpm);
      if ((int32_t)(millis() - _nextStepMs) >= 0) {
        _nextStepMs = millis() + stepMs;
        if (STEP_KICK[_step])  AudioFX::drum(0);
        if (STEP_SNARE[_step]) AudioFX::drum(1);
        if (STEP_HAT[_step])   AudioFX::drum(2);
        if (STEP_CLAP[_step])  AudioFX::drum(3);
        _step = (_step + 1) % 16;
      }
    }
  }

  // ---------- Lecture WAV ----------
  void stopPlayback() { _wav.stop(); }

  void togglePlay() {
    if (_wav.isPlaying()) {
      stopPlayback();
      _playStatus = L3("Arrete", "Stopped", "Fermo");
      return;
    }
    if (_wavs.empty()) {
      _playStatus = L3("Aucun fichier .wav", "No .wav file", "Nessun file .wav");
      toast(_playStatus, 1400);
      return;
    }
    String p = String(DIR_MUSIC) + "/" + _wavs[(size_t)_sel].name;
    // NE PAS appeler AudioFX::ok() apres _wav.open() (perturbe l'I2S) !
    if (_wav.open(STO.defaultFs(), p, 5)) {
      _playStatus = (SYS.s.volume == 0) ? L3("Volume a 0% !", "Volume is 0%!", "Volume a 0%!") : _wavs[(size_t)_sel].name;
    } else {
      _playStatus = _wav.lastError();
      toast(_playStatus, 1800);
      AudioFX::err();
    }
  }

  void updatePlay(const InputState& in) {
    _wav.update();
    if (in.pressed('r')) { reloadWavs(); toast(L3("Liste actualisee", "List refreshed", "Elenco aggiornato"), 900); }
    int n = (int)_wavs.size();
    if (n > 0) {
      if (in.pDown && _sel < n - 1) { _sel++; AudioFX::navTick(); }
      if (in.pUp   && _sel > 0)     { _sel--; AudioFX::navTick(); }
      if (in.pEnter || in.pSpace) togglePlay();
    }
    if (in.pLeft)  SYS.setVolume((uint8_t)max(0, (int)SYS.s.volume - 16));
    if (in.pRight) SYS.setVolume((uint8_t)min(255, (int)SYS.s.volume + 16));
  }

  void draw() {
    const Theme& t = th();
    clearBg();
    const char* TABS[4] = {tr(StrId::AUD_TAB_REC), tr(StrId::AUD_TAB_PIANO), tr(StrId::AUD_TAB_DRUM), tr(StrId::AUD_TAB_PLAY)};
    drawTabBar(TABS, 4, _tab, CONTENT_Y + 1);
    int y0 = CONTENT_Y + 20;

    if (_tab == 0) {
      cardOutlined(8, y0 + 2, scrW() - 16, 68, t.surfaceContainer,
                   _recording ? t.danger : t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextDatum(middle_center);
      if (_recording) {
        if ((millis() / 350) % 2 == 0) CANVAS->fillCircle(scrW() / 2 - 54, y0 + 20, 5, t.danger);
        char buf[32];
        uint32_t s = _recSamples / 16000u;
        snprintf(buf, sizeof(buf), "REC %02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
        CANVAS->setTextColor(t.danger);
        CANVAS->drawString(buf, scrW() / 2 + 6, y0 + 20);
      } else {
        CANVAS->setTextColor(t.text);
        CANVAS->drawString(tr(StrId::AUD_READY), scrW() / 2, y0 + 20);
      }
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(_flatWarn ? t.amber : (_clipped ? t.danger : t.sub));
      const char* st = _flatWarn ? tr(StrId::AUD_FLAT_WARN)
                     : (_clipped ? tr(StrId::AUD_CLIP_WARN)
                     : "16kHz PCM mono -> /cardos/music");
      CANVAS->drawString(st, scrW() / 2, y0 + 38);
      float frac = _recording ? min(1.f, _vuLevel / 18000.f) : 0.f;
      progressBar(22, y0 + 48, scrW() - 44, 6, frac,
                  _clipped ? t.danger : (_recording ? t.primary : t.surfaceContainerHighest));
      char inf[40];
      snprintf(inf, sizeof(inf), "%u .wav  |  ES8311 OK (GPIO46)", (unsigned)_wavs.size());
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(inf, scrW() / 2, y0 + 61);
      CANVAS->setTextDatum(top_left);
      drawFooterBar(_recording ? tr(StrId::AUD_FOOTER_REC_ON) : tr(StrId::AUD_FOOTER_REC_IDLE));
    } else if (_tab == 1) {
      const char* WAVE_NAMES[4] = {L3("Sinus", "Sine", "Seno"), L3("Carre", "Square", "Quadra"), L3("Scie", "Saw", "Sega"), L3("Bruit", "Noise", "Rumore")};
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.text);
      char hdr[36];
      snprintf(hdr, sizeof(hdr), "C%d %s %s", _octave, WAVE_NAMES[_wave],
               _lastMidi >= 0 ? noteName(_lastMidi) : "--");
      CANVAS->drawString(hdr, 8, y0 + 2);
      CANVAS->setTextDatum(top_right);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(L3("-/+:Oct  H/B:Onde", "-/+:Oct  U/D:Wave", "-/+:Ott  S/G:Onda"), scrW() - 8, y0 + 2);
      CANVAS->setTextDatum(top_left);

      static const int WHITE_SEMI[10] = {0,2,4,5,7,9,11,12,14,16};
      static const char* WHITE_KEY = "asdfghjkl;";
      static const int BLACK_POS[7] = {0,1,3,4,5,7,8};
      static const int BLACK_SEMI[7] = {1,3,6,8,10,13,15};
      static const char* BLACK_KEY = "wetyuop";
      int wx = 10, wy = y0 + 14, ww = 21, wh = 62;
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
      int bw = 13, bh = 36;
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
      CANVAS->setTextDatum(top_left);
      drawFooterBar(tr(StrId::AUD_FOOTER_PIANO));
    } else if (_tab == 2) {
      CANVAS->setFont(&fonts::Font0);
      char hdr[32];
      snprintf(hdr, sizeof(hdr), "%s  %d BPM", _patternRun ? "PLAY" : "PAUSE", _bpm);
      CANVAS->setTextColor(_patternRun ? t.ok : t.text);
      CANVAS->drawString(hdr, 8, y0 + 2);
      CANVAS->setTextDatum(top_right);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("1-4:Pads  -/+:BPM", scrW() - 8, y0 + 2);
      CANVAS->setTextDatum(top_left);

      int sy = y0 + 16;
      static const char* const LBL[4] = {"K", "S", "H", "C"};
      const bool* pat[4] = {STEP_KICK, STEP_SNARE, STEP_HAT, STEP_CLAP};
      uint32_t cols[4] = {t.primary, t.secondary, t.amber, t.danger};
      for (int r = 0; r < 4; r++) {
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(LBL[r], 8, sy + r * 14 + 2);
        for (int c = 0; c < 16; c++) {
          int x = 22 + c * 13;
          bool on = pat[r][c];
          bool cur = _patternRun && ((_step + 15) % 16) == c;
          uint32_t bg = cur ? 0xFFFFFF : (on ? cols[r] : t.surfaceContainer);
          CANVAS->fillRoundRect(x, sy + r * 14, 11, 11, 3, bg);
        }
      }
      drawFooterBar(tr(StrId::AUD_FOOTER_DRUM));
    } else {
      std::vector<String> labels;
      for (size_t i = 0; i < _wavs.size(); i++) {
        labels.push_back(_wavs[i].name + "  " + STO.fmtSize(_wavs[i].size));
      }
      if (labels.empty()) labels.push_back(L3("(aucun .wav dans /cardos/music)", "(no .wav in /cardos/music)", "(nessun .wav in /cardos/music)"));
      _scroll = drawMenuList(4, y0, scrW() - 8, 13, labels, _sel, _scroll, t.primaryContainer, 24);
      if (_wav.isPlaying()) {
        progressBar(6, scrH() - 19, scrW() - 12, 4, _wav.progress(), t.primary);
        char info[44];
        uint32_t el = _wav.elapsedSec();
        uint32_t du = _wav.durationSec();
        snprintf(info, sizeof(info), "%02u:%02u/%02u:%02u  VOL %d%%  ENT:Stop",
                 (unsigned)(el / 60), (unsigned)(el % 60),
                 (unsigned)(du / 60), (unsigned)(du % 60),
                 (int)(SYS.s.volume * 100 / 255));
        drawFooterBar(info, t.ok);
      } else {
        char fb[44];
        snprintf(fb, sizeof(fb), L3("ENT:Lire  < >:Vol %d%%  r:Maj", "ENT:Play  < >:Vol %d%%  r:Ref", "ENT:Play  < >:Vol %d%%  r:Agg"), (int)(SYS.s.volume * 100 / 255));
        drawFooterBar(_playStatus.length() ? _playStatus.c_str() : fb,
                      _playStatus.length() ? t.amber : t.sub);
      }
    }
  }
};

const bool AudioApp::STEP_KICK[16]  = {1,0,0,0, 1,0,0,0, 1,0,0,0, 1,0,0,0};
const bool AudioApp::STEP_SNARE[16] = {0,0,0,0, 1,0,0,0, 0,0,0,0, 1,0,0,0};
const bool AudioApp::STEP_HAT[16]   = {1,0,1,0, 1,0,1,0, 1,0,1,0, 1,0,1,1};
const bool AudioApp::STEP_CLAP[16]  = {0,0,0,0, 0,0,0,0, 0,0,0,0, 1,0,0,1};

AppBase* createAudioApp() { return new AudioApp(); }
