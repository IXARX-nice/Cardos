#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include <memory>

// =============================================================================
// CardOS ADV — Format de paquet .capp (archive ZIP standard STORE / DEFLATE)
// Pure C++11, zero dependance Arduino/PSRAM — testable sur hote avec g++.
// =============================================================================

namespace CardApp {

enum PermissionBits : uint32_t {
  PERM_NONE    = 0u,
  PERM_STORAGE = 1u << 0,
  PERM_WIFI    = 1u << 1,
  PERM_AUDIO   = 1u << 2,
  PERM_IR      = 1u << 3,
  PERM_PREFS   = 1u << 4,
};

struct AppManifest {
  std::string id;
  std::string name;
  std::string glyph;
  uint32_t color;        // 0xRRGGBB
  std::string version;
  std::string author;
  std::string category;  // "outil" | "jeu" | "reseau" | "media" | "systeme"
  std::string type;      // "native" | "script"
  std::string entry;     // ex. "main.card"
  std::string summary;
  int apiVersion;
  uint32_t permissions;
};

struct StoreEntry {
  std::string id;
  std::string name;
  std::string author;
  std::string version;
  std::string category;
  std::string glyph;
  std::string summary;
  std::string downloadUrl;
  uint32_t color;
  uint32_t sizeBytes;
  int apiVersion;
};

struct ZipEntryData {
  std::string name;
  std::vector<uint8_t> bytes;
};

inline void initManifest(AppManifest& m) {
  m.id = "";
  m.name = "";
  m.glyph = "?";
  m.color = 0x7AB7FF;
  m.version = "1.0.0";
  m.author = "Anonyme";
  m.category = "outil";
  m.type = "script";
  m.entry = "main.card";
  m.summary = "";
  m.apiVersion = 1;
  m.permissions = PERM_STORAGE | PERM_AUDIO;
}

// ---------- Validation stricte (anti path-traversal) ----------
inline bool isSafeAppId(const char* id) {
  if (!id) return false;
  size_t n = strlen(id);
  if (n < 2 || n > 32) return false;
  for (size_t i = 0; i < n; i++) {
    char c = id[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    if (!ok) return false;
  }
  return true;
}

inline bool isSafeArchiveEntry(const char* name) {
  if (!name || !name[0]) return false;
  if (name[0] == '/' || name[0] == '\\') return false;
  if (strstr(name, "..") != nullptr) return false;
  if (strchr(name, '\\') != nullptr) return false;
  if (strchr(name, ':') != nullptr) return false;
  size_t n = strlen(name);
  if (n > 96) return false;
  return true;
}

inline bool hasCappExt(const char* name) {
  if (!name) return false;
  size_t n = strlen(name);
  if (n < 6) return false;
  const char* e = name + (n - 5);
  char lo[6];
  for (int i = 0; i < 5; i++) {
    char c = e[i];
    lo[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
  }
  lo[5] = '\0';
  return strcmp(lo, ".capp") == 0;
}

inline uint32_t parseHexColor(const std::string& s, uint32_t fallback = 0x7AB7FF) {
  if (s.empty()) return fallback;
  const char* p = s.c_str();
  if (*p == '#') p++;
  else if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
  char* end = nullptr;
  unsigned long v = strtoul(p, &end, 16);
  if (end == p) return fallback;
  return (uint32_t)(v & 0xFFFFFFu);
}

inline uint32_t permFromName(const std::string& s) {
  if (s == "storage") return PERM_STORAGE;
  if (s == "wifi" || s == "network") return PERM_WIFI;
  if (s == "audio") return PERM_AUDIO;
  if (s == "ir") return PERM_IR;
  if (s == "prefs") return PERM_PREFS;
  return PERM_NONE;
}

inline void formatPermsShort(uint32_t p, char* out, size_t cap) {
  if (!out || cap == 0) return;
  out[0] = '\0';
  if (p == 0) { snprintf(out, cap, "Aucune"); return; }
  std::string s;
  if (p & PERM_STORAGE) { if (!s.empty()) s += " "; s += "SD"; }
  if (p & PERM_WIFI)    { if (!s.empty()) s += " "; s += "WiFi"; }
  if (p & PERM_AUDIO)   { if (!s.empty()) s += " "; s += "Son"; }
  if (p & PERM_IR)      { if (!s.empty()) s += " "; s += "IR"; }
  if (p & PERM_PREFS)   { if (!s.empty()) s += " "; s += "NVS"; }
  snprintf(out, cap, "%s", s.c_str());
}

// ---------- Mini parseur JSON leger (sans allocation excessive) ----------
namespace JsonMini {

inline void skipWs(const char* s, size_t len, size_t& i) {
  while (i < len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) i++;
}

inline bool readString(const char* s, size_t len, size_t& i, std::string& out) {
  out.clear();
  skipWs(s, len, i);
  if (i >= len || s[i] != '"') return false;
  i++;
  while (i < len) {
    char c = s[i++];
    if (c == '"') return true;
    if (c == '\\' && i < len) {
      char e = s[i++];
      if (e == '"' || e == '\\' || e == '/') out += e;
      else if (e == 'n') out += '\n';
      else if (e == 'r') out += '\r';
      else if (e == 't') out += '\t';
      else out += e;
    } else {
      out += c;
    }
  }
  return false;
}

inline bool readNumber(const char* s, size_t len, size_t& i, double& out) {
  skipWs(s, len, i);
  size_t st = i;
  if (i < len && (s[i] == '-' || s[i] == '+')) i++;
  bool hasDigit = false;
  while (i < len && s[i] >= '0' && s[i] <= '9') { hasDigit = true; i++; }
  if (i < len && s[i] == '.') {
    i++;
    while (i < len && s[i] >= '0' && s[i] <= '9') { hasDigit = true; i++; }
  }
  if (!hasDigit) { i = st; return false; }
  std::string tmp(s + st, i - st);
  out = strtod(tmp.c_str(), nullptr);
  return true;
}

inline void skipValue(const char* s, size_t len, size_t& i) {
  skipWs(s, len, i);
  if (i >= len) return;
  if (s[i] == '"') { std::string dummy; readString(s, len, i, dummy); return; }
  if (s[i] == '{') {
    int depth = 1; i++;
    while (i < len && depth > 0) {
      if (s[i] == '"') { std::string d; readString(s, len, i, d); continue; }
      if (s[i] == '{') depth++;
      else if (s[i] == '}') depth--;
      i++;
    }
    return;
  }
  if (s[i] == '[') {
    int depth = 1; i++;
    while (i < len && depth > 0) {
      if (s[i] == '"') { std::string d; readString(s, len, i, d); continue; }
      if (s[i] == '[') depth++;
      else if (s[i] == ']') depth--;
      i++;
    }
    return;
  }
  while (i < len && s[i] != ',' && s[i] != '}' && s[i] != ']') i++;
}

inline std::string escapeJson(const std::string& in) {
  std::string o;
  o.reserve(in.size() + 4);
  for (size_t i = 0; i < in.size(); i++) {
    char c = in[i];
    if (c == '"') o += "\\\"";
    else if (c == '\\') o += "\\\\";
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else if (c == '\t') o += "\\t";
    else o += c;
  }
  return o;
}

} // namespace JsonMini

inline bool parseManifestJson(const char* json, size_t len, AppManifest& out) {
  initManifest(out);
  if (!json || len < 4) return false;
  size_t i = 0;
  JsonMini::skipWs(json, len, i);
  if (i >= len || json[i] != '{') return false;
  i++;
  bool hasPermsKey = false;
  uint32_t perms = 0;

  while (i < len) {
    JsonMini::skipWs(json, len, i);
    if (i < len && json[i] == '}') break;
    std::string key;
    if (!JsonMini::readString(json, len, i, key)) return false;
    JsonMini::skipWs(json, len, i);
    if (i >= len || json[i] != ':') return false;
    i++;
    JsonMini::skipWs(json, len, i);

    if (key == "permissions" && i < len && json[i] == '[') {
      hasPermsKey = true;
      perms = 0;
      i++;
      while (i < len) {
        JsonMini::skipWs(json, len, i);
        if (i < len && json[i] == ']') { i++; break; }
        std::string pv;
        if (JsonMini::readString(json, len, i, pv)) perms |= permFromName(pv);
        else JsonMini::skipValue(json, len, i);
        JsonMini::skipWs(json, len, i);
        if (i < len && json[i] == ',') i++;
      }
    } else if (i < len && json[i] == '"') {
      std::string val;
      if (!JsonMini::readString(json, len, i, val)) return false;
      if (key == "id") out.id = val;
      else if (key == "name") out.name = val;
      else if (key == "glyph") out.glyph = val.substr(0, 2);
      else if (key == "color") out.color = parseHexColor(val, out.color);
      else if (key == "version") out.version = val;
      else if (key == "author") out.author = val;
      else if (key == "category") out.category = val;
      else if (key == "type") out.type = val;
      else if (key == "entry") out.entry = val;
      else if (key == "summary") out.summary = val;
    } else if (key == "apiVersion" || key == "api") {
      double dv = 1.0;
      if (JsonMini::readNumber(json, len, i, dv)) out.apiVersion = (int)dv;
    } else {
      JsonMini::skipValue(json, len, i);
    }

    JsonMini::skipWs(json, len, i);
    if (i < len && json[i] == ',') i++;
  }

  if (hasPermsKey) out.permissions = perms;
  if (!isSafeAppId(out.id.c_str()) || out.name.empty()) return false;
  if (out.type != "native" && out.type != "script") out.type = "script";
  if (out.type == "script" && !isSafeArchiveEntry(out.entry.c_str())) return false;
  if (out.glyph.empty()) out.glyph = out.name.substr(0, 1);
  return true;
}

inline std::string serializeManifestJson(const AppManifest& m) {
  char hdr[16];
  snprintf(hdr, sizeof(hdr), "#%06X", (unsigned)(m.color & 0xFFFFFFu));
  std::string perms = "[";
  bool first = true;
  auto addP = [&](uint32_t bit, const char* nm) {
    if (m.permissions & bit) {
      if (!first) perms += ",";
      perms += "\""; perms += nm; perms += "\"";
      first = false;
    }
  };
  addP(PERM_STORAGE, "storage");
  addP(PERM_WIFI, "wifi");
  addP(PERM_AUDIO, "audio");
  addP(PERM_IR, "ir");
  addP(PERM_PREFS, "prefs");
  perms += "]";

  std::string o = "{\n";
  o += "  \"id\": \"" + JsonMini::escapeJson(m.id) + "\",\n";
  o += "  \"name\": \"" + JsonMini::escapeJson(m.name) + "\",\n";
  o += "  \"glyph\": \"" + JsonMini::escapeJson(m.glyph) + "\",\n";
  o += "  \"color\": \"" + std::string(hdr) + "\",\n";
  o += "  \"version\": \"" + JsonMini::escapeJson(m.version) + "\",\n";
  o += "  \"author\": \"" + JsonMini::escapeJson(m.author) + "\",\n";
  o += "  \"category\": \"" + JsonMini::escapeJson(m.category) + "\",\n";
  o += "  \"type\": \"" + JsonMini::escapeJson(m.type) + "\",\n";
  o += "  \"entry\": \"" + JsonMini::escapeJson(m.entry) + "\",\n";
  o += "  \"summary\": \"" + JsonMini::escapeJson(m.summary) + "\",\n";
  char api[16];
  snprintf(api, sizeof(api), "%d", m.apiVersion);
  o += "  \"apiVersion\": " + std::string(api) + ",\n";
  o += "  \"permissions\": " + perms + "\n";
  o += "}\n";
  return o;
}

inline bool parseStoreIndexJson(const char* json, size_t len, std::vector<StoreEntry>& out) {
  out.clear();
  if (!json || len < 4) return false;
  // Trouve le tableau "apps": [ ... ] (ou tableau racine [...])
  size_t i = 0;
  JsonMini::skipWs(json, len, i);
  if (i >= len) return false;
  if (json[i] == '{') {
    i++;
    bool foundApps = false;
    while (i < len) {
      JsonMini::skipWs(json, len, i);
      if (i < len && json[i] == '}') break;
      std::string k;
      if (!JsonMini::readString(json, len, i, k)) break;
      JsonMini::skipWs(json, len, i);
      if (i >= len || json[i] != ':') break;
      i++;
      if (k == "apps") { foundApps = true; break; }
      JsonMini::skipValue(json, len, i);
      JsonMini::skipWs(json, len, i);
      if (i < len && json[i] == ',') i++;
    }
    if (!foundApps) return false;
  }
  JsonMini::skipWs(json, len, i);
  if (i >= len || json[i] != '[') return false;
  i++;

  while (i < len) {
    JsonMini::skipWs(json, len, i);
    if (i < len && json[i] == ']') break;
    if (i >= len || json[i] != '{') { JsonMini::skipValue(json, len, i); }
    else {
      i++;
      StoreEntry e;
      e.color = 0x7AB7FF;
      e.sizeBytes = 0;
      e.apiVersion = 1;
      e.glyph = "?";
      e.category = "outil";
      while (i < len) {
        JsonMini::skipWs(json, len, i);
        if (i < len && json[i] == '}') { i++; break; }
        std::string k;
        if (!JsonMini::readString(json, len, i, k)) break;
        JsonMini::skipWs(json, len, i);
        if (i >= len || json[i] != ':') break;
        i++;
        JsonMini::skipWs(json, len, i);
        if (i < len && json[i] == '"') {
          std::string v;
          if (!JsonMini::readString(json, len, i, v)) break;
          if (k == "id") e.id = v;
          else if (k == "name") e.name = v;
          else if (k == "author") e.author = v;
          else if (k == "version") e.version = v;
          else if (k == "category") e.category = v;
          else if (k == "glyph") e.glyph = v.substr(0, 2);
          else if (k == "summary") e.summary = v;
          else if (k == "downloadUrl" || k == "url") e.downloadUrl = v;
          else if (k == "color") e.color = parseHexColor(v, e.color);
        } else if (k == "sizeBytes" || k == "size") {
          double dv = 0;
          if (JsonMini::readNumber(json, len, i, dv) && dv >= 0) e.sizeBytes = (uint32_t)dv;
        } else if (k == "apiVersion" || k == "api") {
          double dv = 1;
          if (JsonMini::readNumber(json, len, i, dv)) e.apiVersion = (int)dv;
        } else {
          JsonMini::skipValue(json, len, i);
        }
        JsonMini::skipWs(json, len, i);
        if (i < len && json[i] == ',') i++;
      }
      if (isSafeAppId(e.id.c_str()) && !e.name.empty() && !e.downloadUrl.empty()) {
        out.push_back(e);
      }
    }
    JsonMini::skipWs(json, len, i);
    if (i < len && json[i] == ',') i++;
  }
  return true;
}

// ---------- CRC-32 IEEE (sans table statique lourde) ----------
inline uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len) {
  crc = ~crc;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int k = 0; k < 8; k++) {
      crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
    }
  }
  return ~crc;
}

inline uint16_t zipLe16(const uint8_t* p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

inline uint32_t zipLe32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

inline void pushLe16(std::vector<uint8_t>& out, uint16_t v) {
  out.push_back((uint8_t)(v & 0xFF));
  out.push_back((uint8_t)((v >> 8) & 0xFF));
}

inline void pushLe32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back((uint8_t)(v & 0xFF));
  out.push_back((uint8_t)((v >> 8) & 0xFF));
  out.push_back((uint8_t)((v >> 16) & 0xFF));
  out.push_back((uint8_t)((v >> 24) & 0xFF));
}

// ---------- Inflater RFC 1951 (DEFLATE method 8) pure C++11 ----------
namespace Deflate {

struct BitReader {
  const uint8_t* data;
  size_t len;
  size_t pos;
  uint32_t bitBuf;
  int bitCnt;

  BitReader(const uint8_t* d, size_t l) : data(d), len(l), pos(0), bitBuf(0), bitCnt(0) {}

  bool ensure(int n) {
    while (bitCnt < n) {
      if (pos >= len) return false;
      bitBuf |= ((uint32_t)data[pos++]) << bitCnt;
      bitCnt += 8;
    }
    return true;
  }

  uint32_t readBits(int n) {
    if (n == 0) return 0;
    if (!ensure(n)) return 0xFFFFFFFFu;
    uint32_t v = bitBuf & ((1u << n) - 1u);
    bitBuf >>= n;
    bitCnt -= n;
    return v;
  }

  void alignByte() {
    int drop = bitCnt & 7;
    bitBuf >>= drop;
    bitCnt -= drop;
  }

  bool readByte(uint8_t& b) {
    if (!ensure(8)) return false;
    b = (uint8_t)(bitBuf & 0xFFu);
    bitBuf >>= 8;
    bitCnt -= 8;
    return true;
  }
};

struct HuffTable {
  static constexpr int MAXBITS = 15;
  int count[MAXBITS + 1];
  int symbol[288];

  bool build(const int* lengths, int numSyms) {
    memset(count, 0, sizeof(count));
    for (int i = 0; i < numSyms; i++) {
      if (lengths[i] < 0 || lengths[i] > MAXBITS) return false;
      count[lengths[i]]++;
    }
    if (count[0] == numSyms) return true;
    int offs[MAXBITS + 1];
    offs[1] = 0;
    for (int b = 1; b < MAXBITS; b++) offs[b + 1] = offs[b] + count[b];
    for (int i = 0; i < numSyms; i++) {
      if (lengths[i] != 0) {
        int idx = offs[lengths[i]]++;
        if (idx >= 288) return false;
        symbol[idx] = i;
      }
    }
    return true;
  }

  int decode(BitReader& br) const {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= MAXBITS; len++) {
      uint32_t bit = br.readBits(1);
      if (bit == 0xFFFFFFFFu) return -1;
      code |= (int)bit;
      int c = count[len];
      if (code - c < first) return symbol[index + (code - first)];
      index += c;
      first += c;
      first <<= 1;
      code <<= 1;
    }
    return -1;
  }
};

inline bool inflateBlocks(const uint8_t* src, size_t srcLen,
                          std::vector<uint8_t>& dst, size_t maxOut) {
  static const uint16_t LBASE[29] = {
    3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258
  };
  static const uint8_t LEXTRA[29] = {
    0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0
  };
  static const uint16_t DBASE[30] = {
    1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
    1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
  };
  static const uint8_t DEXTRA[30] = {
    0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13
  };
  static const uint8_t CLORDER[19] = {
    16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15
  };

  BitReader br(src, srcLen);
  dst.clear();
  uint32_t last = 0;

  while (!last) {
    last = br.readBits(1);
    uint32_t btype = br.readBits(2);
    if (last == 0xFFFFFFFFu || btype == 0xFFFFFFFFu) return false;

    if (btype == 0) {
      // Bloc non compresse (stored)
      br.alignByte();
      uint8_t b0, b1, b2, b3;
      if (!br.readByte(b0) || !br.readByte(b1) || !br.readByte(b2) || !br.readByte(b3)) return false;
      uint16_t blen = (uint16_t)b0 | ((uint16_t)b1 << 8);
      uint16_t bnlen = (uint16_t)b2 | ((uint16_t)b3 << 8);
      if ((uint16_t)(blen ^ 0xFFFFu) != bnlen) return false;
      if (dst.size() + blen > maxOut) return false;
      for (uint16_t k = 0; k < blen; k++) {
        uint8_t x;
        if (!br.readByte(x)) return false;
        dst.push_back(x);
      }
    } else if (btype == 1 || btype == 2) {
      // Heap-allocate Huffman tables to avoid ESP32-S3 8 KB loopTask stack overflow
      struct InflateScratch {
        HuffTable litTab;
        HuffTable distTab;
        HuffTable codeTab;
        int lengths[320];
      };
      std::unique_ptr<InflateScratch> sc(new InflateScratch());
      if (!sc) return false;
      if (btype == 1) {
        memset(sc->lengths, 0, sizeof(sc->lengths));
        for (int i = 0; i <= 143; i++) sc->lengths[i] = 8;
        for (int i = 144; i <= 255; i++) sc->lengths[i] = 9;
        for (int i = 256; i <= 279; i++) sc->lengths[i] = 7;
        for (int i = 280; i <= 287; i++) sc->lengths[i] = 8;
        int dLen[30];
        for (int i = 0; i < 30; i++) dLen[i] = 5;
        if (!sc->litTab.build(sc->lengths, 288) || !sc->distTab.build(dLen, 30)) return false;
      } else {
        int nlen = (int)br.readBits(5) + 257;
        int ndist = (int)br.readBits(5) + 1;
        int ncode = (int)br.readBits(4) + 4;
        if (nlen > 286 || ndist > 30 || ncode > 19) return false;
        int cLen[19] = {0};
        for (int i = 0; i < ncode; i++) {
          uint32_t v = br.readBits(3);
          if (v == 0xFFFFFFFFu) return false;
          cLen[CLORDER[i]] = (int)v;
        }
        if (!sc->codeTab.build(cLen, 19)) return false;
        memset(sc->lengths, 0, sizeof(sc->lengths));
        int idx = 0;
        while (idx < nlen + ndist) {
          int sym = sc->codeTab.decode(br);
          if (sym < 0) return false;
          if (sym < 16) {
            sc->lengths[idx++] = sym;
          } else {
            int val = 0;
            int rep = 0;
            if (sym == 16) {
              if (idx == 0) return false;
              val = sc->lengths[idx - 1];
              rep = 3 + (int)br.readBits(2);
            } else if (sym == 17) {
              val = 0;
              rep = 3 + (int)br.readBits(3);
            } else {
              val = 0;
              rep = 11 + (int)br.readBits(7);
            }
            if (idx + rep > nlen + ndist) return false;
            for (int r = 0; r < rep; r++) sc->lengths[idx++] = val;
          }
        }
        if (!sc->litTab.build(sc->lengths, nlen) || !sc->distTab.build(sc->lengths + nlen, ndist)) return false;
      }

      while (true) {
        int sym = sc->litTab.decode(br);
        if (sym < 0) return false;
        if (sym < 256) {
          if (dst.size() >= maxOut) return false;
          dst.push_back((uint8_t)sym);
        } else if (sym == 256) {
          break;
        } else {
          int lIdx = sym - 257;
          if (lIdx < 0 || lIdx >= 29) return false;
          uint32_t ex = br.readBits(LEXTRA[lIdx]);
          if (ex == 0xFFFFFFFFu) return false;
          size_t mlen = (size_t)LBASE[lIdx] + (size_t)ex;

          int dSym = sc->distTab.decode(br);
          if (dSym < 0 || dSym >= 30) return false;
          uint32_t dex = br.readBits(DEXTRA[dSym]);
          if (dex == 0xFFFFFFFFu) return false;
          size_t mdist = (size_t)DBASE[dSym] + (size_t)dex;
          if (mdist == 0 || mdist > dst.size()) return false;
          if (dst.size() + mlen > maxOut) return false;
          for (size_t k = 0; k < mlen; k++) {
            uint8_t b = dst[dst.size() - mdist];
            dst.push_back(b);
          }
        }
      }
    } else {
      return false;
    }
  }
  return true;
}

} // namespace Deflate

// ---------- Lecteur & Ecrivain d'archive .capp (ZIP standard) ----------
inline bool unpackCappBuffer(const uint8_t* zipData, size_t zipLen,
                             std::vector<ZipEntryData>& outEntries,
                             std::string& outErr,
                             size_t maxFileBytes = 65536,
                             size_t maxTotalBytes = 196608) {
  outEntries.clear();
  outErr.clear();
  if (!zipData || zipLen < 22) { outErr = "Archive trop petite"; return false; }

  // Trouve End of Central Directory (PK\x05\x06)
  size_t eocd = zipLen;
  size_t searchStart = (zipLen > 65557) ? (zipLen - 65557) : 0;
  for (size_t p = zipLen - 22 + 1; p > searchStart; p--) {
    size_t idx = p - 1;
    if (zipData[idx] == 0x50 && zipData[idx + 1] == 0x4B &&
        zipData[idx + 2] == 0x05 && zipData[idx + 3] == 0x06) {
      eocd = idx;
      break;
    }
  }
  if (eocd == zipLen) { outErr = "Signature ZIP absente"; return false; }

  uint16_t count = zipLe16(zipData + eocd + 10);
  uint32_t cdSize = zipLe32(zipData + eocd + 12);
  uint32_t cdOff = zipLe32(zipData + eocd + 16);
  if (count == 0 || (uint64_t)cdOff + (uint64_t)cdSize > zipLen) {
    outErr = "Repertoire ZIP corrompu";
    return false;
  }

  size_t totalOut = 0;
  size_t pos = cdOff;
  for (uint16_t k = 0; k < count; k++) {
    if (pos + 46 > zipLen || zipLe32(zipData + pos) != 0x02014B50u) {
      outErr = "Entree ZIP invalide";
      return false;
    }
    uint16_t method = zipLe16(zipData + pos + 10);
    uint32_t crcExp = zipLe32(zipData + pos + 16);
    uint32_t compSz = zipLe32(zipData + pos + 20);
    uint32_t rawSz = zipLe32(zipData + pos + 24);
    uint16_t nameLen = zipLe16(zipData + pos + 28);
    uint16_t extLen = zipLe16(zipData + pos + 30);
    uint16_t cmtLen = zipLe16(zipData + pos + 32);
    uint32_t lfhOff = zipLe32(zipData + pos + 42);
    if (pos + 46 + nameLen + extLen + cmtLen > zipLen) {
      outErr = "Nom entree tronque";
      return false;
    }
    std::string nm((const char*)(zipData + pos + 46), nameLen);
    pos += 46 + nameLen + extLen + cmtLen;

    // Ignore les dossiers vides (terminant par '/')
    if (!nm.empty() && nm[nm.size() - 1] == '/') continue;
    if (!isSafeArchiveEntry(nm.c_str())) {
      outErr = "Chemin interdit dans .capp";
      return false;
    }
    if (rawSz > maxFileBytes || totalOut + rawSz > maxTotalBytes) {
      outErr = "Fichier trop gros (sans PSRAM)";
      return false;
    }

    if (lfhOff + 30 > zipLen || zipLe32(zipData + lfhOff) != 0x04034B50u) {
      outErr = "Header local corrompu";
      return false;
    }
    uint16_t lNameLen = zipLe16(zipData + lfhOff + 26);
    uint16_t lExtLen = zipLe16(zipData + lfhOff + 28);
    size_t dataOff = (size_t)lfhOff + 30 + lNameLen + lExtLen;
    if (dataOff + compSz > zipLen) {
      outErr = "Donnees ZIP tronquees";
      return false;
    }

    ZipEntryData ze;
    ze.name = nm;
    if (method == 0) {
      ze.bytes.assign(zipData + dataOff, zipData + dataOff + compSz);
    } else if (method == 8) {
      if (rawSz > 0) ze.bytes.reserve(rawSz);
      if (!Deflate::inflateBlocks(zipData + dataOff, compSz, ze.bytes, maxFileBytes)) {
        outErr = "Decompression DEFLATE echouee";
        return false;
      }
    } else {
      outErr = "Methode ZIP non supportee";
      return false;
    }

    uint32_t crcGot = crc32Update(0, ze.bytes.data(), ze.bytes.size());
    if (crcGot != crcExp) {
      outErr = "Checksum CRC-32 invalide";
      return false;
    }
    totalOut += ze.bytes.size();
    outEntries.push_back(ze);
  }
  return !outEntries.empty();
}

inline bool packCappBuffer(const std::vector<ZipEntryData>& entries, std::vector<uint8_t>& outZip) {
  outZip.clear();
  if (entries.empty()) return false;
  struct CdInfo { std::string name; uint32_t crc, size, offset; };
  std::vector<CdInfo> cds;
  cds.reserve(entries.size());

  for (size_t i = 0; i < entries.size(); i++) {
    const ZipEntryData& e = entries[i];
    if (!isSafeArchiveEntry(e.name.c_str())) return false;
    uint32_t off = (uint32_t)outZip.size();
    uint32_t crc = crc32Update(0, e.bytes.data(), e.bytes.size());
    uint32_t sz = (uint32_t)e.bytes.size();
    // Local file header
    pushLe32(outZip, 0x04034B50u);
    pushLe16(outZip, 20);  // version needed
    pushLe16(outZip, 0);   // flags
    pushLe16(outZip, 0);   // method = STORE
    pushLe16(outZip, 0);   // time
    pushLe16(outZip, 0);   // date
    pushLe32(outZip, crc);
    pushLe32(outZip, sz);
    pushLe32(outZip, sz);
    pushLe16(outZip, (uint16_t)e.name.size());
    pushLe16(outZip, 0);   // extra len
    for (size_t c = 0; c < e.name.size(); c++) outZip.push_back((uint8_t)e.name[c]);
    outZip.insert(outZip.end(), e.bytes.begin(), e.bytes.end());
    cds.push_back({e.name, crc, sz, off});
  }

  uint32_t cdStart = (uint32_t)outZip.size();
  for (size_t i = 0; i < cds.size(); i++) {
    const CdInfo& c = cds[i];
    pushLe32(outZip, 0x02014B50u);
    pushLe16(outZip, 20);
    pushLe16(outZip, 20);
    pushLe16(outZip, 0);
    pushLe16(outZip, 0);
    pushLe16(outZip, 0);
    pushLe16(outZip, 0);
    pushLe32(outZip, c.crc);
    pushLe32(outZip, c.size);
    pushLe32(outZip, c.size);
    pushLe16(outZip, (uint16_t)c.name.size());
    pushLe16(outZip, 0);
    pushLe16(outZip, 0);
    pushLe16(outZip, 0);
    pushLe16(outZip, 0);
    pushLe32(outZip, 0);
    pushLe32(outZip, c.offset);
    for (size_t k = 0; k < c.name.size(); k++) outZip.push_back((uint8_t)c.name[k]);
  }
  uint32_t cdSize = (uint32_t)outZip.size() - cdStart;

  // End of Central Directory
  pushLe32(outZip, 0x06054B50u);
  pushLe16(outZip, 0);
  pushLe16(outZip, 0);
  pushLe16(outZip, (uint16_t)cds.size());
  pushLe16(outZip, (uint16_t)cds.size());
  pushLe32(outZip, cdSize);
  pushLe32(outZip, cdStart);
  pushLe16(outZip, 0);
  return true;
}

} // namespace CardApp
