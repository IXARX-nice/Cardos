#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

// =============================================================================
// CardOS ADV v2.1.0 (Cyberdeck Update) — Logique pure C++11 (host-testable)
// Zero dependance Arduino / M5Stack — compilable avec g++ -Wall -Wextra -Werror
// =============================================================================

namespace CardLogic3 {

inline char toLowerAscii(char c) {
  return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

// ---------- Score fuzzy simple pour la Command Palette (Ctrl+K) ----------
// Retourne -1 si pas de correspondance, sinon >= 0 (plus grand = meilleur match)
inline int fuzzyScore(const char* pattern, const char* candidate) {
  if (!pattern || !candidate) return -1;
  if (!pattern[0]) return 1;
  int score = 0;
  int streak = 0;
  const char* p = pattern;
  const char* c = candidate;
  bool atWordStart = true;
  while (*p && *c) {
    char pc = toLowerAscii(*p);
    char cc = toLowerAscii(*c);
    if (pc == cc) {
      streak++;
      score += 10 + (streak * 5) + (atWordStart ? 12 : 0);
      p++;
    } else {
      streak = 0;
      score -= 1;
    }
    atWordStart = (*c == ' ' || *c == '_' || *c == '-' || *c == '/' || *c == ':');
    c++;
  }
  if (*p != '\0') return -1;
  if (score < 0) score = 0;
  return score;
}

// ---------- En-tetes libpcap little-endian (LINKTYPE_IEEE802_11 = 105) ----------
inline void writeU16LE(uint8_t* dst, uint16_t v) {
  dst[0] = (uint8_t)(v & 0xFFu);
  dst[1] = (uint8_t)((v >> 8) & 0xFFu);
}

inline void writeU32LE(uint8_t* dst, uint32_t v) {
  dst[0] = (uint8_t)(v & 0xFFu);
  dst[1] = (uint8_t)((v >> 8) & 0xFFu);
  dst[2] = (uint8_t)((v >> 16) & 0xFFu);
  dst[3] = (uint8_t)((v >> 24) & 0xFFu);
}

inline void pcapGlobalHeader(uint8_t out[24], uint32_t snaplen = 256, uint32_t linkType = 105) {
  writeU32LE(out + 0,  0xA1B2C3D4u); // magic LE
  writeU16LE(out + 4,  2);           // version major
  writeU16LE(out + 6,  4);           // version minor
  writeU32LE(out + 8,  0);           // thiszone
  writeU32LE(out + 12, 0);           // sigfigs
  writeU32LE(out + 16, snaplen);     // snaplen
  writeU32LE(out + 20, linkType);    // 105 = IEEE 802.11
}

inline void pcapPacketHeader(uint8_t out[16], uint32_t tsSec, uint32_t tsUsec,
                             uint32_t inclLen, uint32_t origLen) {
  writeU32LE(out + 0,  tsSec);
  writeU32LE(out + 4,  tsUsec);
  writeU32LE(out + 8,  inclLen);
  writeU32LE(out + 12, origLen);
}

// ---------- DNS Sinkhole : correspondance domaine / sous-domaine ----------
inline bool domainEqualsIgnoreCase(const char* a, const char* b) {
  while (*a && *b) {
    if (toLowerAscii(*a) != toLowerAscii(*b)) return false;
    a++; b++;
  }
  return (*a == '\0' && *b == '\0');
}

inline bool domainMatchesRule(const char* domain, const char* rule) {
  if (!domain || !rule || !domain[0] || !rule[0]) return false;
  if (domainEqualsIgnoreCase(domain, rule)) return true;
  size_t dl = strlen(domain);
  size_t rl = strlen(rule);
  if (dl <= rl + 1) return false;
  size_t off = dl - rl;
  if (domain[off - 1] != '.') return false;
  return domainEqualsIgnoreCase(domain + off, rule);
}

// Parse un nom DNS (labels non compresses) a partir de pkt[off], retourne la position suivante
inline size_t parseDnsName(const uint8_t* pkt, size_t pktLen, size_t off, char* out, size_t outCap) {
  if (!pkt || !out || outCap == 0) return 0;
  size_t op = 0;
  size_t pos = off;
  while (pos < pktLen) {
    uint8_t len = pkt[pos++];
    if (len == 0) {
      out[op] = '\0';
      return pos;
    }
    if ((len & 0xC0u) == 0xC0u) return 0; // compression non attendue en question
    if (pos + len > pktLen) return 0;
    if (op > 0 && op + 1 < outCap) out[op++] = '.';
    for (uint8_t i = 0; i < len && op + 1 < outCap; i++) {
      out[op++] = (char)pkt[pos + i];
    }
    pos += len;
  }
  out[op] = '\0';
  return 0;
}

// ---------- Detection de magic bytes (inspecteur HEX / BIN) ----------
inline const char* detectMagic(const uint8_t* buf, size_t len) {
  if (!buf || len == 0) return "EMPTY";
  if (len >= 4 && buf[0] == 0x7F && buf[1] == 'E' && buf[2] == 'L' && buf[3] == 'F') return "ELF";
  if (len >= 4 && buf[0] == 0x89 && buf[1] == 'P' && buf[2] == 'N' && buf[3] == 'G') return "PNG";
  if (len >= 2 && buf[0] == 'B' && buf[1] == 'M') return "BMP";
  if (len >= 4 && buf[0] == 'P' && buf[1] == 'K' && buf[2] == 0x03 && buf[3] == 0x04) return "ZIP/CAPP";
  if (len >= 4 && ((buf[0] == 0xD4 && buf[1] == 0xC3 && buf[2] == 0xB2 && buf[3] == 0xA1) ||
                   (buf[0] == 0xA1 && buf[1] == 0xB2 && buf[2] == 0xC3 && buf[3] == 0xD4))) return "PCAP";
  if (len >= 12 && memcmp(buf, "RIFF", 4) == 0 && memcmp(buf + 8, "WAVE", 4) == 0) return "WAV";
  if (len >= 4 && memcmp(buf, "%PDF", 4) == 0) return "PDF";
  if (len >= 2 && buf[0] == 0x1F && buf[1] == 0x8B) return "GZIP";
  if (len >= 4 && buf[0] == 0xE9 && (buf[3] == 0x40 || buf[3] == 0x42)) return "ESP32-BIN";
  if (len >= 1 && buf[0] == 0xE9) return "ESP-IMG";
  size_t printable = 0;
  size_t check = len < 64 ? len : 64;
  for (size_t i = 0; i < check; i++) {
    uint8_t c = buf[i];
    if ((c >= 32 && c < 127) || c == '\n' || c == '\r' || c == '\t') printable++;
  }
  return (printable * 100 >= check * 85) ? "TEXT" : "BINARY";
}

// ---------- Extracteur de chaines ASCII lisibles ----------
inline size_t extractStrings(const uint8_t* data, size_t len, size_t minLen,
                             char* out, size_t outCap) {
  if (!data || !out || outCap == 0) return 0;
  size_t op = 0;
  size_t runStart = 0;
  size_t runLen = 0;
  size_t count = 0;
  for (size_t i = 0; i <= len; i++) {
    bool isPr = (i < len) && (data[i] >= 32 && data[i] < 127);
    if (isPr) {
      if (runLen == 0) runStart = i;
      runLen++;
    } else {
      if (runLen >= minLen && op + 2 < outCap) {
        if (count > 0 && op + 1 < outCap) out[op++] = '\n';
        for (size_t k = 0; k < runLen && op + 1 < outCap; k++) {
          out[op++] = (char)data[runStart + k];
        }
        count++;
      }
      runLen = 0;
    }
  }
  out[op] = '\0';
  return count;
}

// ---------- Parseur NMEA $GPGGA / $GNGGA pour traces GNSS GPX ----------
inline double nmeaCoordToDeg(const char* val, char dir) {
  if (!val || !val[0]) return 0.0;
  const char* dot = strchr(val, '.');
  if (!dot || dot - val < 3) return 0.0;
  int degDigits = (int)(dot - val) - 2;
  double deg = 0.0;
  for (int i = 0; i < degDigits; i++) {
    if (val[i] < '0' || val[i] > '9') return 0.0;
    deg = deg * 10.0 + (double)(val[i] - '0');
  }
  double mins = 0.0;
  sscanf(val + degDigits, "%lf", &mins);
  double res = deg + mins / 60.0;
  if (dir == 'S' || dir == 'W') res = -res;
  return res;
}

inline bool parseNmeaGga(const char* line, double& latOut, double& lonOut, int& satsOut) {
  latOut = lonOut = 0.0;
  satsOut = 0;
  if (!line) return false;
  if (strncmp(line, "$GPGGA,", 7) != 0 && strncmp(line, "$GNGGA,", 7) != 0) return false;
  char fields[10][20];
  memset(fields, 0, sizeof(fields));
  int fi = 0, ci = 0;
  for (const char* p = line; *p && *p != '*' && fi < 10; p++) {
    if (*p == ',') { fi++; ci = 0; }
    else if (ci < 19) { fields[fi][ci++] = *p; }
  }
  if (fi < 7) return false;
  int fix = fields[6][0] - '0';
  if (fix <= 0) return false;
  latOut = nmeaCoordToDeg(fields[2], fields[3][0]);
  lonOut = nmeaCoordToDeg(fields[4], fields[5][0]);
  satsOut = 0;
  sscanf(fields[7], "%d", &satsOut);
  return true;
}

// ---------- Estimation consommation energetique (mW indicatifs) ----------
inline int estimatePowerMw(int cpuMhz, uint8_t brightness, bool wifiOn, bool btOn, bool audioOn) {
  int mw = 95; // base ESP32-S3 + TCA8418 + LCD logic
  if (cpuMhz >= 240) mw += 140;
  else if (cpuMhz >= 160) mw += 95;
  else mw += 55; // 80 MHz Eco
  mw += (int)(((uint32_t)brightness * 120u) / 255u);
  if (wifiOn) mw += 260;
  if (btOn) mw += 110;
  if (audioOn) mw += 85;
  return mw;
}

// ---------- Frequence & Duty cycle (analyseur logique GPIO) ----------
inline bool computeDutyFreq(uint32_t highUs, uint32_t lowUs, float& freqHzOut, float& dutyPctOut) {
  uint32_t period = highUs + lowUs;
  if (period == 0) {
    freqHzOut = 0.0f;
    dutyPctOut = 0.0f;
    return false;
  }
  freqHzOut = 1000000.0f / (float)period;
  dutyPctOut = ((float)highUs * 100.0f) / (float)period;
  return true;
}

// ---------- Garde-fou anti-brick pour images OTA dans /cardos/ota/ ----------
inline bool isValidOtaImageSize(uint32_t bytes) {
  // Partition factory 8 Mo = 0x3F0000 (4 128 768 o), minimum realiste firmware ESP32-S3 = 256 Ko
  return bytes >= 262144u && bytes <= 4128768u;
}

} // namespace CardLogic3
