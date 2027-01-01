#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

// =============================================================================
// CardOS ADV v2.0.0 - Logique pure partagee (C++11, zero dependance Arduino/M5)
// Testable directement sur hote avec g++ -std=c++11 -Wall -Wextra -Werror
// =============================================================================
namespace CardLogic2 {

// ---------- Comparaison semver (ex: "1.6.1" vs "v2.0.0") ----------
inline void parseVersion(const char* s, int& maj, int& min, int& pat) {
  maj = min = pat = 0;
  if (!s) return;
  if (*s == 'v' || *s == 'V') s++;
  int* out[3] = {&maj, &min, &pat};
  int idx = 0;
  while (*s && idx < 3) {
    if (*s >= '0' && *s <= '9') {
      *out[idx] = (*out[idx]) * 10 + (*s - '0');
      s++;
    } else if (*s == '.') {
      idx++;
      s++;
    } else {
      break;
    }
  }
}

inline int compareVersions(const char* a, const char* b) {
  int a1, a2, a3, b1, b2, b3;
  parseVersion(a, a1, a2, a3);
  parseVersion(b, b1, b2, b3);
  if (a1 != b1) return (a1 < b1) ? -1 : 1;
  if (a2 != b2) return (a2 < b2) ? -1 : 1;
  if (a3 != b3) return (a3 < b3) ? -1 : 1;
  return 0;
}

// ---------- Protection des broches systeme Cardputer ADV pour CardScript ----------
inline bool isSafeScriptPin(int pin) {
  // Seules les broches Grove (G1, G2) et EXT UART (G13, G15) sont exposees
  return (pin == 1 || pin == 2 || pin == 13 || pin == 15);
}

// ---------- Base32 (RFC 4648) pour TOTP 2FA ----------
inline int base32Val(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a';
  if (c >= '2' && c <= '7') return 26 + (c - '2');
  return -1;
}

inline size_t base32Decode(const char* in, uint8_t* out, size_t outCap) {
  if (!in || !out || outCap == 0) return 0;
  uint32_t buf = 0;
  int bits = 0;
  size_t pos = 0;
  for (const char* p = in; *p; p++) {
    if (*p == '=' || *p == ' ' || *p == '-') continue;
    int v = base32Val(*p);
    if (v < 0) continue;
    buf = (buf << 5) | (uint32_t)v;
    bits += 5;
    if (bits >= 8) {
      bits -= 8;
      if (pos < outCap) out[pos++] = (uint8_t)((buf >> bits) & 0xFFu);
    }
  }
  return pos;
}

// ---------- Code couleur resistances (4 ou 5 anneaux) ----------
inline double resistorOhms(int b1, int b2, int b3, int multIdx, bool fiveBand) {
  if (b1 < 0 || b1 > 9) b1 = 0;
  if (b2 < 0 || b2 > 9) b2 = 0;
  if (b3 < 0 || b3 > 9) b3 = 0;
  double base = fiveBand ? (double)(b1 * 100 + b2 * 10 + b3) : (double)(b1 * 10 + b2);
  static const double MUL[12] = {
    1.0, 10.0, 100.0, 1000.0, 10000.0, 100000.0,
    1000000.0, 10000000.0, 100000000.0, 1000000000.0, 0.1, 0.01
  };
  if (multIdx < 0 || multIdx > 11) multIdx = 0;
  return base * MUL[multIdx];
}

inline void formatOhms(double ohms, char* out, size_t cap) {
  if (!out || cap == 0) return;
  if (ohms >= 1000000.0) snprintf(out, cap, "%.2f MOhm", ohms / 1000000.0);
  else if (ohms >= 1000.0) snprintf(out, cap, "%.2f kOhm", ohms / 1000.0);
  else snprintf(out, cap, "%.1f Ohm", ohms);
}

// ---------- Code Morse ITU ----------
inline const char* morseForChar(char c) {
  if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
  switch (c) {
    case 'A': return ".-";    case 'B': return "-...";  case 'C': return "-.-.";
    case 'D': return "-..";   case 'E': return ".";     case 'F': return "..-.";
    case 'G': return "--.";   case 'H': return "....";  case 'I': return "..";
    case 'J': return ".---";  case 'K': return "-.-";   case 'L': return ".-..";
    case 'M': return "--";    case 'N': return "-.";    case 'O': return "---";
    case 'P': return ".--.";  case 'Q': return "--.-";  case 'R': return ".-.";
    case 'S': return "...";   case 'T': return "-";     case 'U': return "..-";
    case 'V': return "...-";  case 'W': return ".--";   case 'X': return "-..-";
    case 'Y': return "-.--";  case 'Z': return "--..";
    case '0': return "-----"; case '1': return ".----"; case '2': return "..---";
    case '3': return "...--"; case '4': return "....-"; case '5': return ".....";
    case '6': return "-...."; case '7': return "--..."; case '8': return "---..";
    case '9': return "----.";
    case ' ': return "/";
    default:  return "";
  }
}

inline void textToMorse(const char* text, char* out, size_t cap) {
  if (!out || cap == 0) return;
  out[0] = '\0';
  if (!text) return;
  size_t pos = 0;
  for (const char* p = text; *p && pos + 8 < cap; p++) {
    const char* m = morseForChar(*p);
    if (!m[0]) continue;
    if (pos > 0 && pos + 1 < cap) out[pos++] = ' ';
    for (const char* q = m; *q && pos + 1 < cap; q++) out[pos++] = *q;
  }
  out[pos] = '\0';
}

// ---------- FFT radix-2 compacte (64 points, zero malloc) ----------
inline void fft64Mag(const float* inSamples, float* outMag) {
  static const int N = 64;
  float re[N], im[N];
  for (int i = 0; i < N; i++) {
    float w = 0.5f - 0.5f * cosf(6.2831853f * (float)i / (float)(N - 1));
    re[i] = inSamples[i] * w;
    im[i] = 0.0f;
  }
  // Bit-reversal permutation
  int j = 0;
  for (int i = 0; i < N; i++) {
    if (i < j) {
      float tr = re[i]; re[i] = re[j]; re[j] = tr;
      float ti = im[i]; im[i] = im[j]; im[j] = ti;
    }
    int m = N >> 1;
    while (m >= 1 && j >= m) { j -= m; m >>= 1; }
    j += m;
  }
  // Butterfly stages
  for (int len = 2; len <= N; len <<= 1) {
    float ang = -6.2831853f / (float)len;
    float wlr = cosf(ang), wli = sinf(ang);
    for (int i = 0; i < N; i += len) {
      float wr = 1.0f, wi = 0.0f;
      for (int k = 0; k < len / 2; k++) {
        int u = i + k, v = u + len / 2;
        float vr = re[v] * wr - im[v] * wi;
        float vi = re[v] * wi + im[v] * wr;
        re[v] = re[u] - vr; im[v] = im[u] - vi;
        re[u] += vr;        im[u] += vi;
        float nwr = wr * wlr - wi * wli;
        wi = wr * wli + wi * wlr;
        wr = nwr;
      }
    }
  }
  for (int i = 0; i < N / 2; i++) {
    outMag[i] = sqrtf(re[i] * re[i] + im[i] * im[i]);
  }
}

// ---------- Estimation dB SPL indicative depuis RMS 16-bit ----------
inline float rmsToDb(float rms) {
  if (rms < 1.0f) return 30.0f;
  float db = 20.0f * log10f(rms / 32768.0f) + 96.0f;
  if (db < 30.0f) db = 30.0f;
  if (db > 110.0f) db = 110.0f;
  return db;
}

// ---------- Accordeur : frequence -> note MIDI + ecart en cents ----------
inline void freqToNote(float hz, char* noteOut, size_t cap, int& centsOut) {
  centsOut = 0;
  if (!noteOut || cap < 5) return;
  if (hz < 40.0f || hz > 2000.0f) {
    snprintf(noteOut, cap, "--");
    return;
  }
  static const char* const NAMES[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
  float midiF = 69.0f + 12.0f * (logf(hz / 440.0f) / logf(2.0f));
  int midi = (int)floorf(midiF + 0.5f);
  centsOut = (int)floorf((midiF - (float)midi) * 100.0f + 0.5f);
  int n = ((midi % 12) + 12) % 12;
  int oct = midi / 12 - 1;
  snprintf(noteOut, cap, "%s%d", NAMES[n], oct);
}

// ---------- Generateur QR Code compact (V1 21x21, V2 25x25, V3 29x29, Byte, ECC-L) ----------
struct QrMatrix {
  uint8_t size; // 21, 25, or 29
  uint8_t bits[29 * 29]; // 1 = noir, 0 = blanc
  void clear(uint8_t sz) {
    size = sz;
    memset(bits, 0, sizeof(bits));
  }
  bool get(int x, int y) const {
    if (x < 0 || y < 0 || x >= size || y >= size) return false;
    return bits[y * size + x] != 0;
  }
};

namespace QrDetail {
  inline uint8_t gfMul(uint8_t a, uint8_t b) {
    uint8_t r = 0;
    for (int i = 0; i < 8; i++) {
      if (b & 1) r ^= a;
      uint8_t hi = a & 0x80;
      a <<= 1;
      if (hi) a ^= 0x1D;
      b >>= 1;
    }
    return r;
  }
  inline void rsCompute(const uint8_t* data, int dlen, uint8_t* ecc, int elen) {
    uint8_t gen[32];
    memset(gen, 0, sizeof(gen));
    gen[0] = 1;
    for (int i = 0; i < elen; i++) {
      uint8_t root = 1;
      for (int k = 0; k < i; k++) root = gfMul(root, 2);
      for (int j = i + 1; j >= 1; j--) gen[j] = gen[j - 1] ^ gfMul(gen[j], root);
      gen[0] = gfMul(gen[0], root);
    }
    memset(ecc, 0, (size_t)elen);
    for (int i = 0; i < dlen; i++) {
      uint8_t f = data[i] ^ ecc[0];
      memmove(ecc, ecc + 1, (size_t)(elen - 1));
      ecc[elen - 1] = 0;
      for (int j = 0; j < elen; j++) ecc[j] ^= gfMul(gen[elen - 1 - j], f);
    }
  }
  inline void setMod(uint8_t* grid, uint8_t* func, int sz, int x, int y, bool dark) {
    if (x < 0 || y < 0 || x >= sz || y >= sz) return;
    grid[y * sz + x] = dark ? 1 : 0;
    func[y * sz + x] = 1;
  }
  inline void drawFinder(uint8_t* grid, uint8_t* func, int sz, int ox, int oy) {
    for (int dy = -1; dy <= 7; dy++) {
      for (int dx = -1; dx <= 7; dx++) {
        int ax = ox + dx, ay = oy + dy;
        if (ax < 0 || ay < 0 || ax >= sz || ay >= sz) continue;
        bool inBox = (dx >= 0 && dx <= 6 && dy >= 0 && dy <= 6);
        bool border = (dx == 0 || dx == 6 || dy == 0 || dy == 6);
        bool center = (dx >= 2 && dx <= 4 && dy >= 2 && dy <= 4);
        setMod(grid, func, sz, ax, ay, inBox && (border || center));
      }
    }
  }
  inline void drawAlign(uint8_t* grid, uint8_t* func, int sz, int cx, int cy) {
    for (int dy = -2; dy <= 2; dy++) {
      for (int dx = -2; dx <= 2; dx++) {
        int ad = (dx < 0 ? -dx : dx);
        int bd = (dy < 0 ? -dy : dy);
        int m = (ad > bd ? ad : bd);
        setMod(grid, func, sz, cx + dx, cy + dy, m == 0 || m == 2);
      }
    }
  }
} // namespace QrDetail

// Encode jusqu'a 53 octets (Version 1-3 ECC-L, mask 0 avec format pre-calcule)
inline bool encodeQr(const char* text, QrMatrix& out) {
  if (!text) return false;
  size_t len = strlen(text);
  int ver = 0, sz = 0, dataCap = 0, eccLen = 0;
  if (len <= 17)      { ver = 1; sz = 21; dataCap = 19; eccLen = 7;  }
  else if (len <= 32) { ver = 2; sz = 25; dataCap = 34; eccLen = 10; }
  else if (len <= 53) { ver = 3; sz = 29; dataCap = 55; eccLen = 15; }
  else return false;

  uint8_t data[55];
  memset(data, 0, sizeof(data));
  int bitPos = 0;
  auto pushBits = [&](uint32_t v, int nbits) {
    for (int i = nbits - 1; i >= 0; i--) {
      if ((v >> i) & 1u) data[bitPos >> 3] |= (uint8_t)(0x80u >> (bitPos & 7));
      bitPos++;
    }
  };
  pushBits(0x4u, 4); // Byte mode
  pushBits((uint32_t)len, 8);
  for (size_t i = 0; i < len; i++) pushBits((uint8_t)text[i], 8);
  int maxBits = dataCap * 8;
  int term = (maxBits - bitPos < 4) ? (maxBits - bitPos) : 4;
  pushBits(0, term);
  while (bitPos & 7) pushBits(0, 1);
  int padIdx = 0;
  while (bitPos < maxBits) {
    pushBits((padIdx & 1) ? 0x11u : 0xECu, 8);
    padIdx++;
  }

  uint8_t ecc[15];
  QrDetail::rsCompute(data, dataCap, ecc, eccLen);
  uint8_t all[70];
  memcpy(all, data, (size_t)dataCap);
  memcpy(all + dataCap, ecc, (size_t)eccLen);
  int totalBits = (dataCap + eccLen) * 8;

  out.clear((uint8_t)sz);
  uint8_t func[29 * 29];
  memset(func, 0, sizeof(func));

  QrDetail::drawFinder(out.bits, func, sz, 0, 0);
  QrDetail::drawFinder(out.bits, func, sz, sz - 7, 0);
  QrDetail::drawFinder(out.bits, func, sz, 0, sz - 7);
  for (int i = 8; i < sz - 8; i++) {
    QrDetail::setMod(out.bits, func, sz, i, 6, (i % 2) == 0);
    QrDetail::setMod(out.bits, func, sz, 6, i, (i % 2) == 0);
  }
  if (ver == 2) QrDetail::drawAlign(out.bits, func, sz, 18, 18);
  if (ver == 3) QrDetail::drawAlign(out.bits, func, sz, 22, 22);
  // Dark module
  QrDetail::setMod(out.bits, func, sz, 8, sz - 8, true);

  // Reserve format info bits (ECC-L = 01, Mask 0 = 000 -> BCH format = 0x77C4)
  uint16_t fmt = 0x77C4u;
  for (int i = 0; i <= 5; i++) QrDetail::setMod(out.bits, func, sz, 8, i, ((fmt >> i) & 1u) != 0);
  QrDetail::setMod(out.bits, func, sz, 8, 7, ((fmt >> 6) & 1u) != 0);
  QrDetail::setMod(out.bits, func, sz, 8, 8, ((fmt >> 7) & 1u) != 0);
  QrDetail::setMod(out.bits, func, sz, 7, 8, ((fmt >> 8) & 1u) != 0);
  for (int i = 9; i <= 14; i++) QrDetail::setMod(out.bits, func, sz, 14 - i, 8, ((fmt >> i) & 1u) != 0);
  for (int i = 0; i <= 7; i++) QrDetail::setMod(out.bits, func, sz, sz - 1 - i, 8, ((fmt >> i) & 1u) != 0);
  for (int i = 8; i <= 14; i++) QrDetail::setMod(out.bits, func, sz, 8, sz - 15 + i, ((fmt >> i) & 1u) != 0);

  // Zigzag placement + mask 0 ((x+y)%2==0)
  int bi = 0;
  int dir = -1;
  for (int right = sz - 1; right >= 1; right -= 2) {
    if (right == 6) right = 5;
    for (int vert = 0; vert < sz; vert++) {
      int y = (dir < 0) ? (sz - 1 - vert) : vert;
      for (int dx = 0; dx < 2; dx++) {
        int x = right - dx;
        if (func[y * sz + x]) continue;
        bool bit = false;
        if (bi < totalBits) {
          bit = ((all[bi >> 3] >> (7 - (bi & 7))) & 1u) != 0;
          bi++;
        }
        if (((x + y) & 1) == 0) bit = !bit;
        out.bits[y * sz + x] = bit ? 1 : 0;
      }
    }
    dir = -dir;
  }
  return true;
}

} // namespace CardLogic2
