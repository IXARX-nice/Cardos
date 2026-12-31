#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include "core/system.h"

// Horloge grand format + chronometre + minuteur + Pomodoro + alarme HHMM.
class ClockApp : public AppBase {
public:
  const char* title() const override { return "Horloge"; }
  bool wantsEsc() const override { return !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      bool done = _prompt.update(in);
      draw();
      if (done) { if (!_prompt.cancelled) applyAlarmInput(); }
      else _prompt.draw();
      return;
    }
    if (in.pTab) { _mode = (_mode + 1) % 4; AudioFX::tabSwitch(); }
    else if (in.pShiftTab) { _mode = (_mode + 3) % 4; AudioFX::tabSwitch(); }
    switch (_mode) {
      case 0: updateClock(in); break;
      case 1: updateChrono(in); break;
      case 2: updateTimer(in); break;
      case 3: updatePomo(in); break;
    }
    checkAlarm();
    draw();
  }

private:
  int _mode = 0; // 0 horloge 1 chrono 2 minuteur 3 pomodoro
  TextPrompt _prompt;
  int _alarmH = -1, _alarmM = -1, _alarmFiredMin = -1;
  // chrono
  bool _swRun = false;
  uint32_t _swStart = 0, _swElapsed = 0;
  // minuteur
  int _timerSetMin = 5;
  int32_t _timerEndMs = -1; // millis() fin (sur 32 bits, ok par wrap)
  bool _timerRun = false, _timerDone = false;
  uint32_t _lastBeep = 0;
  // pomodoro
  bool _pomoWork = true;
  int _pomoCycles = 0;
  int32_t _pomoEnd = -1;
  bool _pomoRun = false;

  void applyAlarmInput() {
    String v = _prompt.value;
    v.replace(":", "");
    if (v.length() >= 3) {
      // formats Hmm / HHMM
      int h, m;
      if (v.length() == 3) { h = (v[0] - '0'); m = (v[1] - '0') * 10 + (v[2] - '0'); }
      else { h = (v[0] - '0') * 10 + (v[1] - '0'); m = (v[2] - '0') * 10 + (v[3] - '0'); }
      if (h >= 0 && h < 24 && m >= 0 && m < 60) {
        _alarmH = h; _alarmM = m;
        toast("Alarme " + String(h) + "h" + (m < 10 ? "0" : "") + String(m));
        AudioFX::ok();
        return;
      }
    }
    toast("Format HHMM attendu");
    AudioFX::err();
  }

  void checkAlarm() {
    if (_alarmH < 0 || !SYS.clockValid()) return;
    struct tm tmv;
    if (!getLocalTime(&tmv, 0)) return;
    int curMin = tmv.tm_hour * 60 + tmv.tm_min;
    if (tmv.tm_hour == _alarmH && tmv.tm_min == _alarmM && _alarmFiredMin != curMin) {
      _alarmFiredMin = curMin;
      AudioFX::notify();
      toast("ALARME !", 4000);
    }
    // Repete les bips tant que l'alarme vient de sonner (dans la minute)
    if (_alarmFiredMin == curMin && millis() - _lastBeep > 1200) {
      _lastBeep = millis();
      AudioFX::lowBattery();
    }
  }

  void updateClock(const InputState& in) {
    if (in.pressed('e')) _prompt.open("Alarme (HHMM)", "0730", false, 5);
  }
  void updateChrono(const InputState& in) {
    if (in.pEnter) {
      if (_swRun) { _swElapsed += millis() - _swStart; _swRun = false; }
      else { _swStart = millis(); _swRun = true; }
      AudioFX::click();
    }
    if (in.pDel) { _swRun = false; _swElapsed = 0; AudioFX::back(); }
  }
  void updateTimer(const InputState& in) {
    if (in.pLeft) _timerSetMin = max(1, _timerSetMin - (in.shift ? 10 : 1));
    if (in.pRight) _timerSetMin = min(999, _timerSetMin + (in.shift ? 10 : 1));
    if (in.pEnter) {
      if (_timerDone) { _timerDone = false; _timerRun = false; }
      else if (_timerRun) { _timerRun = false; _timerEndMs = -1; }
      else { _timerRun = true; _timerEndMs = (int32_t)(millis() + (uint32_t)_timerSetMin * 60000UL); }
      AudioFX::click();
    }
    if (_timerRun && (int32_t)(millis() - (uint32_t)_timerEndMs) >= 0) {
      _timerRun = false; _timerDone = true; _lastBeep = 0;
      AudioFX::notify();
      toast("Minuteur termine !", 4000);
    }
    if (_timerDone && millis() - _lastBeep > 1000) { _lastBeep = millis(); AudioFX::lowBattery(); }
  }
  void updatePomo(const InputState& in) {
    if (in.pEnter) {
      if (!_pomoRun) {
        int mins = _pomoWork ? 25 : 5;
        _pomoRun = true;
        _pomoEnd = (int32_t)(millis() + (uint32_t)mins * 60000UL);
      } else { _pomoRun = false; _pomoEnd = -1; }
      AudioFX::click();
    }
    if (in.pDel) { _pomoRun = false; _pomoWork = true; _pomoCycles = 0; _pomoEnd = -1; }
    if (_pomoRun && (int32_t)(millis() - (uint32_t)_pomoEnd) >= 0) {
      _pomoRun = false; _pomoEnd = -1;
      if (_pomoWork) _pomoCycles++;
      _pomoWork = !_pomoWork;
      AudioFX::notify();
      toast(_pomoWork ? "Pause terminee, au travail !" : "Session terminee, pause !", 4000);
    }
  }

  static String fmtDur(uint32_t ms) {
    uint32_t s = ms / 1000;
    char buf[16];
    snprintf(buf, sizeof(buf), "%02u:%02u:%02u", s / 3600, (s / 60) % 60, s % 60);
    return buf;
  }
  static String fmtDurShort(int32_t endMs) {
    int32_t rem = endMs - (int32_t)millis();
    if (rem < 0) rem = 0;
    uint32_t s = rem / 1000;
    char buf[16];
    snprintf(buf, sizeof(buf), "%02u:%02u", s / 60, s % 60);
    return buf;
  }

  void drawBigTime(const String& txt, const String& sub) {
    const Theme& t = th();
    CANVAS->setTextFont(&fonts::Font4);
    CANVAS->setTextSize(3);
    CANVAS->setTextColor(t.text);
    CANVAS->setTextDatum(middle_center);
    CANVAS->drawString(txt, scrW() / 2, CONTENT_Y + 42);
    CANVAS->setTextSize(1);
    CANVAS->setTextFont(&fonts::FreeSans9pt7b);
    CANVAS->setTextColor(t.accent);
    CANVAS->drawString(sub, scrW() / 2, CONTENT_Y + 78);
    CANVAS->setTextDatum(top_left);
  }

  void drawTabs() {
    static const char* names[4] = {"Horloge", "Chrono", "Minuteur", "Pomo"};
    drawTabBar(names, 4, _mode, scrH() - 19);
  }

  void draw() {
    const Theme& t = th();
    if (_mode == 0) {
      struct tm tmv;
      String big = "--:--";
      String sub = SYS.dateStr();
      if (getLocalTime(&tmv, 0)) {
        char buf[8];
        strftime(buf, sizeof(buf), "%H:%M", &tmv);
        big = buf;
        char s2[40];
        snprintf(s2, sizeof(s2), "%s   :%02d", SYS.dateStr().c_str(), tmv.tm_sec);
        sub = s2;
      }
      // Anneau de progression des secondes
      if (getLocalTime(&tmv, 0)) {
        CANVAS->fillArc(scrW() / 2, CONTENT_Y + 42, 46, 50, -90.f, -90.f + tmv.tm_sec * 6.f, t.primary);
      }
      drawBigTime(big, sub);
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString(_alarmH >= 0 ? ("Alarme: " + String(_alarmH) + "h" + (_alarmM < 10 ? "0" : "") + String(_alarmM) + "  (e=modifier)")
                                     : "Aucune alarme — touche e",
                         scrW() / 2, CONTENT_Y + 96);
      CANVAS->setTextDatum(top_left);
    } else if (_mode == 1) {
      uint32_t el = _swElapsed + (_swRun ? millis() - _swStart : 0);
      drawBigTime(fmtDur(el), _swRun ? "En cours... Entree=Pause Del=Reset" : "Entree=Demarrer");
    } else if (_mode == 2) {
      if (_timerRun) drawBigTime(fmtDurShort(_timerEndMs), "Minuteur en cours — Entree=Arret");
      else if (_timerDone) drawBigTime("00:00", "Termine ! Entree=OK");
      else {
        char buf[40];
        snprintf(buf, sizeof(buf), "%d min", _timerSetMin);
        drawBigTime(String(_timerSetMin) + ":00", buf);
        CANVAS->setTextFont(&fonts::Font2);
        CANVAS->setTextColor(t.sub);
        CANVAS->setTextDatum(middle_center);
        CANVAS->drawString("Gauche/Droite = duree (Shift=x10)", scrW() / 2, CONTENT_Y + 96);
        CANVAS->setTextDatum(top_left);
      }
    } else {
      bool work = _pomoWork;
      if (_pomoRun) drawBigTime(fmtDurShort(_pomoEnd), work ? "Concentration" : "Pause");
      else drawBigTime(work ? "25:00" : "05:00", work ? "Pret a travailler" : "Pret pour la pause");
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(work ? t.ok : t.accent);
      CANVAS->setTextDatum(middle_center);
      char buf[40];
      snprintf(buf, sizeof(buf), "Cycles completes: %d", _pomoCycles);
      CANVAS->drawString(buf, scrW() / 2, CONTENT_Y + 96);
      CANVAS->setTextDatum(top_left);
    }
    drawTabs();
  }
};

AppBase* createClockApp() { return new ClockApp(); }
