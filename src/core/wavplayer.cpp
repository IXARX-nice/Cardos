#include "core/wavplayer.h"
#include <M5Cardputer.h>

void WavStreamer::releaseBuffers() {
  for (int i = 0; i < 2; i++) {
    if (_buf[i]) {
      free(_buf[i]);
      _buf[i] = nullptr;
    }
  }
  if (_u8Tmp) {
    free(_u8Tmp);
    _u8Tmp = nullptr;
  }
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

bool WavStreamer::open(fs::FS* fs, const String& path, int channel) {
  stop();
  _err = "";
  _channel = channel;
  if (!fs) { _err = "Stockage indispo"; return false; }

  _file = fs->open(path.c_str(), "r");
  if (!_file || _file.isDirectory()) {
    if (_file) _file.close();
    _err = "Fichier illisible";
    return false;
  }

  // Lit jusqu'a 256 octets pour trouver les chunks fmt + data (meme avec LIST/INFO)
  uint8_t hdr[256];
  size_t hdrLen = _file.read(hdr, sizeof(hdr));
  if (!CardLogic::parseWavHeader(hdr, hdrLen, _info)) {
    _file.close();
    _err = "WAV PCM invalide";
    return false;
  }

  // Borne dataSize a la taille reelle du fichier
  uint32_t fsize = (uint32_t)_file.size();
  if (_info.dataOffset >= fsize) {
    _file.close();
    _err = "WAV vide";
    return false;
  }
  uint32_t avail = fsize - _info.dataOffset;
  if (_info.dataSize == 0 || _info.dataSize > avail) _info.dataSize = avail;
  if (_info.byteRate > 0) {
    _info.durationMs = (uint32_t)(((uint64_t)_info.dataSize * 1000ULL) / (uint64_t)_info.byteRate);
  }

  // Alloue les 2 petits buffers de streaming (2 x 2 Ko = 4 Ko)
  for (int i = 0; i < 2; i++) {
    _buf[i] = (int16_t*)malloc(CHUNK_SAMPLES * sizeof(int16_t));
    if (!_buf[i]) {
      _file.close();
      releaseBuffers();
      _err = "RAM saturee";
      return false;
    }
  }
  if (_info.bitsPerSample == 8) {
    _u8Tmp = (uint8_t*)malloc(CHUNK_SAMPLES);
    if (!_u8Tmp) {
      _file.close();
      releaseBuffers();
      _err = "RAM saturee";
      return false;
    }
  }

  // Place le curseur exactement au debut des donnees PCM
  if (!_file.seek(_info.dataOffset)) {
    _file.close();
    releaseBuffers();
    _err = "Seek impossible";
    return false;
  }

  // S'assure que le micro est libere (codec ES8311 partage sur l'ADV)
  if (M5Cardputer.Mic.isEnabled()) M5Cardputer.Mic.end();
  if (!M5Cardputer.Speaker.isEnabled()) M5Cardputer.Speaker.begin();

  _bytesRead = 0;
  _bufIdx = 0;
  _playing = true;
  _startMs = millis();

  // Pre-remplit les 2 slots de la file M5Unified
  queueNextChunk();
  if (_bytesRead < _info.dataSize) queueNextChunk();
  if (_bytesRead == 0) {
    stop();
    _err = "Aucune donnee audio";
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
    // Aligne sur la taille d'un frame (2 octets * nb canaux)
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
  bool ok = M5Cardputer.Speaker.playRaw(dst, samples, _info.sampleRate,
                                        _info.channels == 2, 1, _channel, false);
  if (ok) _bufIdx ^= 1;
  return ok;
}

bool WavStreamer::update() {
  if (!_playing) return false;
  int q = M5Cardputer.Speaker.isPlaying(_channel);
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
  if (f < 0.f) f = 0.f;
  if (f > 1.f) f = 1.f;
  return f;
}

uint32_t WavStreamer::elapsedSec() const {
  if (!_playing) return 0;
  return (millis() - _startMs) / 1000u;
}
