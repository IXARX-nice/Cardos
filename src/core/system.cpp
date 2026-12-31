#include "core/system.h"
#include "core/logic.h"
#include "core/storage.h"
#include "core/audio.h"
#include "core/ui.h"
#include "config.h"
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>
#include <sys/time.h>
#include <SD.h>
#include <esp_system.h>
#include <stdio.h>

CardSystem SYS;

void CardSystem::begin() {
  load();
  _lastActivityMs = millis();
  _dimmed = false;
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
  s.wifiAutoBoot = p.getBool("wboot", s.wifiAutoBoot);
  s.ebookFont = p.getChar("ebookfont", s.ebookFont);
  s.dimTimeoutSec = CardLogic::normalizeDimTimeout(p.getUChar("dimsec", s.dimTimeoutSec));
  s.wallpaperPath = p.getString("wall", "");
  s.storeUrl = p.getString("storeurl", "");
  if (s.wallpaperPath.length() && !CardLogic::isValidWallpaperPath(s.wallpaperPath.c_str())) {
    s.wallpaperPath = "";
  }
  p.end();
}

void CardSystem::save() {
  Preferences p;
  if (!p.begin("cardos", false)) return;
  p.putUChar("theme", s.theme);
  p.putUChar("bright", s.brightness);
  p.putUChar("vol", s.volume);
  p.putBool("silent", s.silent);
  p.putBool("wboot", s.wifiAutoBoot);
  p.putChar("ebookfont", s.ebookFont);
  p.putUChar("dimsec", s.dimTimeoutSec);
  p.putString("wall", s.wallpaperPath);
  p.putString("storeurl", s.storeUrl);
  p.end();
}

void CardSystem::applyBrightness() {
  uint8_t b = s.torch ? 255 : (_dimmed ? (uint8_t)(s.brightness > 28 ? 20 : 12) : s.brightness);
  M5Cardputer.Display.setBrightness(b);
}

void CardSystem::setBrightness(uint8_t v) {
  s.brightness = v;
  _dimmed = false;
  _lastActivityMs = millis();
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

void CardSystem::setDimTimeout(uint8_t sec) {
  s.dimTimeoutSec = CardLogic::normalizeDimTimeout(sec);
  _dimmed = false;
  _lastActivityMs = millis();
  applyBrightness();
  save();
}

void CardSystem::setWifiAutoBoot(bool on) {
  s.wifiAutoBoot = on;
  save();
}

void CardSystem::setStoreUrl(const String& url) {
  s.storeUrl = url;
  s.storeUrl.trim();
  save();
}

String CardSystem::activeStoreUrl() const {
  return s.storeUrl.length() ? s.storeUrl : String(STORE_DEFAULT_URL);
}

void CardSystem::setWallpaper(const String& path) {
  if (path.length() == 0) {
    s.wallpaperPath = "";
    save();
    return;
  }
  if (!CardLogic::isValidWallpaperPath(path.c_str())) return;
  s.wallpaperPath = path;
  save();
}

void CardSystem::notifyActivity() {
  _lastActivityMs = millis();
  if (_dimmed) {
    _dimmed = false;
    applyBrightness();
  }
}

void CardSystem::updateDim() {
  if (CardLogic::shouldDimScreen(s.torch, s.dimTimeoutSec, millis(), _lastActivityMs)) {
    if (!_dimmed) {
      _dimmed = true;
      applyBrightness();
    }
  } else if (_dimmed) {
    _dimmed = false;
    applyBrightness();
  }
}

void CardSystem::setWifi(bool on) {
  s.wifiOn = on;
  if (on) {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
  } else {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    _bootWifiState = 2; // stop tentative boot
  }
}

void CardSystem::setBt(bool on) {
  s.btOn = on;
}

void CardSystem::startBootWifi() {
  if (!s.wifiAutoBoot) return;
  setWifi(true);
  fs::FS* fs = STO.defaultFs();
  if (!fs) { _bootWifiState = 2; return; }
  String data = STO.readFile(fs, String(DIR_SYSTEM) + "/wifi.txt", 4096);
  if (data.length() == 0) { _bootWifiState = 2; return; }
  // Prend le dernier identifiant valide enregistre
  String ssid, pass;
  int i = 0;
  while (i < (int)data.length()) {
    int nl = data.indexOf('\n', i);
    String line = (nl < 0) ? data.substring(i) : data.substring(i, nl);
    line.trim();
    int tab = line.indexOf('\t');
    if (tab > 0) {
      ssid = line.substring(0, tab);
      pass = line.substring(tab + 1);
    }
    if (nl < 0) break;
    i = nl + 1;
  }
  if (ssid.length() == 0) { _bootWifiState = 2; return; }
  WiFi.begin(ssid.c_str(), pass.length() ? pass.c_str() : nullptr);
  _bootWifiState = 1;
  _bootWifiStartMs = millis();
}

void CardSystem::tickBootWifi() {
  if (_bootWifiState != 1) return;
  if (WiFi.status() == WL_CONNECTED) {
    _bootWifiState = 2;
    configTime(3600, 0, "pool.ntp.org", "time.google.com", "fr.pool.ntp.org");
    toast("Wi-Fi: " + WiFi.SSID(), 1800);
    return;
  }
  if (millis() - _bootWifiStartMs > 15000) {
    _bootWifiState = 2;
  }
}

void CardSystem::tickTimers() {
  uint32_t nowMs = millis();
  // Minuteur en arriere-plan
  if (timers.timerRun && CardLogic::timerExpired(timers.timerEndMs, nowMs)) {
    timers.timerRun = false;
    timers.timerDone = true;
    timers.timerLastBeep = 0;
    notifyActivity();
    AudioFX::notify();
    toast("Minuteur termine !", 4000);
  }
  if (timers.timerDone && nowMs - timers.timerLastBeep > 1200) {
    timers.timerLastBeep = nowMs;
    AudioFX::lowBattery();
  }
  // Pomodoro en arriere-plan
  if (timers.pomoRun && CardLogic::timerExpired(timers.pomoEndMs, nowMs)) {
    timers.pomoRun = false;
    timers.pomoEndMs = -1;
    if (timers.pomoWork) timers.pomoCycles++;
    timers.pomoWork = !timers.pomoWork;
    notifyActivity();
    AudioFX::notify();
    toast(timers.pomoWork ? "Pause finie, au travail !" : "Session finie, pause !", 4000);
  }
  // Alarme HH:MM en arriere-plan
  if (timers.alarmH >= 0 && clockValid()) {
    struct tm tmv;
    if (getLocalTime(&tmv, 0)) {
      int curMin = tmv.tm_hour * 60 + tmv.tm_min;
      if (tmv.tm_hour == timers.alarmH && tmv.tm_min == timers.alarmM &&
          timers.alarmFiredMin != curMin) {
        timers.alarmFiredMin = (int16_t)curMin;
        timers.alarmLastBeep = nowMs;
        notifyActivity();
        AudioFX::notify();
        toast("ALARME !", 4000);
      } else if (timers.alarmFiredMin == curMin && nowMs - timers.alarmLastBeep > 1200) {
        timers.alarmLastBeep = nowMs;
        AudioFX::lowBattery();
      }
    }
  }
}

bool CardSystem::hasActiveTimer() const {
  return timers.timerRun || timers.timerDone || timers.pomoRun;
}

bool CardSystem::timerBadgeStr(char* out, size_t cap) const {
  if (!out || cap < 6) return false;
  uint32_t nowMs = millis();
  if (timers.timerDone) {
    snprintf(out, cap, "00:00!");
    return true;
  }
  if (timers.timerRun) {
    CardLogic::formatDurationMs(CardLogic::timerRemainingMs(timers.timerEndMs, nowMs), out, cap);
    return true;
  }
  if (timers.pomoRun) {
    CardLogic::formatDurationMs(CardLogic::timerRemainingMs(timers.pomoEndMs, nowMs), out, cap);
    return true;
  }
  return false;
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
  return getLocalTime(&tmv, 0) && tmv.tm_year >= 120;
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
  M5Cardputer.Power.deepSleep();
}

String CardSystem::sysInfoLine() {
  char buf[64];
  snprintf(buf, sizeof(buf), "%s @%dMHz", ESP.getChipModel(), (int)ESP.getCpuFreqMHz());
  return String(buf);
}
