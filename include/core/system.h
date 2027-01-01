#pragma once
#include <Arduino.h>
#include <M5Cardputer.h>
#include "core/theme.h"
#include "core/i18n.h"

// Etat d'alimentation de l'ecran : Actif -> Dim HUD -> Ecran eteint (5 s apres Dim)
enum class ScreenPower : uint8_t {
  Active = 0,
  DimHud = 1,
  ScreenOff = 2
};

// Etat global du systeme : reglages persistes (NVS), langue, batterie, horloge,
// minuteurs en arriere-plan, auto-dim -> extinction 5 s, veille reveillable.
struct Settings {
  uint8_t theme = 0;
  uint8_t brightness = 200;
  uint8_t volume = 170;
  bool silent = false;
  bool dnd = false;
  uint8_t powerProfile = 2;     // 0=Eco 80MHz, 1=Norm 160MHz, 2=Perf 240MHz
  uint8_t tzIndex = 1;          // 0=UTC, 1=CET/CEST, 2=UK, 3=US-E, 4=US-P, 5=JP
  bool wifiOn = false;
  bool wifiAutoBoot = false;
  bool btOn = false;
  bool kbdLock = false;
  bool torch = false;
  int8_t ebookFont = 1;
  uint8_t dimTimeoutSec = 20;   // 0=OFF, 10, 15, 20, 25, 30
  String wallpaperPath = "";
  String storeUrl = "";
  uint8_t m3Style = 0;
  bool wallDynamicColor = true;
  bool hudScreensaver = true;
  uint8_t lang = 0;             // 0=FR, 1=EN, 2=IT
  bool langChosen = false;      // false -> affiche selecteur langue au 1er boot
};

struct BackgroundTimers {
  int8_t alarmH = -1;
  int8_t alarmM = -1;
  int16_t alarmFiredMin = -1;
  uint32_t alarmLastBeep = 0;
  int16_t timerSetMin = 5;
  int32_t timerEndMs = -1;
  bool timerRun = false;
  bool timerDone = false;
  uint32_t timerLastBeep = 0;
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

  void setLang(Lang l, bool persist = true);
  Lang lang() const { return (Lang)(s.lang % (uint8_t)Lang::COUNT); }

  void applyBrightness();
  void setBrightness(uint8_t v);
  void setVolume(uint8_t v);
  void setSilent(bool v);
  void setDnd(bool v);
  void setPowerProfile(uint8_t prof);
  void applyPowerProfile();
  void setTzIndex(uint8_t idx);
  void applyTimezone();
  void setDimTimeout(uint8_t sec);
  void setWifiAutoBoot(bool on);
  void setWallpaper(const String& path);
  void setStoreUrl(const String& url);
  String activeStoreUrl() const;

  // Cycle Active -> DimHud -> (5 s) -> ScreenOff ; reveil par toute touche ou G0
  void notifyActivity();
  bool wakeScreen(); // retourne true si l'ecran etait en DimHud ou ScreenOff
  void enterStandby();
  ScreenPower powerState() const { return _power; }
  bool isDimmed() const { return _power == ScreenPower::DimHud; }
  bool isSleeping() const { return _power == ScreenPower::ScreenOff; }
  void updateDim();

  // Radio
  void setWifi(bool on);
  void setBt(bool on);
  void startBootWifi();
  void tickBootWifi();

  // Minuteurs / Alarme / Pomodoro en arriere-plan
  void tickTimers();
  bool hasActiveTimer() const;
  bool timerBadgeStr(char* out, size_t cap) const;

  // Batterie
  int batteryLevel();
  int batteryVoltageMv();
  bool charging();

  // Horloge
  String timeStr();
  String dateStr();
  time_t now();
  bool clockValid();
  bool syncNtp(uint32_t timeoutMs = 8000);
  bool setClock(int hour, int min, int sec = 0);

  // Divers
  bool screenshot(M5Canvas& canvas);
  void reboot();
  void deepSleep(); // alias vers enterStandby() (reveil universel)
  String sysInfoLine();

private:
  int32_t _batCache = -1;
  int32_t _batVoltCache = -1;
  uint32_t _batCacheMs = 0;
  bool _batChargingCache = false;
  uint32_t _lastActivityMs = 0;
  uint32_t _dimStartMs = 0;
  bool _dimmed = false;
  ScreenPower _power = ScreenPower::Active;
  Theme _activeTheme = {};
  uint32_t _seedColor = 0x4A90E2;
  uint8_t _bootWifiState = 0;
  uint32_t _bootWifiStartMs = 0;
};

extern CardSystem SYS;
