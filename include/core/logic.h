#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

// =============================================================================
// CardOS ADV — Logique pure partagee (zero dependance Arduino/M5)
// Compatible C++11 ESP32-S3 ET tests unitaires virtuels sur hote (g++ -std=c++11)
// =============================================================================

namespace CardLogic {

// ---------- Timers / wrap-safe 32-bit millis() ----------
inline bool timerExpired(int32_t endMs, uint32_t nowMs) {
  return (int32_t)(nowMs - (uint32_t)endMs) >= 0;
}

inline uint32_t timerRemainingMs(int32_t endMs, uint32_t nowMs) {
  int32_t rem = (int32_t)((uint32_t)endMs - nowMs);
  return (rem > 0) ? (uint32_t)rem : 0u;
}

inline void formatDurationHms(uint32_t ms, char* out, size_t cap) {
  if (!out || cap == 0) return;
  uint32_t s = ms / 1000u;
  snprintf(out, cap, "%02u:%02u:%02u", (unsigned)(s / 3600u),
           (unsigned)((s / 60u) % 60u), (unsigned)(s % 60u));
}

inline void formatDurationMs(uint32_t ms, char* out, size_t cap) {
  if (!out || cap == 0) return;
  uint32_t s = ms / 1000u;
  snprintf(out, cap, "%02u:%02u", (unsigned)(s / 60u), (unsigned)(s % 60u));
}

// ---------- Auto-dim / economie ecran ----------
inline uint8_t normalizeDimTimeout(uint8_t sec) {
  if (sec == 0) return 0;
  if (sec <= 10) return 10;
  if (sec <= 15) return 15;
  if (sec <= 20) return 20;
  if (sec <= 25) return 25;
  return 30;
}

inline bool shouldDimScreen(bool torchOn, uint8_t dimTimeoutSec,
                            uint32_t nowMs, uint32_t lastActivityMs) {
  if (torchOn || dimTimeoutSec == 0) return false;
  uint32_t idleMs = nowMs - lastActivityMs;
  return idleMs >= (uint32_t)dimTimeoutSec * 1000u;
}

// ---------- Validation chemin fond d'ecran BMP ----------
inline char lowerAscii(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

inline bool isValidWallpaperPath(const char* path) {
  if (!path || path[0] != '/') return false;
  size_t len = strlen(path);
  if (len < 6 || len > 120) return false;
  if (strstr(path, "..") != nullptr) return false;
  if (lowerAscii(path[len - 4]) != '.' ||
      lowerAscii(path[len - 3]) != 'b' ||
      lowerAscii(path[len - 2]) != 'm' ||
      lowerAscii(path[len - 1]) != 'p') {
    return false;
  }
  return true;
}

// ---------- Parseur RIFF/WAVE streaming (supporte chunks LIST/INFO/JUNK) ----------
struct WavInfo {
  uint32_t sampleRate;
  uint16_t channels;
  uint16_t bitsPerSample;
  uint32_t dataOffset;
  uint32_t dataSize;
  uint32_t durationMs;
  uint32_t byteRate;
  bool valid;
};

inline uint16_t readLe16(const uint8_t* p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

inline uint32_t readLe32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

inline bool parseWavHeader(const uint8_t* buf, size_t len, WavInfo& out) {
  out.sampleRate = 0;
  out.channels = 0;
  out.bitsPerSample = 0;
  out.dataOffset = 0;
  out.dataSize = 0;
  out.durationMs = 0;
  out.byteRate = 0;
  out.valid = false;
  if (!buf || len < 44) return false;
  if (memcmp(buf, "RIFF", 4) != 0 || memcmp(buf + 8, "WAVE", 4) != 0) return false;

  bool hasFmt = false;
  bool hasData = false;
  uint16_t audioFmt = 0;
  size_t pos = 12;
  while (pos + 8 <= len) {
    const uint8_t* cid = buf + pos;
    uint32_t csize = readLe32(buf + pos + 4);
    size_t body = pos + 8;
    if (memcmp(cid, "fmt ", 4) == 0) {
      if (csize < 16 || body + 16 > len) return false;
      audioFmt = readLe16(buf + body + 0);
      out.channels = readLe16(buf + body + 2);
      out.sampleRate = readLe32(buf + body + 4);
      out.byteRate = readLe32(buf + body + 8);
      out.bitsPerSample = readLe16(buf + body + 14);
      hasFmt = true;
    } else if (memcmp(cid, "data", 4) == 0) {
      out.dataOffset = (uint32_t)body;
      out.dataSize = csize;
      hasData = true;
      break;
    }
    // Chunks alignes sur 2 octets selon la spec RIFF
    uint32_t step = csize + (csize & 1u);
    if (body + step < body) return false; // anti-overflow
    pos = body + step;
  }

  if (!hasFmt || !hasData) return false;
  if (audioFmt != 1) return false; // PCM non compresse uniquement
  if (out.channels != 1 && out.channels != 2) return false;
  if (out.bitsPerSample != 8 && out.bitsPerSample != 16) return false;
  if (out.sampleRate < 4000 || out.sampleRate > 96000) return false;

  uint32_t expectedByteRate = out.sampleRate * (uint32_t)out.channels * (uint32_t)(out.bitsPerSample / 8);
  if (out.byteRate == 0) out.byteRate = expectedByteRate;
  if (out.byteRate > 0) {
    out.durationMs = (uint32_t)(((uint64_t)out.dataSize * 1000ULL) / (uint64_t)out.byteRate);
  }
  out.valid = true;
  return true;
}

inline void convertU8ToS16(const uint8_t* src, int16_t* dst, size_t count) {
  for (size_t i = 0; i < count; i++) {
    dst[i] = (int16_t)(((int)src[i] - 128) << 8);
  }
}

// ---------- Audit defensif de mot de passe (local, zero reseau) ----------
struct PwMetrics {
  int charsetSize;
  double entropyBits;
  double crackSeconds;
  int level; // 0=tres faible .. 5=blindage
  bool hasLower;
  bool hasUpper;
  bool hasDigit;
  bool hasSymbol;
  const char* verdict;
};

inline bool isPwSymbol(unsigned char c) {
  return (c >= 32 && c <= 126) &&
         !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'));
}

inline PwMetrics evaluatePassword(const char* pw, size_t len, double triesPerSec) {
  PwMetrics m;
  m.charsetSize = 0;
  m.entropyBits = 0.0;
  m.crackSeconds = 0.0;
  m.level = 0;
  m.hasLower = false;
  m.hasUpper = false;
  m.hasDigit = false;
  m.hasSymbol = false;
  m.verdict = "Vide";
  if (!pw || len == 0) return m;

  for (size_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)pw[i];
    if (c >= 'a' && c <= 'z') m.hasLower = true;
    else if (c >= 'A' && c <= 'Z') m.hasUpper = true;
    else if (c >= '0' && c <= '9') m.hasDigit = true;
    else if (isPwSymbol(c)) m.hasSymbol = true;
  }
  if (m.hasLower) m.charsetSize += 26;
  if (m.hasUpper) m.charsetSize += 26;
  if (m.hasDigit) m.charsetSize += 10;
  if (m.hasSymbol) m.charsetSize += 33;
  if (m.charsetSize < 1) m.charsetSize = 1;

  m.entropyBits = (double)len * (log((double)m.charsetSize) / log(2.0));
  double speed = (triesPerSec > 1.0) ? triesPerSec : 1.0;
  // Evite l'overflow double pour les tres grands mots de passe
  double log2Combos = m.entropyBits - 1.0; // moyenne = 50% de l'espace
  if (log2Combos > 100.0) {
    m.crackSeconds = 1e20;
  } else if (log2Combos <= 0.0) {
    m.crackSeconds = 0.0;
  } else {
    m.crackSeconds = pow(2.0, log2Combos) / speed;
  }

  if (m.entropyBits < 28.0) { m.level = 0; m.verdict = "Tres faible"; }
  else if (m.entropyBits < 36.0) { m.level = 1; m.verdict = "Faible"; }
  else if (m.entropyBits < 50.0) { m.level = 2; m.verdict = "Moyen"; }
  else if (m.entropyBits < 65.0) { m.level = 3; m.verdict = "Solide"; }
  else if (m.entropyBits < 85.0) { m.level = 4; m.verdict = "Fort"; }
  else { m.level = 5; m.verdict = "Blindage"; }
  return m;
}

inline void formatCrackDuration(double sec, char* out, size_t cap) {
  if (!out || cap == 0) return;
  if (sec < 1.0) snprintf(out, cap, "< 1 s");
  else if (sec < 60.0) snprintf(out, cap, "%.0f s", sec);
  else if (sec < 3600.0) snprintf(out, cap, "%.1f min", sec / 60.0);
  else if (sec < 86400.0) snprintf(out, cap, "%.1f h", sec / 3600.0);
  else if (sec < 31557600.0) snprintf(out, cap, "%.1f j", sec / 86400.0);
  else if (sec < 31557600.0 * 1000.0) snprintf(out, cap, "%.0f ans", sec / 31557600.0);
  else snprintf(out, cap, "> 1000 ans");
}

// ---------- Physique bornees (Flappy & GeoDash) ----------
inline float clampFloat(float v, float lo, float hi) {
  return (v < lo) ? lo : (v > hi ? hi : v);
}

inline float flappyStepVy(float vy, float dtMs) {
  float dt = clampFloat(dtMs, 1.f, 50.f);
  return clampFloat(vy + 0.28f * (dt / 16.f), -4.5f, 4.8f);
}

inline bool geoCanJump(bool onGround, uint32_t coyoteMs, uint32_t bufferMs) {
  return (onGround || coyoteMs > 0) && bufferMs > 0;
}

// ---------- Regle de navigation directe ----------
inline bool allowDirectNav(bool textMode, bool ctrl, bool alt, bool fn) {
  return !textMode && !ctrl && !alt && !fn;
}

// Backtick physique : Esc sans Fn sauf combinaison Ctrl/Alt/Shift
inline bool allowBacktickAsEsc(bool ctrl, bool alt, bool shift) {
  return !ctrl && !alt && !shift;
}

} // namespace CardLogic
