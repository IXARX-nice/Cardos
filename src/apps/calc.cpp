#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

// Calculatrice scientifique (parseur recursif) + mode programmeur DEC/HEX/BIN/ASCII.
class CalcApp : public AppBase {
public:
  const char* title() const override { return "Calculatrice"; }
  bool wantsTextInput() const override { return true; }
  void onUpdate(const InputState& in) override {
    if (_devMode) updateDev(in);
    else updateStd(in);
    draw();
  }

private:
  bool _devMode = false;
  String _expr = "2+3*4";
  String _result = "";
  String _history = "";
  String _devInput = "42";
  bool _err = false;

  struct Parser {
    const String& s;
    int i = 0;
    explicit Parser(const String& str) : s(str) {}
    void skip() { while (i < (int)s.length() && s[i] == ' ') i++; }
    bool consume(char c) {
      skip();
      if (i < (int)s.length() && s[i] == c) { i++; return true; }
      return false;
    }
    double expr() {
      double v = term();
      while (true) {
        skip();
        if (consume('+')) v += term();
        else if (consume('-')) v -= term();
        else break;
      }
      return v;
    }
    double term() {
      double v = factor();
      while (true) {
        skip();
        if (consume('*')) v *= factor();
        else if (consume('/')) v /= factor();
        else if (consume('%')) v = fmod(v, factor());
        else break;
      }
      return v;
    }
    double factor() {
      double v = unary();
      if (consume('^')) v = pow(v, factor());
      return v;
    }
    double unary() {
      skip();
      if (consume('-')) return -unary();
      if (consume('+')) return unary();
      return primary();
    }
    double primary() {
      skip();
      if (consume('(')) {
        double v = expr();
        consume(')');
        return v;
      }
      // fonctions
      if (i < (int)s.length() && isalpha((unsigned char)s[i])) {
        int st = i;
        while (i < (int)s.length() && isalpha((unsigned char)s[i])) i++;
        String name = s.substring(st, i);
        name.toLowerCase();
        consume('(');
        double a = expr();
        consume(')');
        if (name == "sin") return sin(a * PI / 180.0);
        if (name == "cos") return cos(a * PI / 180.0);
        if (name == "tan") return tan(a * PI / 180.0);
        if (name == "ln") return log(a);
        if (name == "log") return log10(a);
        if (name == "sqrt") return sqrt(a);
        if (name == "abs") return fabs(a);
        return NAN;
      }
      char* end = nullptr;
      double v = strtod(s.c_str() + i, &end);
      if (end == s.c_str() + i) return 0;
      i += (int)(end - (s.c_str() + i));
      return v;
    }
  };

  String fmt(double v) {
    if (isnan(v)) return "NaN";
    if (isinf(v)) return "Inf";
    if (fabs(v - (long)v) < 1e-9 && fabs(v) < 1e15) return String((long long)v);
    return String(v, 6);
  }
  String fmtSci(double v) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%.6g", v);
    return buf;
  }

  void evaluate() {
    _history = _expr + " =";
    Parser p(_expr);
    double v = p.expr();
    p.skip();
    _err = (p.i < (int)_expr.length()) || isnan(v);
    _result = _err ? "Erreur" : fmt(v);
    if (!_err) AudioFX::ok(); else AudioFX::err();
    (void)0;
  }

  void updateStd(const InputState& in) {
    if (in.pTab || in.pShiftTab) { _devMode = true; AudioFX::tabSwitch(); return; }
    if (in.pBackspace) { if (_expr.length()) _expr.remove(_expr.length() - 1); return; }
    if (in.pEnter) { evaluate(); return; }
    for (size_t i = 0; i < in.chars.length(); i++) {
      char c = in.chars[i];
      if ((c >= '0' && c <= '9') || strchr("+-*/%^().,eE", c) || isalpha((unsigned char)c)) {
        if (c == ',') c = '.';
        if ((int)_expr.length() < 48) _expr += c;
      }
    }
  }

  long long parseDev() {
    String t = _devInput;
    t.trim();
    if (t.length() == 0) return 0;
    t.toLowerCase();
    int base = 10;
    const char* p = t.c_str();
    if (t.startsWith("0x")) { base = 16; p += 2; }
    else if (t.startsWith("0b")) { base = 2; p += 2; }
    else if (t.startsWith("0o")) { base = 8; p += 2; }
    char* end = nullptr;
    long long v = strtoll(p, &end, base);
    if (end != p && *end != 0) {
      // retombe en decimal si la saisie contient des chiffres hex purs
      v = strtoll(t.c_str(), nullptr, autoBase(t));
    }
    return v;
  }
  int autoBase(const String& t) {
    for (size_t i = 0; i < t.length(); i++) {
      char c = t[i];
      if ((c >= 'a' && c <= 'f')) return 16;
    }
    return 10;
  }

  void updateDev(const InputState& in) {
    if (in.pTab || in.pShiftTab) { _devMode = false; AudioFX::tabSwitch(); return; }
    if (in.pBackspace) { if (_devInput.length()) _devInput.remove(_devInput.length() - 1); return; }
    if (in.pUp || in.pDown) {
      long long v = parseDev() + (in.pUp ? 1 : -1);
      _devInput = String(v);
      return;
    }
    for (size_t i = 0; i < in.chars.length(); i++) {
      char c = in.chars[i];
      if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') ||
          c == 'x' || c == 'b' || c == 'o' || c == '-') {
        if ((int)_devInput.length() < 24) _devInput += c;
      }
    }
  }

  void draw() {
    const Theme& t = th();
    chip(6, CONTENT_Y + 2, 86, 16, "Standard", !_devMode);
    chip(98, CONTENT_Y + 2, 86, 16, "Programmeur", _devMode);
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(top_right);
    CANVAS->drawString("Tab = mode", scrW() - 6, CONTENT_Y + 6);
    CANVAS->setTextDatum(top_left);

    if (!_devMode) {
      CANVAS->fillRoundRect(6, CONTENT_Y + 24, scrW() - 12, 52, 14, t.surface);
      CANVAS->setTextFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.sub);
      CANVAS->setTextDatum(bottom_right);
      CANVAS->drawString(_history, scrW() - 14, CONTENT_Y + 40);
      CANVAS->setTextDatum(top_left);
      CANVAS->setTextColor(_err ? t.danger : t.accent);
      String shown = _expr;
      if (shown.length() > 24) shown = shown.substring(shown.length() - 24);
      CANVAS->setTextDatum(bottom_right);
      CANVAS->drawString(shown, scrW() - 14, CONTENT_Y + 58);
      CANVAS->setTextFont(&fonts::Font4);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(_result.length() ? _result : " ", scrW() - 14, CONTENT_Y + 62);
      CANVAS->setTextDatum(top_left);
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->setTextDatum(bottom_left);
      CANVAS->drawString("sin cos tan ln log sqrt ^ % ()  Entree=Evalue", 6, scrH() - 2);
      CANVAS->setTextDatum(top_left);
    } else {
      CANVAS->fillRoundRect(6, CONTENT_Y + 24, scrW() - 12, 30, 12, t.surface);
      CANVAS->setTextFont(&fonts::Font4);
      CANVAS->setTextColor(t.accent);
      CANVAS->setTextDatum(top_left);
      CANVAS->drawString((_devInput.length() ? _devInput : "0"), 12, CONTENT_Y + 32);
      CANVAS->setTextDatum(top_left);
      long long v = parseDev();
      char hx[24], bn[70], asc[8];
      snprintf(hx, sizeof(hx), "0x%llX", v);
      // binaire
      {
        String b = "";
        unsigned long long uv = (unsigned long long)v;
        if (uv == 0) b = "0";
        while (uv) { b = String((uv & 1) ? "1" : "0") + b; uv >>= 1; }
        strncpy(bn, b.c_str(), sizeof(bn) - 1); bn[sizeof(bn) - 1] = 0;
      }
      if (v >= 32 && v < 127) snprintf(asc, sizeof(asc), "'%c'", (char)v);
      else snprintf(asc, sizeof(asc), "-");
      struct Row { const char* k; String val; };
      Row rows[4] = {{"DEC", String(v)}, {"HEX", hx}, {"BIN", bn}, {"ASCII", asc}};
      int y = CONTENT_Y + 60;
      CANVAS->setTextFont(&fonts::Font2);
      for (auto& r : rows) {
        CANVAS->setTextColor(t.accent);
        CANVAS->drawString(r.k, 10, y);
        CANVAS->setTextColor(t.text);
        String val = r.val;
        if ((int)val.length() > 26) val = "..." + val.substring(val.length() - 23);
        CANVAS->drawString(val, 48, y);
        y += 13;
      }
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("0x.. hex, 0b.. bin, 0o.. oct. Haut/Bas=+/-1", 6, scrH() - 11);
    }
  }
};

AppBase* createCalcApp() { return new CalcApp(); }
