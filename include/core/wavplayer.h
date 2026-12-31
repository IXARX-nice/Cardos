#pragma once
#include <Arduino.h>
#include <FS.h>
#include "core/logic.h"

// Lecteur WAV en streaming double-buffer (~5 Ko de RAM total).
// Compatible ESP32-S3 sans PSRAM : supporte PCM 8/16 bits mono/stereo
// quelle que soit la taille du fichier sur SD ou LittleFS.
class WavStreamer {
public:
  bool open(fs::FS* fs, const String& path, int channel = 5);
  // A appeler a chaque frame dans onUpdate(). Retourne true si lecture active.
  bool update();
  void stop();

  bool isPlaying() const { return _playing; }
  float progress() const;
  uint32_t elapsedSec() const;
  uint32_t durationSec() const { return _info.durationMs / 1000u; }
  uint32_t sampleRate() const { return _info.sampleRate; }
  uint16_t channels() const { return _info.channels; }
  uint16_t bitsPerSample() const { return _info.bitsPerSample; }
  const char* lastError() const { return _err; }

private:
  static constexpr size_t CHUNK_SAMPLES = 1024; // 1024 int16 par buffer (2 Ko)
  File _file;
  CardLogic::WavInfo _info;
  int _channel = 5;
  bool _playing = false;
  uint32_t _bytesRead = 0;
  uint32_t _startMs = 0;
  int _bufIdx = 0;
  int16_t* _buf[2] = {nullptr, nullptr};
  uint8_t* _u8Tmp = nullptr;
  const char* _err = "";
  bool queueNextChunk();
  void releaseBuffers();
};
