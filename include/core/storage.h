#pragma once
#include <Arduino.h>
#include <FS.h>
#include <vector>

struct FSEntry {
  String name;
  bool isDir = false;
  uint32_t size = 0;
};

// Abstraction SD (SPI GPIO12/14/39/40) + LittleFS interne (fallback).
class Storage {
public:
  bool sdOk = false;
  bool lfsOk = false;
  bool begin();
  void ensureDirs();
  fs::FS* defaultFs();                    // SD si presente sinon LittleFS
  fs::FS* fsByIndex(int i);               // 0=SD 1=LittleFS
  const char* fsName(fs::FS* fs);
  std::vector<FSEntry> list(fs::FS* fs, const String& path);
  String readFile(fs::FS* fs, const String& path, size_t maxBytes = 65536);
  bool writeFile(fs::FS* fs, const String& path, const String& data);
  bool appendFile(fs::FS* fs, const String& path, const String& data);
  bool removePath(fs::FS* fs, const String& path); // fichier ou dossier vide
  bool renamePath(fs::FS* fs, const String& from, const String& to);
  bool copyFile(fs::FS* fs, const String& from, const String& to);
  uint64_t totalBytes(fs::FS* fs);
  uint64_t freeBytes(fs::FS* fs);
  static String fmtSize(uint64_t bytes);
  static String extOf(const String& name); // ".txt" en minuscules
  static bool hasExt(const String& name, const char* ext);
};

extern Storage STO;
