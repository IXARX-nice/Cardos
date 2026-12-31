#include "core/system.h"
#include "config.h"
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>
#include <sys/time.h>
#include <SD.h>
#include <esp_system.h>

CardSystem SYS;

void CardSystem::begin() {
  load();
  applyBrightness();
  M5Cardputer.Speaker.setVolume(s.volume);
}

void CardSystem::load() {
  Preferences p;
  if (!p.begin("cardos", true)) return;
  s.theme = p.getUChar("theme", s.theme);
  s.brightness = p.getUChar("bright", s.brightness);
  s.volume = p.getUChar("vol", s.volume);
  s.silent = p.getBool("silent", s.silent);
  s.ebookFont = p.getChar("ebookfont", s.ebookFont);
  p.end();
}
void CardSystem::save() {
  Preferences p;
  if (!p.begin("cardos", false)) return;
  p.putUChar("theme", s.theme);
  p.putUChar("bright", s.brightness);
  p.putUChar("vol", s.volume);
  p.putBool("silent", s.silent);
  p.putChar("ebookfont", s.ebookFont);
  p.end();
}

void CardSystem::applyBrightness() {
  uint8_t b = s.torch ? 255 : s.brightness;
  M5Cardputer.Display.setBrightness(b);
}
void CardSystem::setBrightness(uint8_t v) {
  s.brightness = v;
  applyBrightness();
  save();
}
void CardSystem::setVolume(uint8_t v) {
  s.volume = v;
  M5Cardputer.Speaker.setVolume(v);
  save();
}
void CardSystem::setSilent(bool v) {
  s.silent = v;
  save();
}

void CardSystem::setWifi(bool on) {
  s.wifiOn = on;
  if (on) {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
  } else {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
}
void CardSystem::setBt(bool on) {
  // Le flag est memorise ici ; la pile Bluedroid est (des)initialisee par
  // l'app Bluetooth (BLEDevice::init/deinit) pour eviter un double deinit.
  s.btOn = on;
}

int CardSystem::batteryLevel() {
  if (millis() - _batCacheMs > 2000 || _batCache < 0) {
    _batCacheMs = millis();
    _batCache = M5Cardputer.Power.getBatteryLevel();
    _batVoltCache = M5Cardputer.Power.getBatteryVoltage();
    _batChargingCache = M5Cardputer.Power.isCharging();
  }
  return _batCache;
}
int CardSystem::batteryVoltageMv() {
  batteryLevel();
  return _batVoltCache;
}
bool CardSystem::charging() {
  batteryLevel();
  return _batChargingCache;
}

time_t CardSystem::now() { return time(nullptr); }
bool CardSystem::clockValid() {
  struct tm tmv;
  return getLocalTime(&tmv, 0) && tmv.tm_year >= 120; // >= 2020
}
String CardSystem::timeStr() {
  struct tm tmv;
  if (!getLocalTime(&tmv, 0)) return "--:--";
  char buf[8];
  strftime(buf, sizeof(buf), "%H:%M", &tmv);
  return String(buf);
}
String CardSystem::dateStr() {
  struct tm tmv;
  static const char* jours[] = {"Dim", "Lun", "Mar", "Mer", "Jeu", "Ven", "Sam"};
  if (!getLocalTime(&tmv, 0)) return "----/--/--";
  char buf[24];
  snprintf(buf, sizeof(buf), "%s %02d/%02d/%04d", jours[tmv.tm_wday ? tmv.tm_wday : 0],
           tmv.tm_mday, tmv.tm_mon + 1, tmv.tm_year + 1900);
  return String(buf);
}
bool CardSystem::syncNtp(uint32_t timeoutMs) {
  if (!s.wifiOn) setWifi(true);
  if (WiFi.status() != WL_CONNECTED) return false;
  configTime(3600, 0, "pool.ntp.org", "time.google.com", "fr.pool.ntp.org");
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    if (clockValid()) return true;
    delay(100);
  }
  return clockValid();
}
bool CardSystem::setClock(int hour, int min, int sec) {
  struct tm tmv;
  time_t t = time(nullptr);
  if (!localtime_r(&t, &tmv)) return false;
  tmv.tm_hour = hour; tmv.tm_min = min; tmv.tm_sec = sec;
  // mktime interprete en heure locale (TZ definie par configTime ou defaut UTC)
  time_t nt = mktime(&tmv);
  if (nt == (time_t)-1) return false;
  struct timeval tv = {nt, 0};
  return settimeofday(&tv, nullptr) == 0;
}

bool CardSystem::screenshot(M5Canvas& canvas) {
  // Recherche un nom libre /screenshots/shot_NNN.bmp
  int idx = 0;
  String path;
  do {
    char buf[48];
    snprintf(buf, sizeof(buf), "%s/shot_%03d.bmp", DIR_SHOTS, idx++);
    path = buf;
  } while (SD.exists(path.c_str()) && idx < 1000);

  int w = canvas.width(), h = canvas.height();
  int rowBytes = ((w * 3 + 3) / 4) * 4;
  uint32_t imgSize = (uint32_t)rowBytes * h;
  File f = SD.open(path.c_str(), FILE_WRITE);
  if (!f) return false;
  uint8_t hdr[54] = {0};
  hdr[0] = 'B'; hdr[1] = 'M';
  uint32_t fileSize = 54 + imgSize;
  memcpy(hdr + 2, &fileSize, 4);
  uint32_t off = 54; memcpy(hdr + 10, &off, 4);
  uint32_t hdrSize = 40; memcpy(hdr + 14, &hdrSize, 4);
  int32_t W = w, Hh = h;
  memcpy(hdr + 18, &W, 4); memcpy(hdr + 22, &Hh, 4);
  uint16_t planes = 1, bpp = 24;
  memcpy(hdr + 26, &planes, 2); memcpy(hdr + 28, &bpp, 2);
  memcpy(hdr + 34, &imgSize, 4);
  f.write(hdr, 54);

  static uint8_t* line = nullptr;
  if (!line) line = (uint8_t*)malloc(rowBytes);
  if (!line) { f.close(); return false; }
  memset(line, 0, rowBytes);
  for (int y = h - 1; y >= 0; y--) {
    memset(line, 0, rowBytes);
    for (int x = 0; x < w; x++) {
      uint16_t c = (uint16_t)canvas.readPixel(x, y);
      line[x * 3 + 0] = (uint8_t)(((c >> 0) & 0x1F) * 255 / 31);  // B
      line[x * 3 + 1] = (uint8_t)(((c >> 5) & 0x3F) * 255 / 63);  // G
      line[x * 3 + 2] = (uint8_t)(((c >> 11) & 0x1F) * 255 / 31); // R
    }
    f.write(line, rowBytes);
  }
  f.close();
  return true;
}

void CardSystem::reboot() {
  save();
  delay(120);
  esp_restart();
}
void CardSystem::deepSleep() {
  M5Cardputer.Display.setBrightness(0);
  M5Cardputer.Power.deepSleep(); // reveil par bouton G0 / timer RTC
}
String CardSystem::sysInfoLine() {
  char buf[64];
  snprintf(buf, sizeof(buf), "%s @%dMHz", ESP.getChipModel(), (int)ESP.getCpuFreqMHz());
  return String(buf);
}
