#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/audio.h"
#include "core/logic2.h"
#include <stdio.h>
#include <math.h>

// Convertisseur universel hors-ligne (Longueur, Masse, Temp, Data, Bases)
class ConverterApp : public AppBase {
public:
  const char* title() const override { return "Convert"; }
  bool wantsEsc() const override { return true; }

  void onEnter() override {
    _cat = 0;
    _val = 10.0;
  }

  void onUpdate(const InputState& in) override {
    if (in.pTab)      { _cat = (_cat + 1) % 6; AudioFX::tabSwitch(); }
    if (in.pShiftTab) { _cat = (_cat + 5) % 6; AudioFX::tabSwitch(); }
    if (_cat == 5) {
      if (in.pRight) { _rBand = (_rBand + 1) % 3; AudioFX::navTick(); }
      if (in.pLeft)  { _rBand = (_rBand + 2) % 3; AudioFX::navTick(); }
      if (in.pUp)    { _rVal[_rBand] = (_rVal[_rBand] + 1) % 10; AudioFX::navTick(); }
      if (in.pDown)  { _rVal[_rBand] = (_rVal[_rBand] + 9) % 10; AudioFX::navTick(); }
      draw();
      return;
    }
    double step = (_cat == 3) ? 1024.0 : 1.0;
    if (in.pRight) { _val += step; AudioFX::navTick(); }
    if (in.pLeft)  { _val -= step; AudioFX::navTick(); }
    if (in.pUp)    { _val += step * 10.0; AudioFX::navTick(); }
    if (in.pDown)  { _val -= step * 10.0; AudioFX::navTick(); }
    if (_cat == 3 && _val < 0) _val = 0;
    if (_cat == 4 && _val < 0) _val = 0;
    if (in.pressed('r')) { _val = (_cat == 3) ? 1024.0 : 10.0; AudioFX::click(); }
    draw();
  }

private:
  int _cat = 0; // 0=Long 1=Masse 2=Temp 3=Data 4=Bases
  double _val = 10.0;
  int _rBand = 0;
  int _rVal[3] = {1, 0, 2}; // 1k Ohm par defaut

  void drawRow(int y, const char* k, const char* v, uint32_t col) {
    const Theme& t = th();
    CANVAS->fillRoundRect(8, y, scrW() - 16, 15, 5, t.surfaceContainer);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(k, 14, y + 2);
    CANVAS->setTextDatum(top_right);
    CANVAS->setTextColor(col);
    CANVAS->drawString(v, scrW() - 14, y + 2);
    CANVAS->setTextDatum(top_left);
  }

  void draw() {
    const Theme& t = th();
    clearBg();
    const char* TABS[6] = {L3("Long", "Len", "Lung"), L3("Masse", "Mass", "Massa"), "Temp", L3("Oct.", "Data", "Dati"), "Base", "Res"};
    drawTabBar(TABS, 6, _cat, CONTENT_Y + 1);
    int y = CONTENT_Y + 21;
    char b1[32], b2[32], b3[32], b4[32];

    if (_cat == 0) {
      snprintf(b1, sizeof(b1), "%.2f m", _val);
      snprintf(b2, sizeof(b2), "%.4f km", _val / 1000.0);
      snprintf(b3, sizeof(b3), "%.2f ft", _val * 3.28084);
      snprintf(b4, sizeof(b4), "%.2f in", _val * 39.3701);
      drawRow(y, L3("Metres", "Meters", "Metri"), b1, t.primary);
      drawRow(y + 18, L3("Kilometres", "Kilometers", "Chilometri"), b2, t.text);
      drawRow(y + 36, L3("Pieds", "Feet", "Piedi"), b3, t.secondary);
      drawRow(y + 54, L3("Pouces", "Inches", "Pollici"), b4, t.tertiary);
    } else if (_cat == 1) {
      snprintf(b1, sizeof(b1), "%.2f kg", _val);
      snprintf(b2, sizeof(b2), "%.0f g", _val * 1000.0);
      snprintf(b3, sizeof(b3), "%.2f lb", _val * 2.20462);
      snprintf(b4, sizeof(b4), "%.2f oz", _val * 35.274);
      drawRow(y, L3("Kilogrammes", "Kilograms", "Chilogrammi"), b1, t.primary);
      drawRow(y + 18, L3("Grammes", "Grams", "Grammi"), b2, t.text);
      drawRow(y + 36, L3("Livres", "Pounds", "Libbre"), b3, t.secondary);
      drawRow(y + 54, L3("Onces", "Ounces", "Once"), b4, t.tertiary);
    } else if (_cat == 2) {
      snprintf(b1, sizeof(b1), "%.1f C", _val);
      snprintf(b2, sizeof(b2), "%.1f F", _val * 9.0 / 5.0 + 32.0);
      snprintf(b3, sizeof(b3), "%.2f K", _val + 273.15);
      drawRow(y, "Celsius", b1, t.primary);
      drawRow(y + 18, "Fahrenheit", b2, t.amber);
      drawRow(y + 36, "Kelvin", b3, t.secondary);
    } else if (_cat == 3) {
      snprintf(b1, sizeof(b1), L3("%.0f o", "%.0f B", "%.0f B"), _val);
      snprintf(b2, sizeof(b2), L3("%.2f Ko", "%.2f KB", "%.2f KB"), _val / 1024.0);
      snprintf(b3, sizeof(b3), L3("%.3f Mo", "%.3f MB", "%.3f MB"), _val / (1024.0 * 1024.0));
      snprintf(b4, sizeof(b4), "%.0f bits", _val * 8.0);
      drawRow(y, L3("Octets", "Bytes", "Byte"), b1, t.primary);
      drawRow(y + 18, L3("Kilooctets", "Kilobytes", "Kilobyte"), b2, t.text);
      drawRow(y + 36, L3("Megaoctets", "Megabytes", "Megabyte"), b3, t.secondary);
      drawRow(y + 54, "Bits", b4, t.tertiary);
    } else if (_cat == 5) {
      static const uint32_t RCOL[10] = {
        0x111111, 0x8B4513, 0xE53935, 0xFB8C00, 0xFDD835,
        0x43A047, 0x1E88E5, 0x8E24AA, 0x757575, 0xFFFFFF
      };
      // Corps resistance vectoriel
      CANVAS->fillRect(34, y + 18, 172, 4, t.sub);
      CANVAS->fillRoundRect(60, y + 6, 120, 28, 10, 0xD7B892);
      for (int i = 0; i < 3; i++) {
        int bx = 76 + i * 24;
        CANVAS->fillRect(bx, y + 6, 10, 28, RCOL[_rVal[i] % 10]);
        if (i == _rBand) CANVAS->drawRect(bx - 1, y + 5, 12, 30, t.primary);
      }
      CANVAS->fillRect(156, y + 6, 8, 28, 0xD4AF37);
      double ohms = CardLogic2::resistorOhms(_rVal[0], _rVal[1], 0, _rVal[2], false);
      char ob[32];
      CardLogic2::formatOhms(ohms, ob, sizeof(ob));
      drawRow(y + 42, L3("Valeur (+/-5%)", "Value (+/-5%)", "Valore (+/-5%)"), ob, t.primary);
      drawRow(y + 60, L3("Anneau actif", "Active band", "Banda attiva"), _rBand == 0 ? "1" : (_rBand == 1 ? "2" : "Mult"), t.amber);
    } else {
      unsigned int v = (unsigned int)(_val < 0 ? 0 : _val);
      snprintf(b1, sizeof(b1), "%u", v);
      snprintf(b2, sizeof(b2), "0x%X", v);
      char bin[20];
      int bp = 0;
      if (v == 0) { bin[0] = '0'; bin[1] = 0; }
      else {
        char tmp[20]; int ti = 0;
        unsigned int x = v;
        while (x > 0 && ti < 16) { tmp[ti++] = (x & 1) ? '1' : '0'; x >>= 1; }
        for (int i = ti - 1; i >= 0; i--) bin[bp++] = tmp[i];
        bin[bp] = 0;
      }
      snprintf(b3, sizeof(b3), "0%o", v);
      drawRow(y, "DEC", b1, t.primary);
      drawRow(y + 18, "HEX", b2, t.secondary);
      drawRow(y + 36, "BIN", bin, t.ok);
      drawRow(y + 54, "OCT", b3, t.amber);
    }
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    drawFooterBar(tr(StrId::FTR_CONV));
  }
};

AppBase* createConverterApp() { return new ConverterApp(); }
