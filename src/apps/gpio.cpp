#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include "core/system.h"
#include "config.h"
#include <vector>
#include "core/i18n.h"

// Moniteur hardware : scan I2C du port Grove (G1/G2), lectures analogiques en
// direct (oscilloscope), PWM sur G2, terminal UART sur le bus EXT (G13/G15).
class GpioApp : public AppBase {
public:
  const char* title() const override { return "GPIO/I2C"; }
  bool wantsEsc() const override { return _tab != 3; }
  bool wantsTextInput() const override { return _tab == 3; }

  void onEnter() override {
    // Ex_I2C est initialise par M5.begin() (Port Grove : SDA=GPIO2, SCL=GPIO1)
    doI2cScan();
    _uart.begin(115200, SERIAL_8N1, PIN_EXT_UART_RX, PIN_EXT_UART_TX);
  }
  void onExit() override {
    analogWrite(PIN_GROVE_SDA, 0);
    _uart.end();
  }

  void onUpdate(const InputState& in) override {
    if (in.pEsc && _tab == 3) { _tab = 0; _uartTabFocus = false; resetInputEdges(); AudioFX::back(); return; }
    if (in.pTab) { _tab = (_tab + 1) % 4; AudioFX::tabSwitch(); }
    else if (in.pShiftTab) { _tab = (_tab + 3) % 4; AudioFX::tabSwitch(); }
    switch (_tab) {
      case 0: if (in.pEnter) doI2cScan(); break;
      case 1: sampleAnalog(); break;
      case 2: updatePwm(in); break;
      case 3: updateUart(in); break;
    }
    draw();
  }

private:
  int _tab = 0; // 0 I2C 1 scope 2 PWM 3 UART
  std::vector<uint8_t> _i2cAddrs;
  bool _uartTabFocus = false;
  // scope
  int _hist[80] = {0};
  int _histIdx = 0;
  int _lastAnalog = 0;
  // PWM
  int _duty = 128;
  // UART
  HardwareSerial _uart{1};
  String _rxBuf;
  uint32_t _rxCount = 0;

  void doI2cScan() {
    // I2C_Class M5Unified : pas d'API Wire.type beginTransmission ; scanID() est dedie.
    _i2cAddrs.clear();
    for (uint8_t a = 0x03; a < 0x78; a++) {
      if (M5Cardputer.Ex_I2C.scanID(a, 100000)) _i2cAddrs.push_back(a);
    }
    toast(String(_i2cAddrs.size()) + L3(" peripherique(s) I2C", " I2C device(s)", " disp. I2C"));
  }

  void sampleAnalog() {
    _lastAnalog = analogRead(PIN_GROVE_SCL); // GPIO1 = ADC1_CH0
    _hist[_histIdx++ % 80] = _lastAnalog;
  }

  void updatePwm(const InputState& in) {
    if (in.pLeft) _duty = max(0, _duty - (in.shift ? 32 : 4));
    if (in.pRight) _duty = min(255, _duty + (in.shift ? 32 : 4));
    if (in.pUp) _duty = min(255, _duty + 16);
    if (in.pDown) _duty = max(0, _duty - 16);
    analogWrite(PIN_GROVE_SDA, _duty);
  }

  void updateUart(const InputState& in) {
    _uartTabFocus = true;
    while (_uart.available() > 0) {
      char c = (char)_uart.read();
      _rxCount++;
      if (c >= 32 || c == '\n' || c == '\r') {
        _rxBuf += c;
        if ((int)_rxBuf.length() > 800) _rxBuf = _rxBuf.substring(_rxBuf.length() - 800);
      }
    }
    // Emission : les caracteres tapes partent sur l'UART EXT
    for (size_t i = 0; i < in.chars.length(); i++) _uart.write(in.chars[i]);
    if (in.pEnter) _uart.write('\n');
    if (in.pBackspace) _uart.write(0x7F);
    if (in.pDel) { _rxBuf = ""; _rxCount = 0; }
  }

  void drawTabs() {
    static const char* names[4] = {"I2C", "Scope", "PWM", "UART"};
    drawTabBar(names, 4, _tab);
  }

  void draw() {
    const Theme& t = th();
    drawTabs();
    int y0 = CONTENT_Y + 21;
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextDatum(top_left);
    if (_tab == 0) {
      CANVAS->setTextColor(t.sub);
      CANVAS->setFont(&fonts::Font0); CANVAS->drawString("Grove G1/G2 — ENT:Scan", 8, y0);
      CANVAS->setTextColor(t.text);
      int x = 8, y = y0 + 14;
      char buf[8];
      if (_i2cAddrs.empty()) CANVAS->drawString(L3("(aucun peripherique detecte)", "(no device detected)", "(nessun disp. rilevato)"), 8, y);
      for (uint8_t a : _i2cAddrs) {
        snprintf(buf, sizeof(buf), "0x%02X", a);
        CANVAS->fillRoundRect(x, y, 42, 14, 5, t.surface);
        CANVAS->setTextColor(t.accent);
        CANVAS->setTextDatum(top_left);
        CANVAS->drawString(buf, x + 6, y + 3);
        x += 48;
        if (x > scrW() - 50) { x = 8; y += 18; }
      }
      CANVAS->setTextColor(t.sub);
      drawFooterBar("ES8311:18  TCA8418:34  BMI270:69");
    } else if (_tab == 1) {
      int raw = _lastAnalog;
      float v = raw * 3.3f / 4095.f;
      int dig = digitalRead(PIN_GROVE_SDA);
      CANVAS->setTextColor(t.text);
      char buf[64];
      snprintf(buf, sizeof(buf), "G1 (SCL) analog: %d  %.2f V", raw, v);
      CANVAS->drawString(buf, 8, y0);
      snprintf(buf, sizeof(buf), "G2 (SDA) digital: %s", dig ? L3("HAUT", "HIGH", "ALTO") : L3("BAS", "LOW", "BASSO"));
      CANVAS->drawString(buf, 8, y0 + 12);
      snprintf(buf, sizeof(buf), L3("Batterie: %d mV (ADC G10)", "Battery: %d mV (ADC G10)", "Batteria: %d mV (ADC G10)"), SYS.batteryVoltageMv());
      CANVAS->drawString(buf, 8, y0 + 24);
      // Oscilloscope
      int gy = y0 + 42, gh = 42;
      CANVAS->fillRoundRect(8, gy, scrW() - 16, gh, 8, t.surface);
      for (int i = 0; i < 79; i++) {
        int v1 = _hist[(_histIdx - 80 + i + 160) % 80];
        int v2 = _hist[(_histIdx - 79 + i + 160) % 80];
        int y1 = gy + gh - 3 - (v1 * (gh - 6) / 4095);
        int y2 = gy + gh - 3 - (v2 * (gh - 6) / 4095);
        CANVAS->drawLine(12 + (i * (scrW() - 24)) / 79, y1, 12 + ((i + 1) * (scrW() - 24)) / 79, y2, t.primary);
      }
      CANVAS->setTextColor(t.sub);
      drawFooterBar(L3("0-3.3 V sur G1  Tab:Onglet", "0-3.3 V on G1  Tab:Tab", "0-3.3 V su G1  Tab:Sch."));
    } else if (_tab == 2) {
      CANVAS->setTextColor(t.text);
      char buf[48];
      snprintf(buf, sizeof(buf), L3("PWM sur G2 (SDA): %d / 255 (%.0f%%)", "PWM on G2 (SDA): %d / 255 (%.0f%%)", "PWM su G2 (SDA): %d / 255 (%.0f%%)"), _duty, _duty * 100 / 255.f);
      CANVAS->drawString(buf, 8, y0 + 4);
      progressBar(12, y0 + 22, scrW() - 24, 10, _duty / 255.f, t.accent);
      // Apercu : barre de LED simulee
      int lit = _duty * 12 / 255;
      for (int i = 0; i < 12; i++) {
        uint32_t c = i < lit ? t.ok : t.surfaceHigh;
        CANVAS->fillCircle(20 + i * 18, y0 + 52, 6, c);
      }
      CANVAS->setTextColor(t.sub);
      drawFooterBar(L3("< >:+/-1  H/B:+/-16  Shift:x8", "< >:+/-1  U/D:+/-16  Shift:x8", "< >:+/-1  S/G:+/-16  Shift:x8"));
    } else {
      CANVAS->setTextColor(t.accent);
      CANVAS->setFont(&fonts::Font0); CANVAS->drawString("UART G13/G15 115200 RX:" + String(_rxCount), 8, y0);
      CANVAS->setTextColor(t.text);
      // Derniers caracteres recus (bas de buffer)
      String tail = _rxBuf;
      int lines = 6;
      int y = y0 + 14;
      // Decoupe simple par '\n'
      std::vector<String> ls;
      int st = 0;
      for (int i = 0; i <= (int)tail.length(); i++) {
        if (i == (int)tail.length() || tail[i] == '\n') {
          ls.push_back(tail.substring(st, i));
          st = i + 1;
        }
      }
      int from = max(0, (int)ls.size() - lines);
      for (int i = from; i < (int)ls.size() && y < scrH() - 24; i++, y += 11) {
        String l = ls[i];
        l.replace("\r", "");
        if ((int)l.length() > 30) l = l.substring(l.length() - 30);
        CANVAS->drawString(l, 8, y);
      }
      CANVAS->setTextColor(t.sub);
      drawFooterBar(L3("Clavier:TX  Del:Eff  Esc:Onglet", "Keys:TX  Del:Clr  Esc:Tab", "Tasti:TX  Del:Pul  Esc:Sch."));
    }
    CANVAS->setTextDatum(top_left);
  }
};

AppBase* createGpioApp() { return new GpioApp(); }
