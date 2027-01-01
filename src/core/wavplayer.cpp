#include "core/wavplayer.h"
#include "core/audio.h"
#include "core/system.h"
#include <M5Cardputer.h>
#include <string.h>
#include "core/i18n.h"

static uint16_t rle16(const uint8_t* p) {
  return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static uint32_t rle32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void WavStreamer::releaseBuffers() {
  for (int i = 0; i < NUM_BUFS; i++) {
    if (_buf[i]) { free(_buf[i]); _buf[i] = nullptr; }
  }
  if (_u8Tmp) { free(_u8Tmp); _u8Tmp = nullptr; }
}

void WavStreamer::stop() {
  if (_playing) {
    M5Cardputer.Speaker.stop(_channel);
  }
  if (_file) {
    _file.close();
  }
  _playing = false;
  _bytesRead = 0;
  releaseBuffers();
}

// Parse les chunks RIFF/WAVE en streaming (gere LIST/INFO/bext/ID3 de toute taille)
bool WavStreamer::parseHeaderStream() {
  _info = {};
  uint8_t riff[12];
  if (!_file.seek(0) || _file.read(riff, 12) != 12) return false;
  if (memcmp(riff, "RIFF", 4) != 0 || memcmp(riff + 8, "WAVE", 4) != 0) return false;

  uint32_t fsize = (uint32_t)_file.size();
  bool hasFmt = false, hasData = false;
  uint16_t audioFmt = 0;
  uint32_t pos = 12;

  for (int iter = 0; iter < 32 && pos + 8 <= fsize; iter++) {
    if (!_file.seek(pos)) return false;
    uint8_t ch[8];
    if (_file.read(ch, 8) != 8) return false;
    uint32_t csize = rle32(ch + 4);
    uint32_t body = pos + 8;

    if (memcmp(ch, "fmt ", 4) == 0 && csize >= 16) {
      uint8_t fb[16];
      if (_file.read(fb, 16) != 16) return false;
      audioFmt = rle16(fb + 0);
      _info.channels = rle16(fb + 2);
      _info.sampleRate = rle32(fb + 4);
      _info.byteRate = rle32(fb + 8);
      _info.bitsPerSample = rle16(fb + 14);
      hasFmt = true;
    } else if (memcmp(ch, "data", 4) == 0) {
      _info.dataOffset = body;
      _info.dataSize = csize;
      hasData = true;
      break;
    }

    uint32_t step = csize + (csize & 1u);
    if (body + step < body) return false;
    pos = body + step;
  }

  if (!hasFmt || !hasData) return false;
  if (audioFmt != 1) return false; // PCM non compresse uniquement
  if (_info.channels != 1 && _info.channels != 2) return false;
  if (_info.bitsPerSample != 8 && _info.bitsPerSample != 16) return false;
  if (_info.sampleRate < 4000 || _info.sampleRate > 96000) return false;
  if (_info.byteRate == 0) {
    _info.byteRate = _info.sampleRate * _info.channels * (_info.bitsPerSample / 8);
  }
  _info.valid = true;
  return true;
}

bool WavStreamer::open(fs::FS* fs, const String& path, int channel) {
  stop();
  _err = "";
  _channel = channel;
  if (!fs) { _err = L3("Stockage indispo", "Storage unavail.", "Archivio non disp."); return false; }
  _file = fs->open(path.c_str(), "r");
  if (!_file || _file.isDirectory()) {
    if (_file) _file.close();
    _err = L3("Fichier illisible", "Unreadable file", "File illeggibile");
    return false;
  }
  if (!parseHeaderStream()) {
    _file.close();
    _err = L3("WAV PCM invalide", "Invalid PCM WAV", "WAV PCM non valido");
    return false;
  }
  uint32_t fsize = (uint32_t)_file.size();
  if (_info.dataOffset >= fsize) {
    _file.close();
    _err = L3("WAV vide", "Empty WAV", "WAV vuoto");
    return false;
  }
  uint32_t avail = fsize - _info.dataOffset;
  if (_info.dataSize == 0 || _info.dataSize > avail) _info.dataSize = avail;
  if (_info.byteRate > 0) {
    _info.durationMs = (uint32_t)(((uint64_t)_info.dataSize * 1000ULL) / (uint64_t)_info.byteRate);
  }

  for (int i = 0; i < NUM_BUFS; i++) {
    _buf[i] = (int16_t*)malloc(CHUNK_SAMPLES * sizeof(int16_t));
    if (!_buf[i]) {
      _file.close();
      releaseBuffers();
      _err = L3("RAM saturee", "RAM full", "RAM piena");
      return false;
    }
  }
  if (_info.bitsPerSample == 8) {
    _u8Tmp = (uint8_t*)malloc(CHUNK_SAMPLES);
    if (!_u8Tmp) {
      _file.close();
      releaseBuffers();
      _err = L3("RAM saturee", "RAM full", "RAM piena");
      return false;
    }
  }

  if (!_file.seek(_info.dataOffset)) {
    _file.close();
    releaseBuffers();
    _err = L3("Seek impossible", "Seek failed", "Seek fallito");
    return false;
  }

  // Libere le micro ES8311, reactive le HP et restaure le volume !
  AudioFX::ensureSpeaker();
  M5Cardputer.Speaker.stop(_channel);
  if (SYS.s.volume == 0) {
    _err = L3("Volume a 0% !", "Volume is 0%!", "Volume a 0%!");
  }

  _bytesRead = 0;
  _bufIdx = 0;
  _playing = true;
  _startMs = millis();

  // Pre-remplit 2 slots sur 3 (le 3e reste libre pendant le DMA)
  queueNextChunk();
  if (_bytesRead < _info.dataSize) queueNextChunk();
  if (_bytesRead == 0) {
    stop();
    _err = L3("Aucune donnee audio", "No audio data", "Nessun dato audio");
    return false;
  }
  return true;
}

bool WavStreamer::queueNextChunk() {
  if (!_file || _bytesRead >= _info.dataSize) return false;
  uint32_t rem = _info.dataSize - _bytesRead;
  int16_t* dst = _buf[_bufIdx];
  size_t samples = 0;

  if (_info.bitsPerSample == 16) {
    size_t wantBytes = CHUNK_SAMPLES * sizeof(int16_t);
    if (wantBytes > rem) wantBytes = rem;
    size_t frameBytes = (size_t)_info.channels * 2u;
    wantBytes = (wantBytes / frameBytes) * frameBytes;
    if (wantBytes == 0) { _bytesRead = _info.dataSize; return false; }
    size_t got = _file.read((uint8_t*)dst, wantBytes);
    if (got == 0) { _bytesRead = _info.dataSize; return false; }
    got = (got / frameBytes) * frameBytes;
    _bytesRead += (uint32_t)got;
    samples = got / sizeof(int16_t);
  } else {
    size_t wantBytes = CHUNK_SAMPLES;
    if (wantBytes > rem) wantBytes = rem;
    size_t frameBytes = (size_t)_info.channels;
    wantBytes = (wantBytes / frameBytes) * frameBytes;
    if (wantBytes == 0) { _bytesRead = _info.dataSize; return false; }
    size_t got = _file.read(_u8Tmp, wantBytes);
    if (got == 0) { _bytesRead = _info.dataSize; return false; }
    got = (got / frameBytes) * frameBytes;
    CardLogic::convertU8ToS16(_u8Tmp, dst, got);
    _bytesRead += (uint32_t)got;
    samples = got;
  }

  if (samples == 0) return false;
  // M5Unified queue: false = ne stoppe pas le chunk precedent
  bool ok = M5Cardputer.Speaker.playRaw(dst, samples, _info.sampleRate,
                                        _info.channels == 2, 1, _channel, false);
  if (ok) _bufIdx = (_bufIdx + 1) % NUM_BUFS;
  return ok;
}

bool WavStreamer::update() {
  if (!_playing) return false;
  int q = M5Cardputer.Speaker.isPlaying(_channel);
  // Maintient 2 chunks en file (avec 3 buffers tournants => zero ecrasement DMA)
  while (q < 2 && _bytesRead < _info.dataSize) {
    if (!queueNextChunk()) break;
    q = M5Cardputer.Speaker.isPlaying(_channel);
  }
  if (_bytesRead >= _info.dataSize && M5Cardputer.Speaker.isPlaying(_channel) == 0) {
    stop();
    return false;
  }
  return _playing;
}

float WavStreamer::progress() const {
  if (_info.dataSize == 0) return 0.f;
  float f = (float)_bytesRead / (float)_info.dataSize;
  return f < 0.f ? 0.f : (f > 1.f ? 1.f : f);
}

uint32_t WavStreamer::elapsedSec() const {
  return _playing ? ((millis() - _startMs) / 1000u) : 0u;
}
