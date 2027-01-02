#include "apps/apps.h"
#include "config.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/logic3.h"
#include "core/radio_if.h"
#include "core/system.h"
#include "core/storage.h"
#include "core/audio.h"
#include <SD.h>
#include <Wire.h>
#include <M5Cardputer.h>
#include <stdio.h>
#include <math.h>

class HwDeckApp : public AppBase {
public:
  const char* title() const override { return L3("HW Deck", "HW Deck", "HW Deck"); }

  void onEnter() override {
    _tab = 0;
    _imuOk = M5.Imu.isEnabled();
    draw();
  }

  void onExit() override {
    if (_uartOn) { Serial1.end(); _uartOn = false; }
  }

  void onUpdate(const InputState& in) override {
    if (in.pTab) { _tab = (_tab + 1) % 4; AudioFX::tabSwitch(); }
    if (in.pShiftTab) { _tab = (_tab + 3) % 4; AudioFX::tabSwitch(); }

    if (_tab == 0) updateUart(in);
    else if (_tab == 1) updateLogic(in);
    else if (_tab == 2) updateRadio(in);
    else updateImu(in);

    draw();
  }

private:
  int _tab = 0;

  // UART Bridge
  bool _uartOn = false;
  int _baudIdx = 2; // 0=9600, 1=38400, 2=115200
  uint32_t _rxBytes = 0, _txBytes = 0;
  String _uartTail;

  // Logic Analyzer
  int _pinIdx = 0; // safe pins {1, 2, 13, 15}
  float _freqHz = 0.0f, _dutyPct = 0.0f;
  uint8_t _wave[40] = {0};

  // Radio/GNSS probe
  String _probeInfo;
  bool _gnssOn = false;
  double _lat = 0.0, _lon = 0.0;
  int _sats = 0;
  String _nmeaBuf;

  // IMU
  bool _imuOk = false;
  bool _flatLock = false;
  float _ax = 0, _ay = 0, _az = 1.0f;

  static int safePin(int idx) {
    static const int P[4] = {1, 2, 13, 15};
    return P[idx & 3];
  }

  void updateUart(const InputState& in) {
    static const uint32_t BAUDS[3] = {9600, 38400, 115200};
    if (in.pressed('b')) {
      _baudIdx = (_baudIdx + 1) % 3;
      if (_uartOn) { Serial1.end(); Serial1.begin(BAUDS[_baudIdx], SERIAL_8N1, PIN_EXT_UART_RX, PIN_EXT_UART_TX); }
      AudioFX::click();
    }
    if (in.pEnter) {
      if (_uartOn) { Serial1.end(); _uartOn = false; AudioFX::back(); }
      else {
        Serial1.begin(BAUDS[_baudIdx], SERIAL_8N1, PIN_EXT_UART_RX, PIN_EXT_UART_TX);
        _rxBytes = _txBytes = 0;
        _uartTail = "";
        _uartOn = true;
        AudioFX::ok();
      }
    }
    if (_uartOn) {
      while (Serial.available()) {
        int c = Serial.read();
        Serial1.write((uint8_t)c);
        _txBytes++;
      }
      while (Serial1.available()) {
        int c = Serial1.read();
        Serial.write((uint8_t)c);
        _rxBytes++;
        if (c >= 32 && c < 127) {
          _uartTail += (char)c;
          if (_uartTail.length() > 30) _uartTail.remove(0, 1);
        }
      }
    }
  }

  void updateLogic(const InputState& in) {
    if (in.pLeft) { _pinIdx = (_pinIdx + 3) % 4; AudioFX::navTick(); }
    if (in.pRight) { _pinIdx = (_pinIdx + 1) % 4; AudioFX::navTick(); }
    if (in.pEnter) {
      int pin = safePin(_pinIdx);
      pinMode(pin, INPUT);
      uint32_t hi = pulseIn(pin, HIGH, 20000);
      uint32_t lo = pulseIn(pin, LOW, 20000);
      CardLogic3::computeDutyFreq(hi, lo, _freqHz, _dutyPct);
      for (int i = 0; i < 40; i++) {
        _wave[i] = (uint8_t)digitalRead(pin);
        delayMicroseconds(25);
      }
      AudioFX::click();
    }
  }

  void updateRadio(const InputState& in) {
    if (in.pEnter) {
      Wire.begin(PIN_GROVE_SDA, PIN_GROVE_SCL);
      int found = 0;
      _probeInfo = "";
      for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
          char b[8];
          snprintf(b, sizeof(b), "0x%02X ", addr);
          _probeInfo += b;
          found++;
        }
      }
      if (!found) _probeInfo = L3("Aucun module I2C Grove", "No Grove I2C module", "Nessun modulo I2C");
      AudioFX::click();
    }
    if (in.pressed('g')) {
      _gnssOn = !_gnssOn;
      if (_gnssOn) Serial1.begin(9600, SERIAL_8N1, PIN_EXT_UART_RX, PIN_EXT_UART_TX);
      else Serial1.end();
      AudioFX::click();
    }
    if (_gnssOn) {
      while (Serial1.available()) {
        char c = (char)Serial1.read();
        if (c == '\n') {
          double lat, lon;
          int sats;
          if (CardLogic3::parseNmeaGga(_nmeaBuf.c_str(), lat, lon, sats)) {
            _lat = lat; _lon = lon; _sats = sats;
            if (STO.sdOk) {
              char pt[96];
              snprintf(pt, sizeof(pt), "<trkpt lat=\"%.6f\" lon=\"%.6f\"/>\n", lat, lon);
              STO.appendFile(&SD, FILE_GPX, String(pt));
            }
          }
          _nmeaBuf = "";
        } else if (_nmeaBuf.length() < 100 && c != '\r') _nmeaBuf += c;
      }
    }
  }

  void updateImu(const InputState& in) {
    if (in.pressed('l')) { _flatLock = !_flatLock; AudioFX::click(); }
    if (_imuOk) {
      M5.Imu.getAccel(&_ax, &_ay, &_az);
      if (_flatLock && _az < -0.92f) {
        SYS.enterStandby();
      }
    }
  }

  void draw() {
    const Theme& t = th();
    clearBg();
    const char* tabs[4] = {"UART", "Logic", "CapBus", "IMU"};
    drawTabBar(tabs, 4, _tab);
    int y = CONTENT_Y + 20;

    if (_tab == 0) {
      static const uint32_t BAUDS[3] = {9600, 38400, 115200};
      cardOutlined(6, y, scrW() - 12, 52, t.surfaceContainer, _uartOn ? t.ok : t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(_uartOn ? t.ok : t.sub);
      char b[44];
      snprintf(b, sizeof(b), "TX=G%d RX=G%d  %lu Bd  %s",
               PIN_EXT_UART_TX, PIN_EXT_UART_RX, (unsigned long)BAUDS[_baudIdx],
               _uartOn ? "ON" : "OFF");
      CANVAS->drawString(b, 12, y + 7);
      CANVAS->setTextColor(t.text);
      snprintf(b, sizeof(b), "RX:%lu B   TX:%lu B", (unsigned long)_rxBytes, (unsigned long)_txBytes);
      CANVAS->drawString(b, 12, y + 20);
      CANVAS->setTextColor(t.primary);
      CANVAS->drawString(_uartTail.length() ? _uartTail : String("..."), 12, y + 34);
      drawFooterBar(L3("ENT:Start/Stop  B:Baud", "ENT:Start/Stop  B:Baud", "ENT:Avvia/Stop  B:Baud"));
    } else if (_tab == 1) {
      int pin = safePin(_pinIdx);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.primary);
      char b[44];
      snprintf(b, sizeof(b), "GPIO G%d   %.1f Hz   Duty %.0f%%", pin, _freqHz, _dutyPct);
      CANVAS->drawString(b, 8, y + 2);
      // Trace carree live
      int gx = 10, gy = y + 20, gw = scrW() - 20, gh = 34;
      CANVAS->drawRoundRect(gx, gy, gw, gh, 4, t.outlineVariant);
      int step = gw / 40;
      for (int i = 0; i < 39; i++) {
        int x0 = gx + 2 + i * step;
        int x1 = x0 + step;
        int y0 = _wave[i] ? (gy + 6) : (gy + gh - 6);
        int y1 = _wave[i + 1] ? (gy + 6) : (gy + gh - 6);
        CANVAS->drawLine(x0, y0, x1, y0, t.ok);
        if (y0 != y1) CANVAS->drawLine(x1, y0, x1, y1, t.ok);
      }
      drawFooterBar(L3("G/D:Broche  ENT:Capturer", "L/R:Pin  ENT:Sample", "S/D:Pin  ENT:Campiona"));
    } else if (_tab == 2) {
      cardOutlined(6, y, scrW() - 12, 54, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(_probeInfo.length() ? _probeInfo : String(L3("ENT: Scanner Grove I2C", "ENT: Scan Grove I2C", "ENT: Scan Grove I2C")), 12, y + 8);
      CANVAS->setTextColor(_gnssOn ? t.ok : t.sub);
      char b[44];
      snprintf(b, sizeof(b), "GNSS:%s  Sats:%d", _gnssOn ? "ON" : "OFF", _sats);
      CANVAS->drawString(b, 12, y + 23);
      CANVAS->setTextColor(t.primary);
      snprintf(b, sizeof(b), "%.5f, %.5f -> GPX", _lat, _lon);
      CANVAS->drawString(b, 12, y + 36);
      drawFooterBar(L3("ENT:I2C  G:GNSS/GPX", "ENT:I2C  G:GNSS/GPX", "ENT:I2C  G:GNSS/GPX"));
    } else {
      int cx = scrW() / 2, cy = y + 32;
      CANVAS->drawCircle(cx, cy, 26, t.outlineVariant);
      CANVAS->drawCircle(cx, cy, 10, t.outlineVariant);
      int bx = cx + (int)(_ax * 22.0f);
      int by = cy + (int)(_ay * 22.0f);
      CANVAS->fillCircle(bx, by, 5, _imuOk ? t.primary : t.sub);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.text);
      char b[44];
      if (_imuOk) snprintf(b, sizeof(b), "X:%.2f Y:%.2f Z:%.2f", _ax, _ay, _az);
      else snprintf(b, sizeof(b), "%s", L3("IMU BMI270 absent", "BMI270 IMU not found", "IMU BMI270 assente"));
      CANVAS->drawString(b, 8, y + 2);
      CANVAS->setTextColor(_flatLock ? t.amber : t.sub);
      CANVAS->drawString(_flatLock ? L3("Auto-veille plat: ON", "Flat lock: ON", "Blocco piatto: ON")
                                   : L3("Auto-veille plat: OFF", "Flat lock: OFF", "Blocco piatto: OFF"), 8, y + 60);
      drawFooterBar(L3("L:Verrou poser a plat", "L:Lay-flat lock", "L:Blocco a piatto"));
    }
  }
};

AppBase* createHwDeckApp() { return new HwDeckApp(); }
