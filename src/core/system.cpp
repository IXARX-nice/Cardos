#include "core/system.h"
#include "core/i18n.h"
#include "core/logic.h"
#include "core/storage.h"
#include "core/audio.h"
#include "core/ui.h"
#include "core/wifi_mgr.h"
#include "config.h"
#include <Preferences.h>
#include <WiFi.h>
#include <time.h>
#include <sys/time.h>
#include <SD.h>
#include <LittleFS.h>
#include <esp_system.h>
#include <stdio.h>

CardSystem SYS;


static uint32_t extractBmpSeedColor(const String& path, uint32_t fallback) {
  if (path.length() == 0) return fallback;
  fs::FS* fs = nullptr;
  if (STO.sdOk && SD.exists(path.c_str())) fs = STO.fsByIndex(0);
  else if (STO.lfsOk && LittleFS.exists(path.c_str())) fs = STO.fsByIndex(1);
  if (!fs) return fallback;
  File f = fs->open(path.c_str(), "r");
  if (!f) return fallback;
  uint8_t hdr[54];
  if (f.read(hdr, 54) != 54 || hdr[0] != 'B' || hdr[1] != 'M') { f.close(); return fallback; }
  uint32_t off = (uint32_t)hdr[10] | ((uint32_t)hdr[11] << 8) | ((uint32_t)hdr[12] << 16) | ((uint32_t)hdr[13] << 24);
  int32_t w = (int32_t)((uint32_t)hdr[18] | ((uint32_t)hdr[19] << 8) | ((uint32_t)hdr[20] << 16) | ((uint32_t)hdr[21] << 24));
  int32_t h = (int32_t)((uint32_t)hdr[22] | ((uint32_t)hdr[23] << 8) | ((uint32_t)hdr[24] << 16) | ((uint32_t)hdr[25] << 24));
  uint16_t bpp = (uint16_t)hdr[28] | ((uint16_t)hdr[29] << 8);
  if (w <= 0 || h == 0 || bpp != 24) { f.close(); return fallback; }
  int32_t ah = h < 0 ? -h : h;
  uint32_t rowStride = ((uint32_t)w * 3u + 3u) & ~3u;
  // Echantillonne jusqu'a 36 pixels repartis et retient la teinte la plus vive
  double sr = 0, sg = 0, sb = 0, sw = 0;
  for (int gy = 0; gy < 6; gy++) {
    uint32_t py = (uint32_t)((gy * 2 + 1) * ah / 12);
    for (int gx = 0; gx < 6; gx++) {
      uint32_t px = (uint32_t)((gx * 2 + 1) * w / 12);
      if (!f.seek(off + py * rowStride + px * 3u)) continue;
      uint8_t bgr[3];
      if (f.read(bgr, 3) != 3) continue;
      uint32_t col = ((uint32_t)bgr[2] << 16) | ((uint32_t)bgr[1] << 8) | bgr[0];
      float hh, ss, ll;
      rgbToHsl(col, hh, ss, ll);
      if (ll > 0.12f && ll < 0.88f) {
        double wt = (double)(ss * ss + 0.08f);
        sr += bgr[2] * wt;
        sg += bgr[1] * wt;
        sb += bgr[0] * wt;
        sw += wt;
      }
    }
  }
  f.close();
  if (sw < 0.1) return fallback;
  uint32_t r = (uint32_t)(sr / sw);
  uint32_t g = (uint32_t)(sg / sw);
  uint32_t b = (uint32_t)(sb / sw);
  if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
  return (r << 16) | (g << 8) | b;
}

void CardSystem::rebuildTheme() {
  uint8_t idx = s.theme % THEME_COUNT;
  uint32_t seed = THEME_SEEDS[idx];
  if (s.wallDynamicColor && s.wallpaperPath.length() > 0) {
    seed = extractBmpSeedColor(s.wallpaperPath, seed);
  }
  _seedColor = seed;
  M3Style st = (M3Style)(s.m3Style % (uint8_t)M3Style::COUNT);
  bool isAmoled = (idx == 4);
  const char* nm = (s.wallDynamicColor && s.wallpaperPath.length() > 0) ? L3("Dynamique", "Dynamic", "Dinamico") : THEMES[idx].name;
  _activeTheme = generateMonetTheme(nm, seed, st, isAmoled);
}

void CardSystem::setM3Style(uint8_t st) {
  s.m3Style = st % (uint8_t)M3Style::COUNT;
  rebuildTheme();
  save();
}

void CardSystem::setWallDynamicColor(bool on) {
  s.wallDynamicColor = on;
  rebuildTheme();
  save();
}

void CardSystem::setHudScreensaver(bool on) {
  s.hudScreensaver = on;
  save();
}

void CardSystem::setLang(Lang l, bool persist) {
  uint8_t v = (uint8_t)l;
  if (v >= (uint8_t)Lang::COUNT) v = 0;
  s.lang = v;
  s.langChosen = true;
  g_osLang = (Lang)v;
  if (persist) save();
}

void CardSystem::begin() {
  load();
  rebuildTheme();
  _lastActivityMs = millis();
  _dimmed = false;
  _power = ScreenPower::Active;
  _dimStartMs = 0;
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
  s.dnd = p.getBool("dnd", s.dnd);
  s.powerProfile = p.getUChar("pwr", s.powerProfile);
  if (s.powerProfile > 2) s.powerProfile = 2;
  s.tzIndex = p.getUChar("tz", s.tzIndex);
  if (s.tzIndex > 5) s.tzIndex = 1;
  s.wifiAutoBoot = p.getBool("wboot", s.wifiAutoBoot);
  s.btOn = p.getBool("bton", s.btOn);
  s.ebookFont = p.getChar("ebookfont", s.ebookFont);
  s.dimTimeoutSec = CardLogic::normalizeDimTimeout(p.getUChar("dimsec", s.dimTimeoutSec));
  s.wallpaperPath = p.getString("wall", "");
  s.storeUrl = p.getString("storeurl", "");
  s.m3Style = p.getUChar("m3style", s.m3Style);
  s.wallDynamicColor = p.getBool("m3wall", s.wallDynamicColor);
  s.hudScreensaver = p.getBool("hudss", s.hudScreensaver);
  s.lang = p.getUChar("lang", s.lang);
  if (s.lang >= (uint8_t)Lang::COUNT) s.lang = 0;
  s.langChosen = p.getBool("langset", s.langChosen);
  g_osLang = (Lang)s.lang;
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
  p.putBool("dnd", s.dnd);
  p.putUChar("pwr", s.powerProfile);
  p.putUChar("tz", s.tzIndex);
  p.putBool("wboot", s.wifiAutoBoot);
  p.putBool("bton", s.btOn);
  p.putChar("ebookfont", s.ebookFont);
  p.putUChar("dimsec", s.dimTimeoutSec);
  p.putString("wall", s.wallpaperPath);
  p.putString("storeurl", s.storeUrl);
  p.putUChar("m3style", s.m3Style);
  p.putBool("m3wall", s.wallDynamicColor);
  p.putBool("hudss", s.hudScreensaver);
  p.putUChar("lang", s.lang);
  p.putBool("langset", s.langChosen);
  p.end();
}

void CardSystem::applyBrightness() {
  uint8_t b = s.torch ? 255 : (_dimmed ? (uint8_t)(s.brightness > 28 ? 20 : 12) : s.brightness);
  M5Cardputer.Display.setBrightness(b);
}

void CardSystem::setBrightness(uint8_t v) {
  s.brightness = v;
  _dimmed = false;
  _power = ScreenPower::Active;
  _dimStartMs = 0;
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

void CardSystem::setDnd(bool v) {
  s.dnd = v;
  save();
}

void CardSystem::applyPowerProfile() {
  uint32_t mhz = (s.powerProfile == 0) ? 80 : ((s.powerProfile == 1) ? 160 : 240);
  setCpuFrequencyMhz(mhz);
}

void CardSystem::setPowerProfile(uint8_t prof) {
  s.powerProfile = (prof > 2) ? 2 : prof;
  applyPowerProfile();
  save();
}

void CardSystem::applyTimezone() {
  static const char* const TZ_STRS[6] = {
    "UTC0",
    "CET-1CEST,M3.5.0,M10.5.0/3",
    "GMT0BST,M3.5.0/1,M10.5.0",
    "EST5EDT,M3.2.0,M11.1.0",
    "PST8PDT,M3.2.0,M11.1.0",
    "JST-9"
  };
  setenv("TZ", TZ_STRS[s.tzIndex % 6], 1);
  tzset();
}

void CardSystem::setTzIndex(uint8_t idx) {
  s.tzIndex = idx % 6;
  applyTimezone();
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
  WIFI_MGR.autoReconnect = on;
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
    rebuildTheme();
    save();
    return;
  }
  if (!CardLogic::isValidWallpaperPath(path.c_str())) return;
  s.wallpaperPath = path;
  rebuildTheme();
  save();
}

void CardSystem::notifyActivity() {
  _lastActivityMs = millis();
  if (_power != ScreenPower::Active) {
    wakeScreen();
  }
}

bool CardSystem::wakeScreen() {
  bool wasAsleep = (_power != ScreenPower::Active);
  _lastActivityMs = millis();
  _dimStartMs = 0;
  _dimmed = false;
  if (_power == ScreenPower::ScreenOff) {
    M5Cardputer.Display.wakeup();
  }
  _power = ScreenPower::Active;
  applyBrightness();
  return wasAsleep;
}

void CardSystem::enterStandby() {
  _power = ScreenPower::ScreenOff;
  _dimmed = true;
  M5Cardputer.Display.setBrightness(0);
  M5Cardputer.Display.sleep();
}

void CardSystem::updateDim() {
  if (s.torch) {
    if (_power != ScreenPower::Active) wakeScreen();
    return;
  }
  uint32_t nowMs = millis();
  if (_power == ScreenPower::ScreenOff) return;
  if (_power == ScreenPower::DimHud) {
    // 5 secondes apres activation du Dim, extinction complete de l'ecran
    if (nowMs - _dimStartMs >= 5000u) {
      enterStandby();
    }
    return;
  }
  if (CardLogic::shouldDimScreen(s.torch, s.dimTimeoutSec, nowMs, _lastActivityMs)) {
    _power = ScreenPower::DimHud;
    _dimmed = true;
    _dimStartMs = nowMs;
    applyBrightness();
  }
}

void CardSystem::setWifi(bool on) {
  WIFI_MGR.setEnabled(on);
  _bootWifiState = on ? 1 : 2;
}

void CardSystem::setBt(bool on) {
  s.btOn = on;
  save();
}

void CardSystem::startBootWifi() {
  WIFI_MGR.begin();
}

void CardSystem::tickBootWifi() {
  WIFI_MGR.tick();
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
    toast(L3("Minuteur termine !", "Timer finished!", "Timer finito!"), 4000);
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
    toast(timers.pomoWork ? L3("Pause finie, au travail !", "Break over, back to work!", "Pausa finita, al lavoro!") : L3("Session finie, pause !", "Session done, take a break!", "Sessione finita, pausa!"), 4000);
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
        toast(L3("ALARME !", "ALARM!", "ALLARME!"), 4000);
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
  static const char* joursFr[] = {"Dim", "Lun", "Mar", "Mer", "Jeu", "Ven", "Sam"};
  static const char* joursEn[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char* joursIt[] = {"Dom", "Lun", "Mar", "Mer", "Gio", "Ven", "Sab"};
  const char** jours = (g_osLang == Lang::EN) ? joursEn : ((g_osLang == Lang::IT) ? joursIt : joursFr);
  if (!getLocalTime(&tmv, 0)) return "----/--/--";
  char buf[24];
  snprintf(buf, sizeof(buf), "%s %02d/%02d/%04d", jours[tmv.tm_wday ? tmv.tm_wday : 0],
           tmv.tm_mday, tmv.tm_mon + 1, tmv.tm_year + 1900);
  return String(buf);
}

bool CardSystem::syncNtp(uint32_t timeoutMs) {
  if (!s.wifiOn) setWifi(true);
  if (WiFi.status() != WL_CONNECTED) return false;
  configTime(0, 0, "pool.ntp.org", "time.google.com", "fr.pool.ntp.org");
  applyTimezone();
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
  // Veille logicielle reveillable par n importe quelle touche ou G0
  enterStandby();
}

String CardSystem::sysInfoLine() {
  char buf[64];
  snprintf(buf, sizeof(buf), "%s @%dMHz", ESP.getChipModel(), (int)ESP.getCpuFreqMHz());
  return String(buf);
}
