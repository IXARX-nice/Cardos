#pragma once
#include <Arduino.h>
#include <M5Cardputer.h>
#include "core/theme.h"

// Etat global du systeme : reglages persistes (NVS), batterie, horloge, captures.
struct Settings {
  uint8_t theme = 0;
  uint8_t brightness = 200;
  uint8_t volume = 170;
  bool silent = false;
  bool wifiOn = false;
  bool btOn = false;
  bool kbdLock = false;
  bool torch = false;
  int8_t ebookFont = 1; // 0=petit 1=moyen 2=grand
};

class CardSystem {
public:
  Settings s;
  void begin();
  void load();
  void save();
  const Theme& theme() const { return THEMES[s.theme % THEME_COUNT]; }

  void applyBrightness();
  void setBrightness(uint8_t v);
  void setVolume(uint8_t v);
  void setSilent(bool v);

  // Radio
  void setWifi(bool on);
  void setBt(bool on);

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
};

extern CardSystem SYS;
