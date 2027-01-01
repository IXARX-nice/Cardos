#pragma once
#include <Arduino.h>
#include <FS.h>
#include "core/logic.h"

// Lecteur WAV en streaming triple-buffer (~6 Ko RAM total).
// Compatible ESP32-S3 sans PSRAM : supporte PCM 8/16 bits mono/stereo,
// chunks RIFF/LIST/INFO/JUNK de taille arbitraire (scan jusqu'a 4 Ko).
class WavStreamer {
public:
  bool open(fs::FS* fs, const String& path, int channel = 5);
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
  static constexpr int NUM_BUFS = 3;
  static constexpr size_t CHUNK_SAMPLES = 1024; // 2 Ko / buffer -> 6 Ko total
  File _file;
  CardLogic::WavInfo _info;
  int _channel = 5;
  bool _playing = false;
  uint32_t _bytesRead = 0;
  uint32_t _startMs = 0;
  int _bufIdx = 0;
  int16_t* _buf[NUM_BUFS] = {nullptr, nullptr, nullptr};
  uint8_t* _u8Tmp = nullptr;
  const char* _err = "";
  bool parseHeaderStream();
  bool queueNextChunk();
  void releaseBuffers();
};
