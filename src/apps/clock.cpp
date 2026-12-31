#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include "core/system.h"
#include "core/logic.h"

// Horloge + chronometre + minuteur/Pomodoro/alarme en arriere-plan (via SYS.timers).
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
    draw();
  }

private:
  int _mode = 0; // 0 horloge 1 chrono 2 minuteur 3 pomodoro
  TextPrompt _prompt;
  // chrono local
  bool _swRun = false;
  uint32_t _swStart = 0, _swElapsed = 0;

  void applyAlarmInput() {
    String v = _prompt.value;
    v.replace(":", "");
    if (v.length() >= 3) {
      int h, m;
      if (v.length() == 3) { h = (v[0] - '0'); m = (v[1] - '0') * 10 + (v[2] - '0'); }
      else { h = (v[0] - '0') * 10 + (v[1] - '0'); m = (v[2] - '0') * 10 + (v[3] - '0'); }
      if (h >= 0 && h < 24 && m >= 0 && m < 60) {
        SYS.timers.alarmH = (int8_t)h;
        SYS.timers.alarmM = (int8_t)m;
        SYS.timers.alarmFiredMin = -1;
        toast("Alarme " + String(h) + "h" + (m < 10 ? "0" : "") + String(m));
        AudioFX::ok();
        return;
      }
    }
    toast("Format HHMM attendu");
    AudioFX::err();
  }

  void updateClock(const InputState& in) {
    if (in.pressed('e')) _prompt.open("Alarme (HHMM)", "0730", false, 5);
    if ((in.pDel || in.pBackspace) && SYS.timers.alarmH >= 0) {
      SYS.timers.alarmH = -1;
      SYS.timers.alarmM = -1;
      SYS.timers.alarmFiredMin = -1;
      toast("Alarme retiree");
      AudioFX::back();
    }
  }

  void updateChrono(const InputState& in) {
    if (in.pEnter || in.pSpace) {
      if (_swRun) { _swElapsed += millis() - _swStart; _swRun = false; }
      else { _swStart = millis(); _swRun = true; }
      AudioFX::click();
    }
    if (in.pDel || in.pBackspace) { _swRun = false; _swElapsed = 0; AudioFX::back(); }
  }

  void updateTimer(const InputState& in) {
    auto& tm = SYS.timers;
    if (in.pLeft) tm.timerSetMin = (int16_t)max(1, (int)tm.timerSetMin - (in.shift ? 10 : 1));
    if (in.pRight) tm.timerSetMin = (int16_t)min(999, (int)tm.timerSetMin + (in.shift ? 10 : 1));
    if (in.pEnter || in.pSpace) {
      if (tm.timerDone) { tm.timerDone = false; tm.timerRun = false; }
      else if (tm.timerRun) { tm.timerRun = false; tm.timerEndMs = -1; toast("Minuteur arrete", 1000); }
      else {
        tm.timerRun = true;
        tm.timerDone = false;
        tm.timerEndMs = (int32_t)(millis() + (uint32_t)tm.timerSetMin * 60000UL);
        toast("Minuteur actif en arriere-plan", 1400);
      }
      AudioFX::click();
    }
    if (in.pDel || in.pBackspace) {
      tm.timerRun = false; tm.timerDone = false; tm.timerEndMs = -1;
      AudioFX::back();
    }
  }

  void updatePomo(const InputState& in) {
    auto& tm = SYS.timers;
    if (in.pEnter || in.pSpace) {
      if (!tm.pomoRun) {
        int mins = tm.pomoWork ? 25 : 5;
        tm.pomoRun = true;
        tm.pomoEndMs = (int32_t)(millis() + (uint32_t)mins * 60000UL);
        toast("Pomodoro actif en arriere-plan", 1400);
      } else {
        tm.pomoRun = false;
        tm.pomoEndMs = -1;
      }
      AudioFX::click();
    }
    if (in.pDel || in.pBackspace) {
      tm.pomoRun = false; tm.pomoWork = true; tm.pomoCycles = 0; tm.pomoEndMs = -1;
      AudioFX::back();
    }
  }

  void drawBigTime(const char* txt, const char* sub, uint32_t subCol) {
    const Theme& t = th();
    // Taille adaptee dynamiquement pour ne JAMAIS deborder de 240 px
    size_t len = strlen(txt);
    CANVAS->setFont(&fonts::Font4);
    CANVAS->setTextSize(len <= 5 ? 2 : 1);
    if (len > 5) {
      // Pour "HH:MM:SS" (8 car.), Font4 en taille 2 depasserait ; teste largeur exacte
      CANVAS->setTextSize(2);
      if (CANVAS->textWidth(txt) > scrW() - 20) CANVAS->setTextSize(1);
    }
    CANVAS->setTextColor(t.text);
    CANVAS->setTextDatum(middle_center);
    CANVAS->drawString(txt, scrW() / 2, CONTENT_Y + 38);
    CANVAS->setTextSize(1);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(subCol);
    CANVAS->drawString(sub, scrW() / 2, CONTENT_Y + 70);
    CANVAS->setTextDatum(top_left);
  }

  void drawTabs() {
    static const char* names[4] = {"Horloge", "Chrono", "Minuteur", "Pomo"};
    drawTabBar(names, 4, _mode, scrH() - 18);
  }

  void draw() {
    const Theme& t = th();
    auto& tm = SYS.timers;
    char big[20], sub[48];

    if (_mode == 0) {
      struct tm tmv;
      bool valid = getLocalTime(&tmv, 0) && tmv.tm_year >= 120;
      if (valid) {
        snprintf(big, sizeof(big), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
        snprintf(sub, sizeof(sub), "%s   :%02d", SYS.dateStr().c_str(), tmv.tm_sec);
        CANVAS->fillArc(scrW() / 2, CONTENT_Y + 38, 42, 46, -90.f, -90.f + tmv.tm_sec * 6.f, t.primary);
      } else {
        snprintf(big, sizeof(big), "--:--");
        snprintf(sub, sizeof(sub), "Heure non synchronisee");
      }
      drawBigTime(big, sub, t.primary);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->setTextDatum(middle_center);
      if (tm.alarmH >= 0) {
        snprintf(sub, sizeof(sub), "Alarme %02dh%02d (e:modif  DEL:suppr)", tm.alarmH, tm.alarmM);
      } else {
        snprintf(sub, sizeof(sub), "Aucune alarme — touche e");
      }
      CANVAS->drawString(sub, scrW() / 2, CONTENT_Y + 86);
      CANVAS->setTextDatum(top_left);
    } else if (_mode == 1) {
      uint32_t el = _swElapsed + (_swRun ? millis() - _swStart : 0);
      CardLogic::formatDurationHms(el, big, sizeof(big));
      // Ajoute les dixiemes proprement en dessous
      snprintf(sub, sizeof(sub), "%s   .%u s", _swRun ? "ENT:Pause  DEL:Reset" : "ENT:Start  DEL:Reset",
               (unsigned)((el / 100) % 10));
      drawBigTime(big, sub, _swRun ? t.ok : t.sub);
    } else if (_mode == 2) {
      if (tm.timerRun) {
        CardLogic::formatDurationMs(CardLogic::timerRemainingMs(tm.timerEndMs, millis()), big, sizeof(big));
        drawBigTime(big, "Tourne en arriere-plan  ENT:Stop", t.primary);
      } else if (tm.timerDone) {
        drawBigTime("00:00", "Termine ! ENT:OK", t.danger);
      } else {
        snprintf(big, sizeof(big), "%02d:00", tm.timerSetMin);
        snprintf(sub, sizeof(sub), "%d min  (< > duree, Shift x10)", tm.timerSetMin);
        drawBigTime(big, sub, t.sub);
      }
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString("ENT:Demarrer  DEL:Reset", scrW() / 2, CONTENT_Y + 86);
      CANVAS->setTextDatum(top_left);
    } else {
      bool work = tm.pomoWork;
      if (tm.pomoRun) {
        CardLogic::formatDurationMs(CardLogic::timerRemainingMs(tm.pomoEndMs, millis()), big, sizeof(big));
        drawBigTime(big, work ? "Concentration (arriere-plan)" : "Pause (arriere-plan)",
                    work ? t.ok : t.primary);
      } else {
        drawBigTime(work ? "25:00" : "05:00",
                    work ? "Pret a travailler" : "Pret pour la pause", t.sub);
      }
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(work ? t.ok : t.primary);
      CANVAS->setTextDatum(middle_center);
      snprintf(sub, sizeof(sub), "Cycles: %u   ENT:Go/Stop  DEL:Reset", (unsigned)tm.pomoCycles);
      CANVAS->drawString(sub, scrW() / 2, CONTENT_Y + 86);
      CANVAS->setTextDatum(top_left);
    }
    drawTabs();
  }
};

AppBase* createClockApp() { return new ClockApp(); }
