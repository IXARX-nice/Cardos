#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/audio.h"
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
    if (in.pTab)      { _cat = (_cat + 1) % 5; AudioFX::tabSwitch(); }
    if (in.pShiftTab) { _cat = (_cat + 4) % 5; AudioFX::tabSwitch(); }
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
    const char* TABS[5] = {L3("Long", "Len", "Lung"), L3("Masse", "Mass", "Massa"), "Temp", L3("Oct.", "Data", "Dati"), "Base"};
    drawTabBar(TABS, 5, _cat, CONTENT_Y + 1);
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
