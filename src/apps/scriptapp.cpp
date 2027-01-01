#include "apps/apps.h"
#include "core/cardscript.h"
#include "core/logic2.h"
#include <Wire.h>
#include "core/ui.h"
#include "core/system.h"
#include "core/storage.h"
#include "core/audio.h"
#include "config.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ctype.h>
#include "core/i18n.h"

// =============================================================================
// CardOS ADV — Executeur d'applications CardScript (.capp) en bac a sable
// - Stockage isole sous <appDir>/data/ (aucun acces hors du dossier de l'app).
// - Reseau HTTP autorise UNIQUEMENT si PERM_WIFI est declare dans manifest.json.
// - Audio coupe automatiquement si PERM_AUDIO est absent ou mode silencieux actif.
// - Watchdog anti-boucle infinie + ecran d'erreur propre (ESC = retour).
// =============================================================================

static bool isSafeDataName(const std::string& f) {
  if (f.empty() || f.size() > 64) return false;
  if (f[0] == '/' || f[0] == '\\') return false;
  if (f.find("..") != std::string::npos) return false;
  if (f.find('/') != std::string::npos || f.find('\\') != std::string::npos) return false;
  return true;
}

static uint32_t resolveColor(const std::string& s) {
  const Theme& t = th();
  if (s.empty() || s == "bg") return t.surfaceContainerLowest;
  if (s == "surface") return t.surfaceContainer;
  if (s == "surfaceHigh") return t.surfaceContainerHigh;
  if (s == "primary" || s == "accent") return t.primary;
  if (s == "secondary") return t.secondary;
  if (s == "text") return t.text;
  if (s == "sub") return t.sub;
  if (s == "ok" || s == "green") return t.ok;
  if (s == "amber" || s == "warn" || s == "yellow") return t.amber;
  if (s == "danger" || s == "red") return t.danger;
  if (s == "white") return 0xFFFFFFu;
  if (s == "black") return 0x000000u;
  if (s == "outline") return t.outlineVariant;
  return CardApp::parseHexColor(s, t.primary);
}

class CardScriptHost final : public CardScript::ScriptHost {
public:
  const InputState* in = nullptr;
  String appDir;
  uint32_t perms = 0;
  bool exitRequested = false;

  int width() const override { return scrW(); }
  int height() const override { return scrH(); }

  void clear(const std::string& col) override {
    CANVAS->fillScreen(resolveColor(col));
  }
  void rect(int x, int y, int w, int h, const std::string& col) override {
    CANVAS->drawRect(x, y, w, h, resolveColor(col));
  }
  void fillRect(int x, int y, int w, int h, const std::string& col) override {
    CANVAS->fillRect(x, y, w, h, resolveColor(col));
  }
  void roundRect(int x, int y, int w, int h, int r, const std::string& col) override {
    CANVAS->fillRoundRect(x, y, w, h, r, resolveColor(col));
  }
  void circle(int x, int y, int r, const std::string& col) override {
    CANVAS->drawCircle(x, y, r, resolveColor(col));
  }
  void fillCircle(int x, int y, int r, const std::string& col) override {
    CANVAS->fillCircle(x, y, r, resolveColor(col));
  }
  void line(int x1, int y1, int x2, int y2, const std::string& col) override {
    CANVAS->drawLine(x1, y1, x2, y2, resolveColor(col));
  }
  void tri(int x1, int y1, int x2, int y2, int x3, int y3, const std::string& col) override {
    CANVAS->fillTriangle(x1, y1, x2, y2, x3, y3, resolveColor(col));
  }
  void card(int x, int y, int w, int h, const std::string& col) override {
    uint32_t fill = resolveColor(col);
    CANVAS->fillRoundRect(x, y, w, h, Shape::CARD, fill);
    CANVAS->drawRoundRect(x, y, w, h, Shape::CARD, th().outlineVariant);
  }
  void bar(int x, int y, int w, int h, double frac, const std::string& col) override {
    progressBar(x, y, w, h, (float)frac, resolveColor(col));
  }
  void text(int x, int y, const std::string& s, const std::string& col,
            const std::string& align, int size) override {
    if (size >= 3) CANVAS->setFont(&fonts::FreeSansBold12pt7b);
    else if (size == 2) CANVAS->setFont(&fonts::FreeSans9pt7b);
    else CANVAS->setFont(&fonts::Font2);
    if (align == "center") CANVAS->setTextDatum(top_center);
    else if (align == "right") CANVAS->setTextDatum(top_right);
    else CANVAS->setTextDatum(top_left);
    CANVAS->setTextColor(resolveColor(col));
    CANVAS->drawString(s.c_str(), x, y);
    CANVAS->setTextDatum(top_left);
  }
  int textW(const std::string& s) const override {
    CANVAS->setFont(&fonts::Font2);
    return CANVAS->textWidth(s.c_str());
  }

  bool inputFlag(const std::string& name) const override {
    if (!in) return false;
    if (name == "up") return in->pUp;
    if (name == "down") return in->pDown;
    if (name == "left") return in->pLeft;
    if (name == "right") return in->pRight;
    if (name == "ok") return in->pEnter;
    if (name == "back") return in->pEsc;
    if (name == "space") return in->pSpace;
    if (name == "tab") return in->pTab;
    if (name == "del") return in->pBackspace || in->pDel;
    return false;
  }
  bool keyPressed(const std::string& k) const override {
    return (in && !k.empty()) ? in->pressed(k[0]) : false;
  }
  bool keyHeld(const std::string& k) const override {
    return (in && !k.empty()) ? in->held(k[0]) : false;
  }
  std::string chars() const override {
    return in ? std::string(in->chars.c_str()) : std::string("");
  }
  double dt() const override { return in ? (double)in->dt : 0.016; }

  void beep(int freq, int ms) override {
    if (!(perms & CardApp::PERM_AUDIO) || AudioFX::silent()) return;
    if (freq < 60) freq = 60;
    if (freq > 8000) freq = 8000;
    if (ms < 5) ms = 5;
    if (ms > 500) ms = 500;
    M5Cardputer.Speaker.tone((float)freq, (uint32_t)ms, -1, true);
  }
  void tone(int midi, int ms) override {
    if (!(perms & CardApp::PERM_AUDIO)) return;
    if (ms < 5) ms = 5;
    if (ms > 800) ms = 800;
    AudioFX::toneMidi(midi, (uint16_t)ms, 0);
  }
  void click() override { if (perms & CardApp::PERM_AUDIO) AudioFX::click(); }
  void notify() override { if (perms & CardApp::PERM_AUDIO) AudioFX::notify(); }
  void errSound() override { if (perms & CardApp::PERM_AUDIO) AudioFX::err(); }

  std::string readData(const std::string& file) override {
    if (!(perms & CardApp::PERM_STORAGE) || appDir.length() == 0 || !isSafeDataName(file)) return "";
    fs::FS* fs = STO.defaultFs();
    if (!fs) return "";
    String path = appDir + "/data/" + String(file.c_str());
    return std::string(STO.readFile(fs, path, 8192).c_str());
  }
  bool writeData(const std::string& file, const std::string& data) override {
    if (!(perms & CardApp::PERM_STORAGE) || appDir.length() == 0 || !isSafeDataName(file)) return false;
    if (data.size() > 8192) return false;
    fs::FS* fs = STO.defaultFs();
    if (!fs) return false;
    String path = appDir + "/data/" + String(file.c_str());
    STO.ensureParentDirs(fs, path);
    return STO.writeFile(fs, path, String(data.c_str()));
  }
  bool existsData(const std::string& file) override {
    if (!(perms & CardApp::PERM_STORAGE) || appDir.length() == 0 || !isSafeDataName(file)) return false;
    fs::FS* fs = STO.defaultFs();
    if (!fs) return false;
    String path = appDir + "/data/" + String(file.c_str());
    return fs->exists(path.c_str());
  }

  void toast(const std::string& msg) override { ::toast(msg.c_str(), 1500); }
  std::string timeStr() const override { return std::string(SYS.timeStr().c_str()); }
  std::string dateStr() const override { return std::string(SYS.dateStr().c_str()); }
  int battery() const override { return SYS.batteryLevel(); }
  uint32_t millis() const override { return ::millis(); }
  int randRange(int lo, int hi) override {
    if (hi < lo) { int tmp = lo; lo = hi; hi = tmp; }
    return (int)random(lo, hi + 1);
  }
  void requestExit() override { exitRequested = true; }

  bool wifiOk() const override {
    return (perms & CardApp::PERM_WIFI) && WiFi.status() == WL_CONNECTED;
  }
  std::string i2cScan() override {
    std::string out;
    for (uint8_t a = 1; a < 127; a++) {
      Wire.beginTransmission(a);
      if (Wire.endTransmission() == 0) {
        char hb[8]; snprintf(hb, sizeof(hb), "%s%02X", out.empty() ? "" : ",", a);
        out += hb;
      }
    }
    return out;
  }
  int i2cRead(int addr, int reg) override {
    Wire.beginTransmission((uint8_t)addr);
    Wire.write((uint8_t)reg);
    if (Wire.endTransmission(false) != 0) return -1;
    if (Wire.requestFrom((uint8_t)addr, (uint8_t)1) != 1) return -1;
    return Wire.read();
  }
  bool i2cWrite(int addr, int reg, int val) override {
    Wire.beginTransmission((uint8_t)addr);
    Wire.write((uint8_t)reg);
    Wire.write((uint8_t)val);
    return Wire.endTransmission() == 0;
  }
  void pinModeSafe(int pin, int mode) override {
    if (!CardLogic2::isSafeScriptPin(pin)) return;
    pinMode(pin, mode ? OUTPUT : INPUT);
  }
  int digitalReadSafe(int pin) override {
    if (!CardLogic2::isSafeScriptPin(pin)) return 0;
    return digitalRead(pin);
  }
  void digitalWriteSafe(int pin, int val) override {
    if (!CardLogic2::isSafeScriptPin(pin)) return;
    digitalWrite(pin, val ? HIGH : LOW);
  }
  void pwmWriteSafe(int pin, int duty) override {
    if (!CardLogic2::isSafeScriptPin(pin)) return;
    if (duty < 0) duty = 0; if (duty > 255) duty = 255;
    analogWrite(pin, duty);
  }

  std::string httpGet(const std::string& url) override {
    if (!wifiOk()) return "";
    if (url.compare(0, 7, "http://") != 0 && url.compare(0, 8, "https://") != 0) return "";
    HTTPClient http;
    WiFiClientSecure sec;
    WiFiClient plain;
    http.setTimeout(4000);
    bool ok = false;
    if (url.compare(0, 8, "https://") == 0) {
      sec.setInsecure();
      ok = http.begin(sec, url.c_str());
    } else {
      ok = http.begin(plain, url.c_str());
    }
    if (!ok) return "";
    int code = http.GET();
    std::string body;
    if (code == 200) {
      String payload = http.getString();
      if (payload.length() > 4096) payload = payload.substring(0, 4096);
      body = payload.c_str();
    }
    http.end();
    return body;
  }
};

class ScriptApp : public AppBase {
public:
  ScriptApp(const String& appDir, const CardApp::AppManifest& m)
      : _appDir(appDir), _manifest(m), _useInline(false) {}

  ScriptApp(const String& appName, const String& source, uint32_t perms)
      : _appDir(""), _inlineSource(source), _useInline(true) {
    CardApp::initManifest(_manifest);
    _manifest.name = appName.c_str();
    _manifest.type = "script";
    _manifest.permissions = perms;
  }

  const char* title() const override { return _manifest.name.c_str(); }
  bool wantsEsc() const override { return true; }
  bool wantsTextInput() const override { return false; }

  void onEnter() override {
    _host.appDir = _appDir;
    _host.perms = _manifest.permissions;
    _host.exitRequested = false;
    _host.in = nullptr;
    _engine.setOpLimit(25000);
    std::string src;
    if (_useInline) {
      src = _inlineSource.c_str();
    } else {
      fs::FS* fs = STO.defaultFs();
      if (!fs) { _loadErr = L3("Stockage indisponible", "Storage unavailable", "Archivio non disp."); return; }
      if (_manifest.entry.empty()) { _loadErr = L3("Point d'entree absent", "Missing entry point", "Entry point mancante"); return; }
      if (ESP.getFreeHeap() < 28000) { _loadErr = L3("Memoire insuffisante", "Low memory", "Memoria insufficiente"); return; }
      String path = _appDir + "/" + String(_manifest.entry.c_str());
      String raw = STO.readFile(fs, path, 24576);
      if (raw.length() == 0) {
        _loadErr = L3("Script vide ou introuvable", "Script empty or missing", "Script vuoto o assente");
        return;
      }
      src.assign(raw.c_str(), raw.length());
      raw = "";
    }
    _engine.load(src, &_host); // Engine::load() appelle deja on_start() si present
  }

  void onExit() override {
    if (!_engine.hasError() && _engine.hasHook("on_exit")) {
      _engine.callHook("on_exit");
    }
    _engine.reset();
  }

  void onUpdate(const InputState& in) override {
    if (_loadErr.length() > 0 || _engine.hasError()) {
      drawError();
      return;
    }
    _host.in = &in;
    if (_engine.hasHook("on_update")) _engine.callHook("on_update");
    if (_host.exitRequested) { finished = true; return; }
    if (!_engine.hasError() && _engine.hasHook("on_draw")) {
      _engine.callHook("on_draw");
    }
    if (_engine.hasError()) drawError();
  }

private:
  String _appDir;
  String _inlineSource;
  bool _useInline;
  String _loadErr;
  CardApp::AppManifest _manifest;
  CardScriptHost _host;
  CardScript::Engine _engine;

  void drawError() {
    const Theme& t = th();
    clearBg();
    cardOutlined(8, CONTENT_Y + 8, scrW() - 16, scrH() - CONTENT_Y - 20,
                 t.surfaceContainer, t.danger, Shape::CARD);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.danger);
    CANVAS->drawString(L3("Erreur CardScript", "CardScript Error", "Errore CardScript"), 16, CONTENT_Y + 16);
    CANVAS->setTextColor(t.text);
    char buf[40];
    if (_loadErr.length() > 0) {
      truncateText(_loadErr.c_str(), scrW() - 36, buf, sizeof(buf));
      CANVAS->drawString(buf, 16, CONTENT_Y + 34);
    } else {
      char lbuf[24];
      snprintf(lbuf, sizeof(lbuf), L3("Ligne %d", "Line %d", "Riga %d"), _engine.errorLine());
      CANVAS->drawString(lbuf, 16, CONTENT_Y + 34);
      truncateText(_engine.error().c_str(), scrW() - 36, buf, sizeof(buf));
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(buf, 16, CONTENT_Y + 50);
    }
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(L3("ESC = quitter", "ESC = exit", "ESC = esci"), 16, scrH() - 26);
  }
};

AppBase* createScriptApp(const String& appDir, const CardApp::AppManifest& manifest) {
  return new ScriptApp(appDir, manifest);
}

AppBase* createScriptAppFromSource(const String& appName, const String& source, uint32_t perms) {
  return new ScriptApp(appName, source, perms);
}
