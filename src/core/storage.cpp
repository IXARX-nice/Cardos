#include "core/storage.h"
#include "config.h"
#include <SD.h>
#include <LittleFS.h>
#include <SPI.h>
#include "core/i18n.h"

Storage STO;

static void makeTree(fs::FS* fs, bool isSd) {
  fs->mkdir(DIR_ROOT);
  fs->mkdir(DIR_APPS);
  fs->mkdir(DIR_DOWNLOAD);
  fs->mkdir(DIR_NOTES);
  fs->mkdir(DIR_EBOOKS);
  fs->mkdir(DIR_WALLS);
  fs->mkdir(DIR_SYSTEM);
  fs->mkdir(DIR_OTA);
  fs->mkdir(DIR_PCAP);
  fs->mkdir(DIR_LOADOUTS);
  if (isSd) {
    fs->mkdir(DIR_MUSIC);
    fs->mkdir(DIR_IR);
    fs->mkdir(DIR_ROMS);
    fs->mkdir(DIR_SHOTS);
    fs->mkdir(DIR_PHOTOS);
  }
}

bool Storage::begin() {
  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  sdOk = SD.begin(PIN_SD_CS, SPI, 25000000);
  lfsOk = LittleFS.begin(true);
  // Les dossiers systeme (/cardos/...) sont crees UNIQUEMENT sur la carte SD.
  if (sdOk) {
    makeTree(&SD, true);
    migrateLegacyDirs(&SD);
  }
  return sdOk;
}

bool Storage::mountSdRetry() {
  SD.end();
  delay(40);
  SPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  sdOk = SD.begin(PIN_SD_CS, SPI, 25000000);
  if (sdOk) {
    makeTree(&SD, true);
    migrateLegacyDirs(&SD);
  }
  return sdOk;
}

void Storage::ensureDirs() {
  if (sdOk) makeTree(&SD, true);
}

void Storage::ensureParentDirs(fs::FS* fs, const String& filePath) {
  if (!fs) return;
  int slash = 1;
  while ((slash = filePath.indexOf('/', slash)) >= 0) {
    String sub = filePath.substring(0, slash);
    if (sub.length() > 1 && !fs->exists(sub.c_str())) {
      fs->mkdir(sub.c_str());
    }
    slash++;
  }
}

// Migration douce des anciens dossiers v1.0/v1.1 vers /cardos/ (sans ecraser)
void Storage::migrateLegacyDirs(fs::FS* fs) {
  if (!fs) return;
  static const char* const LEGACY[] = {
    "/music", "/ir", "/roms", "/notes", "/ebooks",
    "/screenshots", "/wallpapers", "/photos", "/system"
  };
  for (size_t i = 0; i < sizeof(LEGACY) / sizeof(LEGACY[0]); i++) {
    String oldDir = LEGACY[i];
    if (!fs->exists(oldDir.c_str())) continue;
    File d = fs->open(oldDir.c_str());
    if (!d || !d.isDirectory()) { if (d) d.close(); continue; }
    String newDir = String(DIR_ROOT) + oldDir;
    fs->mkdir(newDir.c_str());
    std::vector<String> moved;
    File e = d.openNextFile();
    while (e) {
      String ename = baseName(e.name());
      bool isD = e.isDirectory();
      e.close();
      if (!isD && ename.length() > 0) {
        String src = oldDir + "/" + ename;
        String dst = newDir + "/" + ename;
        if (!fs->exists(dst.c_str())) {
          if (fs->rename(src.c_str(), dst.c_str()) || copyFile(fs, src, dst)) {
            if (fs->exists(src.c_str()) && fs->exists(dst.c_str())) fs->remove(src.c_str());
          }
        }
      }
      e = d.openNextFile();
    }
    d.close();
    // Tente de supprimer l'ancien dossier uniquement s'il est desormais vide
    fs->rmdir(oldDir.c_str());
  }
}

fs::FS* Storage::defaultFs() { return sdOk ? (fs::FS*)&SD : nullptr; }
fs::FS* Storage::fsByIndex(int i) { return i == 0 ? (fs::FS*)&SD : (fs::FS*)&LittleFS; }
const char* Storage::fsName(fs::FS* fs) { return (fs == (fs::FS*)&SD) ? "SD" : "LFS"; }

String Storage::baseName(const String& path) {
  int sl = path.lastIndexOf('/');
  return (sl >= 0) ? path.substring(sl + 1) : path;
}

std::vector<FSEntry> Storage::list(fs::FS* fs, const String& path) {
  std::vector<FSEntry> out;
  if (!fs) return out;
  File dir = fs->open(path.length() ? path : "/");
  if (!dir || !dir.isDirectory()) return out;
  File e = dir.openNextFile();
  while (e) {
    FSEntry en;
    en.name = baseName(e.name());
    en.isDir = e.isDirectory();
    en.size = en.isDir ? 0 : (uint32_t)e.size();
    if (en.name.length() > 0) out.push_back(en);
    e = dir.openNextFile();
  }
  dir.close();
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
  if (!fs) return String();
  File f = fs->open(path.c_str());
  if (!f || f.isDirectory()) { if (f) f.close(); return String(); }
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
  return writeBytes(fs, path, (const uint8_t*)data.c_str(), data.length());
}

bool Storage::writeBytes(fs::FS* fs, const String& path, const uint8_t* data, size_t len) {
  if (!fs) return false;
  ensureParentDirs(fs, path);
  File f = fs->open(path.c_str(), FILE_WRITE);
  if (!f) return false;
  size_t written = len > 0 ? f.write(data, len) : 0;
  f.close();
  return written == len;
}

bool Storage::appendFile(fs::FS* fs, const String& path, const String& data) {
  if (!fs) return false;
  ensureParentDirs(fs, path);
  File f = fs->open(path.c_str(), FILE_APPEND);
  if (!f) return false;
  f.write((const uint8_t*)data.c_str(), data.length());
  f.close();
  return true;
}

bool Storage::removePath(fs::FS* fs, const String& path) {
  if (!fs) return false;
  File f = fs->open(path.c_str());
  if (f && f.isDirectory()) { f.close(); return fs->rmdir(path.c_str()); }
  if (f) f.close();
  return fs->remove(path.c_str());
}

bool Storage::removeRecursive(fs::FS* fs, const String& path) {
  if (!fs || !fs->exists(path.c_str())) return false;
  File f = fs->open(path.c_str());
  if (!f) return false;
  if (!f.isDirectory()) {
    f.close();
    return fs->remove(path.c_str());
  }
  std::vector<FSEntry> children;
  File e = f.openNextFile();
  while (e) {
    FSEntry en;
    en.name = baseName(e.name());
    en.isDir = e.isDirectory();
    if (en.name.length() > 0) children.push_back(en);
    e = f.openNextFile();
  }
  f.close();
  for (auto& c : children) {
    String cp = (path == "/") ? ("/" + c.name) : (path + "/" + c.name);
    if (c.isDir) removeRecursive(fs, cp);
    else fs->remove(cp.c_str());
  }
  return fs->rmdir(path.c_str());
}

uint64_t Storage::dirSize(fs::FS* fs, const String& path) {
  if (!fs || !fs->exists(path.c_str())) return 0;
  File f = fs->open(path.c_str());
  if (!f) return 0;
  if (!f.isDirectory()) { uint64_t s = f.size(); f.close(); return s; }
  uint64_t total = 0;
  std::vector<FSEntry> children;
  File e = f.openNextFile();
  while (e) {
    FSEntry en;
    en.name = baseName(e.name());
    en.isDir = e.isDirectory();
    en.size = en.isDir ? 0 : (uint32_t)e.size();
    children.push_back(en);
    e = f.openNextFile();
  }
  f.close();
  for (auto& c : children) {
    if (c.isDir) {
      String cp = (path == "/") ? ("/" + c.name) : (path + "/" + c.name);
      total += dirSize(fs, cp);
    } else {
      total += c.size;
    }
  }
  return total;
}

bool Storage::renamePath(fs::FS* fs, const String& from, const String& to) {
  if (!fs) return false;
  return fs->rename(from.c_str(), to.c_str());
}

bool Storage::copyFile(fs::FS* fs, const String& from, const String& to) {
  if (!fs) return false;
  ensureParentDirs(fs, to);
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
  if (b < 1024) return String(b) + L3(" o", " B", " B");
  if (b < 1024 * 1024) return String(b / 1024.0, 1) + L3(" Ko", " KB", " KB");
  if (b < 1024ULL * 1024 * 1024) return String(b / 1048576.0, 1) + L3(" Mo", " MB", " MB");
  return String(b / 1073741824.0, 2) + L3(" Go", " GB", " GB");
}

String Storage::extOf(const String& name) {
  int d = name.lastIndexOf('.');
  String e = (d >= 0) ? name.substring(d) : String("");
  e.toLowerCase();
  return e;
}

bool Storage::hasExt(const String& name, const char* ext) { return extOf(name) == ext; }
