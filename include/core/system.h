#pragma once
#include <Arduino.h>
#include <M5Cardputer.h>
#include "core/theme.h"

// Etat global du systeme : reglages persistes (NVS), batterie, horloge,
// minuteurs en arriere-plan, auto-dim ecran, Wi-Fi boot et captures.
struct Settings {
  uint8_t theme = 0;
  uint8_t brightness = 200;
  uint8_t volume = 170;
  bool silent = false;
  bool wifiOn = false;
  bool wifiAutoBoot = false;
  bool btOn = false;
  bool kbdLock = false;
  bool torch = false;
  int8_t ebookFont = 1;       // 0=petit 1=moyen 2=grand
  uint8_t dimTimeoutSec = 20; // 0=OFF, 10, 15, 20, 25, 30
  String wallpaperPath = "";  // ex. "/cardos/wallpapers/fond.bmp"
  String storeUrl = "";       // vide = STORE_DEFAULT_URL
  uint8_t m3Style = 0;        // 0..4 (TonalSpot, Vibrant, Expressive, Mono, FruitSalad)
  bool wallDynamicColor = true; // extrait la seed Material You du fond d'ecran BMP
  bool hudScreensaver = true;   // horloge HUD type NucleoOS quand dim actif
};

// Etat persistant des minuteurs / Pomodoro / Alarme (tournent en arriere-plan)
struct BackgroundTimers {
  // Alarme HH:MM
  int8_t alarmH = -1;
  int8_t alarmM = -1;
  int16_t alarmFiredMin = -1;
  uint32_t alarmLastBeep = 0;
  // Minuteur
  int16_t timerSetMin = 5;
  int32_t timerEndMs = -1;
  bool timerRun = false;
  bool timerDone = false;
  uint32_t timerLastBeep = 0;
  // Pomodoro
  bool pomoWork = true;
  uint16_t pomoCycles = 0;
  int32_t pomoEndMs = -1;
  bool pomoRun = false;
};

class CardSystem {
public:
  Settings s;
  BackgroundTimers timers;

  void begin();
  void load();
  void save();
  const Theme& theme() const { return _activeTheme; }
  void rebuildTheme();
  void setM3Style(uint8_t st);
  void setWallDynamicColor(bool on);
  void setHudScreensaver(bool on);
  uint32_t currentSeed() const { return _seedColor; }

  void applyBrightness();
  void setBrightness(uint8_t v);
  void setVolume(uint8_t v);
  void setSilent(bool v);
  void setDimTimeout(uint8_t sec);
  void setWifiAutoBoot(bool on);
  void setWallpaper(const String& path);
  void setStoreUrl(const String& url);
  String activeStoreUrl() const;

  // Auto-dim (economie d'ecran entre 10 et 30 s, desactivable)
  void notifyActivity();
  bool isDimmed() const { return _dimmed; }
  void updateDim();

  // Radio
  void setWifi(bool on);
  void setBt(bool on);
  void startBootWifi();
  void tickBootWifi();

  // Minuteurs / Alarme / Pomodoro en arriere-plan (appele chaque frame)
  void tickTimers();
  bool hasActiveTimer() const;
  bool timerBadgeStr(char* out, size_t cap) const;

  // Batterie (ADC G10 via M5.Power)
  int batteryLevel();          // 0..100, -1 si inconnu
  int batteryVoltageMv();
  bool charging();

  // Horloge (RTC interne ESP32-S3 + NTP)
  String timeStr();            // "HH:MM"
  String dateStr();            // "jj/mm/aaaa"
  time_t now();
  bool clockValid();
  bool syncNtp(uint32_t timeoutMs = 8000);
  bool setClock(int hour, int min, int sec = 0);

  // Divers
  bool screenshot(M5Canvas& canvas); // BMP 24bpp sur SD /screenshots
  void reboot();
  void deepSleep();
  String sysInfoLine();

private:
  int32_t _batCache = -1;
  int32_t _batVoltCache = -1;
  uint32_t _batCacheMs = 0;
  bool _batChargingCache = false;
  uint32_t _lastActivityMs = 0;
  bool _dimmed = false;
  Theme _activeTheme = {};
  uint32_t _seedColor = 0x4A90E2;
  // Machine a etats Wi-Fi boot (non-bloquante)
  uint8_t _bootWifiState = 0; // 0=idle, 1=connecting, 2=done
  uint32_t _bootWifiStartMs = 0;
};

extern CardSystem SYS;
