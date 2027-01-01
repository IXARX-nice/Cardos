#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/logic2.h"
#include "core/audio.h"
#include "core/system.h"
#include "core/wifi_mgr.h"
#include <M5Cardputer.h>
#include <WiFi.h>
#include <stdio.h>

// Outils quotidiens : Generateur QR Code (texte/URL/Wi-Fi) + Code Morse TX
class ToolkitApp : public AppBase {
public:
  const char* title() const override { return L3("QR & Morse", "QR & Morse", "QR & Morse"); }
  bool wantsEsc() const override { return !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    _tab = 0;
    _qrText = "https://github.com/IXARX-nice/Cardos";
    rebuildQr();
    _morseText = "SOS";
    updateMorse();
    _playing = false;
  }

  void onExit() override { _playing = false; }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      if (_prompt.update(in) && !_prompt.cancelled) {
        String v = _prompt.value; v.trim();
        if (_tab == 0 && v.length() > 0) { _qrText = v.substring(0, 52); rebuildQr(); }
        else if (_tab == 1 && v.length() > 0) { _morseText = v.substring(0, 24); updateMorse(); }
      }
      draw();
      _prompt.draw();
      return;
    }

    if (in.pTab || in.pShiftTab) {
      _tab = (_tab + 1) % 2;
      _playing = false;
      AudioFX::tabSwitch();
    }

    if (_tab == 0) {
      if (in.pEnter || in.pressed('e')) {
        _prompt.open(L3("Texte/URL QR (max 52)", "QR Text/URL (max 52)", "Testo/URL QR (max 52)"), _qrText, false, 52);
      }
      if (in.pressed('w')) {
        if (WIFI_MGR.isConnected()) {
          _qrText = "WIFI:T:WPA;S:" + WiFi.SSID() + ";;";
          if (_qrText.length() > 52) _qrText = _qrText.substring(0, 52);
          rebuildQr();
          toast(L3("QR Wi-Fi genere", "Wi-Fi QR generated", "QR Wi-Fi creato"));
        } else {
          toast(L3("Wi-Fi non connecte", "Wi-Fi disconnected", "Wi-Fi disconnesso"));
        }
      }
    } else {
      if (in.pressed('e')) {
        _prompt.open(L3("Texte Morse", "Morse text", "Testo Morse"), _morseText, false, 24);
      }
      if (in.pEnter && !_playing) {
        _playing = true; _mIdx = 0; _mStepEnd = 0; _flash = false;
      }
      if (_playing) tickMorse();
    }
    draw();
  }

private:
  int _tab = 0;
  TextPrompt _prompt;
  String _qrText;
  CardLogic2::QrMatrix _qr;
  bool _qrOk = false;

  String _morseText;
  char _morseBuf[128];
  bool _playing = false;
  int _mIdx = 0;
  uint32_t _mStepEnd = 0;
  bool _flash = false;

  void rebuildQr() { _qrOk = CardLogic2::encodeQr(_qrText.c_str(), _qr); }
  void updateMorse() { CardLogic2::textToMorse(_morseText.c_str(), _morseBuf, sizeof(_morseBuf)); }

  void tickMorse() {
    uint32_t now = millis();
    if (now < _mStepEnd) return;
    if (_flash) { _flash = false; _mStepEnd = now + 90; return; }
    if (_morseBuf[_mIdx] == '\0') { _playing = false; return; }
    char c = _morseBuf[_mIdx++];
    if (c == '.') {
      _flash = true; _mStepEnd = now + 110;
      if (!SYS.s.silent && !SYS.s.dnd) M5Cardputer.Speaker.tone(880, 95);
    } else if (c == '-') {
      _flash = true; _mStepEnd = now + 300;
      if (!SYS.s.silent && !SYS.s.dnd) M5Cardputer.Speaker.tone(880, 280);
    } else if (c == ' ') {
      _mStepEnd = now + 220;
    } else if (c == '/') {
      _mStepEnd = now + 450;
    }
  }

  void draw() {
    const Theme& t = th();
    const char* TABS[2] = {"QR Code", "Morse"};
    drawTabBar(TABS, 2, _tab);
    int y0 = CONTENT_Y + 21;

    if (_tab == 0) {
      if (_qrOk) {
        int scale = (_qr.size <= 21) ? 3 : 2;
        int qpx = _qr.size * scale;
        int qx = 12, qy = y0 + (78 - qpx) / 2;
        CANVAS->fillRect(qx - 3, qy - 3, qpx + 6, qpx + 6, 0xFFFFFF);
        for (int y = 0; y < _qr.size; y++) {
          for (int x = 0; x < _qr.size; x++) {
            if (_qr.get(x, y)) CANVAS->fillRect(qx + x * scale, qy + y * scale, scale, scale, 0x000000);
          }
        }
        CANVAS->setFont(&fonts::Font0);
        CANVAS->setTextColor(t.primary);
        CANVAS->drawString(L3("QR Pret", "QR Ready", "QR Pronto"), qx + qpx + 12, y0 + 12);
        CANVAS->setTextColor(t.sub);
        char tb[24];
        truncateText(_qrText.c_str(), scrW() - (qx + qpx + 18), tb, sizeof(tb));
        CANVAS->drawString(tb, qx + qpx + 12, y0 + 28);
      } else {
        CANVAS->setFont(&fonts::Font2);
        CANVAS->setTextColor(t.danger);
        CANVAS->drawString(L3("Texte trop long", "Text too long", "Testo troppo lungo"), 16, y0 + 24);
      }
      drawFooterBar(L3("ENT/e:Texte  w:Wi-Fi  Tab:Morse", "ENT/e:Text  w:Wi-Fi  Tab:Morse", "ENT/e:Testo  w:Wi-Fi  Tab:Morse"));
    } else {
      cardOutlined(10, y0 + 4, scrW() - 20, 66, _flash ? t.primary : t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(_flash ? contrastOn(t.primary) : t.text);
      CANVAS->drawString(_morseText.c_str(), scrW() / 2, y0 + 22);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(_flash ? contrastOn(t.primary) : t.primary);
      char mb[38];
      truncateText(_morseBuf, scrW() - 36, mb, sizeof(mb));
      CANVAS->drawString(mb, scrW() / 2, y0 + 44);
      CANVAS->setTextDatum(top_left);
      drawFooterBar(L3("ENT:Jouer  e:Texte  Tab:QR", "ENT:Play  e:Text  Tab:QR", "ENT:Suona  e:Testo  Tab:QR"));
    }
  }
};

AppBase* createToolkitApp() { return new ToolkitApp(); }
