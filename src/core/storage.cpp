#include "core/storage.h"
#include "config.h"
#include <SD.h>
#include <LittleFS.h>
#include <SPI.h>

Storage STO;

bool Storage::begin() {
  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  sdOk = SD.begin(PIN_SD_CS, SPI, 25000000);
  lfsOk = LittleFS.begin(true);
  if (sdOk) ensureDirs();
  if (lfsOk) {
    LittleFS.mkdir(DIR_NOTES);
    LittleFS.mkdir(DIR_EBOOKS);
    LittleFS.mkdir(DIR_SYSTEM);
    LittleFS.mkdir(DIR_WALLS);
  }
  return sdOk || lfsOk;
}

void Storage::ensureDirs() {
  if (!sdOk) return;
  SD.mkdir(DIR_MUSIC); SD.mkdir(DIR_IR); SD.mkdir(DIR_ROMS);
  SD.mkdir(DIR_NOTES); SD.mkdir(DIR_EBOOKS); SD.mkdir(DIR_SHOTS); SD.mkdir(DIR_WALLS);
  SD.mkdir(DIR_PHOTOS); SD.mkdir(DIR_SYSTEM);
}

fs::FS* Storage::defaultFs() { return sdOk ? (fs::FS*)&SD : (fs::FS*)&LittleFS; }
fs::FS* Storage::fsByIndex(int i) { return i == 0 ? (fs::FS*)&SD : (fs::FS*)&LittleFS; }
const char* Storage::fsName(fs::FS* fs) { return (fs == (fs::FS*)&SD) ? "SD" : "LFS"; }

std::vector<FSEntry> Storage::list(fs::FS* fs, const String& path) {
  std::vector<FSEntry> out;
  File dir = fs->open(path.length() ? path : "/");
  if (!dir || !dir.isDirectory()) return out;
  File e = dir.openNextFile();
  while (e) {
    FSEntry en;
    en.name = e.name();
    en.isDir = e.isDirectory();
    en.size = en.isDir ? 0 : (uint32_t)e.size();
    out.push_back(en);
    e = dir.openNextFile();
  }
  dir.close();
  // Dossiers d'abord, puis ordre alphabetique simple
  for (size_t i = 0; i < out.size(); i++)
    for (size_t j = i + 1; j < out.size(); j++) {
      bool swap = false;
      if (out[i].isDir != out[j].isDir) swap = out[j].isDir;
      else swap = out[j].name < out[i].name;
      if (swap) { FSEntry t = out[i]; out[i] = out[j]; out[j] = t; }
    }
  return out;
}

String Storage::readFile(fs::FS* fs, const String& path, size_t maxBytes) {
  File f = fs->open(path.c_str());
  if (!f) return String();
  size_t n = f.size();
  if (n > maxBytes) n = maxBytes;
  char* buf = (char*)malloc(n + 1);
  if (!buf) { f.close(); return String(); }
  size_t r = f.readBytes(buf, n);
  buf[r] = 0;
  f.close();
  String s(buf);
  free(buf);
  return s;
}
bool Storage::writeFile(fs::FS* fs, const String& path, const String& data) {
  File f = fs->open(path.c_str(), FILE_WRITE);
  if (!f) return false;
  f.write((const uint8_t*)data.c_str(), data.length());
  f.close();
  return true;
}
bool Storage::appendFile(fs::FS* fs, const String& path, const String& data) {
  File f = fs->open(path.c_str(), FILE_APPEND);
  if (!f) return false;
  f.write((const uint8_t*)data.c_str(), data.length());
  f.close();
  return true;
}
bool Storage::removePath(fs::FS* fs, const String& path) {
  File f = fs->open(path.c_str());
  if (f && f.isDirectory()) { f.close(); return fs->rmdir(path.c_str()); }
  if (f) f.close();
  return fs->remove(path.c_str());
}
bool Storage::renamePath(fs::FS* fs, const String& from, const String& to) {
  return fs->rename(from.c_str(), to.c_str());
}
bool Storage::copyFile(fs::FS* fs, const String& from, const String& to) {
  File a = fs->open(from.c_str());
  if (!a) return false;
  File b = fs->open(to.c_str(), FILE_WRITE);
  if (!b) { a.close(); return false; }
  uint8_t buf[512];
  size_t n;
  while ((n = a.read(buf, sizeof(buf))) > 0) b.write(buf, n);
  a.close(); b.close();
  return true;
}
uint64_t Storage::totalBytes(fs::FS* fs) {
  if (fs == (fs::FS*)&SD) return sdOk ? SD.totalBytes() : 0;
  return lfsOk ? LittleFS.totalBytes() : 0;
}
uint64_t Storage::freeBytes(fs::FS* fs) {
  if (fs == (fs::FS*)&SD) return sdOk ? SD.totalBytes() - SD.usedBytes() : 0;
  return lfsOk ? LittleFS.totalBytes() - LittleFS.usedBytes() : 0;
}
String Storage::fmtSize(uint64_t b) {
  if (b < 1024) return String(b) + " o";
  if (b < 1024 * 1024) return String(b / 1024.0, 1) + " Ko";
  if (b < 1024ULL * 1024 * 1024) return String(b / 1048576.0, 1) + " Mo";
  return String(b / 1073741824.0, 2) + " Go";
}
String Storage::extOf(const String& name) {
  int d = name.lastIndexOf('.');
  String e = (d >= 0) ? name.substring(d) : String("");
  e.toLowerCase();
  return e;
}
bool Storage::hasExt(const String& name, const char* ext) { return extOf(name) == ext; }
