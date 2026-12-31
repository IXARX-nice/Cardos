#include "apps/apps.h"
#include "core/ui.h"
#include "core/storage.h"
#include "core/system.h"
#include "core/audio.h"
#include "ui/submenu.h"
#include <WiFi.h>
#include <vector>
#include <map>
#include <stdio.h>

// Scanner Wi-Fi ASYNCHRONE (zero freeze) avec spinner anime, RSSI/canal/chiffrement,
// connexion et memorisation sur SD/LittleFS (/system/wifi.txt).
class WifiApp : public AppBase {
public:
  const char* title() const override { return "Wi-Fi"; }
  bool wantsEsc() const override { return !_prompt.active && !_connecting && !_ctxMenu.active(); }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    if (!SYS.s.wifiOn) SYS.setWifi(true);
    loadKnown();
    startAsyncScan();
    _ctxMenu.configure("Wi-Fi", "Actions", _ctxInfo, 1, _ctxActs, 3);
    _ctxMenu.setSplitWidth(96);
  }

  void onExit() override {
    if (_scanning) {
      WiFi.scanDelete();
      _scanning = false;
    }
    _nets.clear();
  }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      bool done = _prompt.update(in);
      draw();
      if (done) {
        if (!_prompt.cancelled) startConnect(_prompt.value);
      } else {
        _prompt.draw();
      }
      return;
    }

    if (_ctxMenu.isOpen()) {
      SubMenuResult r = _ctxMenu.update(in);
      draw();
      _ctxMenu.draw();
      if (r.event == SubMenuEvent::ActionActivated) {
        int a = r.actionIdx;
        _ctxMenu.close();
        if (a == 0 && !_nets.empty()) triggerConnect();
        else if (a == 1) startAsyncScan();
        else if (a == 2 && WiFi.status() == WL_CONNECTED) {
          WiFi.disconnect(true);
          toast("Deconnecte");
        }
      }
      return;
    }

    if (_scanning) {
      pollAsyncScan();
      if (in.pEsc) {
        WiFi.scanDelete();
        _scanning = false;
        finished = true;
        AudioFX::back();
        return;
      }
      draw();
      return;
    }

    if (_connecting) {
      updateConnecting();
      if (in.pEsc) {
        WiFi.disconnect(true);
        _connecting = false;
        toast("Connexion annulee");
        AudioFX::back();
      }
      draw();
      return;
    }

    int n = (int)_nets.size();
    if (in.pDown && _sel < n - 1) { _sel++; AudioFX::navTick(); }
    if (in.pUp && _sel > 0) { _sel--; AudioFX::navTick(); }
    if (in.pressed('r')) startAsyncScan();
    if (in.pPaneSwitch) {
      _ctxInfo[0] = {n > 0 ? _nets[_sel].ssid.c_str() : "Wi-Fi",
                     WiFi.status() == WL_CONNECTED ? "Connecte" : "Non connecte",
                     "m", nullptr, 3, false, 0.f, 0};
      _ctxMenu.setItems(_ctxInfo, 1);
      _ctxMenu.open(0);
      _ctxMenu.setPane(1);
      return;
    }
    if (in.pEnter && n > 0) triggerConnect();
    if (in.pressed('x') && WiFi.status() == WL_CONNECTED) {
      WiFi.disconnect(true);
      toast("Deconnecte");
      AudioFX::back();
    }
    draw();
  }

private:
  struct Net {
    String ssid;
    int32_t rssi = -127;
    uint8_t ch = 0;
    wifi_auth_mode_t enc = WIFI_AUTH_OPEN;
  };
  std::vector<Net> _nets;
  int _sel = 0, _scroll = 0;
  bool _scanning = false;
  uint32_t _scanStartMs = 0;
  bool _connecting = false;
  uint32_t _connectStart = 0;
  String _pendingSsid, _pendingPass;
  TextPrompt _prompt;
  std::map<String, String> _known;
  SubMenu _ctxMenu;
  SubMenuItem _ctxInfo[1] = {{"Wi-Fi", "Actions reseau", "m", nullptr, 3, false, 0.f, 0}};
  static const SubMenuItem _ctxActs[3];

  void triggerConnect() {
    if (_nets.empty() || _sel < 0 || _sel >= (int)_nets.size()) return;
    const Net& net = _nets[_sel];
    if (net.enc == WIFI_AUTH_OPEN) startConnect("");
    else _prompt.open("Cle " + net.ssid, _known[net.ssid], true, 63);
  }

  void loadKnown() {
    _known.clear();
    fs::FS* fs = STO.defaultFs();
    String data = STO.readFile(fs, String(DIR_SYSTEM) + "/wifi.txt", 8192);
    int i = 0;
    while (i < (int)data.length()) {
      int nl = data.indexOf('\n', i);
      String line = (nl < 0) ? data.substring(i) : data.substring(i, nl);
      line.trim();
      int tab = line.indexOf('\t');
      if (tab > 0) _known[line.substring(0, tab)] = line.substring(tab + 1);
      if (nl < 0) break;
      i = nl + 1;
    }
  }

  void saveKnown(const String& ssid, const String& pass) {
    if (pass.length() == 0) return;
    _known[ssid] = pass;
    String out;
    for (auto& kv : _known) out += kv.first + "\t" + kv.second + "\n";
    STO.writeFile(STO.defaultFs(), String(DIR_SYSTEM) + "/wifi.txt", out);
  }

  void startAsyncScan() {
    if (!SYS.s.wifiOn) SYS.setWifi(true);
    WiFi.scanDelete();
    int res = WiFi.scanNetworks(true, false); // async = true (ZERO FREEZE)
    if (res == WIFI_SCAN_FAILED) {
      _scanning = false;
      toast("Scan impossible");
      AudioFX::err();
    } else {
      _scanning = true;
      _scanStartMs = millis();
    }
  }

  void pollAsyncScan() {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) {
      if (millis() - _scanStartMs > 12000) {
        WiFi.scanDelete();
        _scanning = false;
        toast("Timeout scan Wi-Fi");
      }
      return;
    }
    _scanning = false;
    _nets.clear();
    if (n > 0) {
      for (int i = 0; i < n; i++) {
        Net net;
        net.ssid = WiFi.SSID(i);
        net.rssi = WiFi.RSSI(i);
        net.ch = (uint8_t)WiFi.channel(i);
        net.enc = (wifi_auth_mode_t)WiFi.encryptionType(i);
        if (net.ssid.length()) _nets.push_back(net);
      }
      WiFi.scanDelete();
      for (size_t i = 0; i < _nets.size(); i++)
        for (size_t j = i + 1; j < _nets.size(); j++)
          if (_nets[j].rssi > _nets[i].rssi) { Net tmp = _nets[i]; _nets[i] = _nets[j]; _nets[j] = tmp; }
    } else {
      WiFi.scanDelete();
    }
    if (_nets.empty() || _sel >= (int)_nets.size()) _sel = 0;
    _scroll = 0;
    toast(String(_nets.size()) + " reseaux trouves", 1400);
  }

  void startConnect(const String& pass) {
    if (_nets.empty()) return;
    _pendingSsid = _nets[_sel].ssid;
    _pendingPass = pass;
    WiFi.disconnect(true);
    delay(40);
    WiFi.begin(_pendingSsid.c_str(), pass.length() ? pass.c_str() : nullptr);
    _connecting = true;
    _connectStart = millis();
    AudioFX::click();
  }

  void updateConnecting() {
    wl_status_t st = WiFi.status();
    if (st == WL_CONNECTED) {
      _connecting = false;
      saveKnown(_pendingSsid, _pendingPass);
      if (SYS.syncNtp(3000)) toast("Connecte + NTP OK");
      else toast("IP: " + WiFi.localIP().toString());
      AudioFX::ok();
    } else if (millis() - _connectStart > 12000 || st == WL_CONNECT_FAILED || st == WL_NO_SSID_AVAIL) {
      _connecting = false;
      toast("Echec connexion");
      AudioFX::err();
    }
  }

  void draw() {
    const Theme& t = th();
    if (_scanning) {
      drawScanSpinner(scrW() / 2, 54, 13, t.primary, t.surfaceContainerHighest, millis());
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString("Scan Wi-Fi...", scrW() / 2, 82);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      char ebuf[24];
      snprintf(ebuf, sizeof(ebuf), "%us — ESC annuler", (unsigned)((millis() - _scanStartMs) / 1000));
      CANVAS->drawString(ebuf, scrW() / 2, 100);
      CANVAS->setTextDatum(top_left);
      return;
    }

    if (_connecting) {
      drawScanSpinner(scrW() / 2, 46, 12, t.primary, t.surfaceContainerHighest, millis());
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(middle_center);
      char sbuf[32];
      truncateText(_pendingSsid.c_str(), scrW() - 24, sbuf, sizeof(sbuf));
      CANVAS->drawString(sbuf, scrW() / 2, 72);
      CANVAS->setTextDatum(top_left);
      progressBar(32, 90, scrW() - 64, 6, (millis() - _connectStart) / 12000.f, t.primary);
      return;
    }

    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(WiFi.status() == WL_CONNECTED ? t.ok : t.sub);
    CANVAS->setTextDatum(top_left);
    String head = WiFi.status() == WL_CONNECTED
                      ? ("OK: " + WiFi.SSID() + " " + WiFi.localIP().toString())
                      : (String(_nets.size()) + " reseaux  (r:scan  m:menu)");
    char hbuf[44];
    truncateText(head.c_str(), scrW() - 12, hbuf, sizeof(hbuf));
    CANVAS->drawString(hbuf, 6, CONTENT_Y + 1);

    std::vector<String> labels;
    labels.reserve(_nets.size() + 1);
    for (auto& net : _nets) {
      char buf[64];
      const char* enc = net.enc == WIFI_AUTH_OPEN ? "OPEN"
                        : net.enc == WIFI_AUTH_WPA2_PSK ? "WPA2"
                        : net.enc == WIFI_AUTH_WPA3_PSK ? "WPA3"
                        : net.enc == WIFI_AUTH_WPA_WPA2_PSK ? "WPA" : "WEP";
      snprintf(buf, sizeof(buf), "%s  %ddBm c%d %s", net.ssid.c_str(), (int)net.rssi, net.ch, enc);
      labels.push_back(buf);
    }
    if (labels.empty()) labels.push_back("(aucun reseau — r:scanner)");
    int y0 = CONTENT_Y + 13;
    _scroll = drawMenuList(4, y0, scrW() - 34, 13, labels, _sel, _scroll, t.primaryContainer, 14);

    int rows = (scrH() - y0 - 14) / 13;
    for (int i = 0; i < rows && _scroll + i < (int)_nets.size(); i++) {
      int yy = y0 + i * 13 + 3;
      float fr = (_nets[_scroll + i].rssi + 100) / 70.f;
      if (fr < 0) fr = 0; if (fr > 1) fr = 1;
      uint32_t col = fr > 0.6f ? t.ok : fr > 0.3f ? t.amber : t.danger;
      progressBar(scrW() - 26, yy + 2, 20, 4, fr, col);
    }

    CANVAS->drawFastHLine(0, scrH() - 13, scrW(), t.outlineVariant);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(middle_left);
    CANVAS->drawString("ENT:Conn  r:Scan  x:Deco  m:Menu", 6, scrH() - 6);
    CANVAS->setTextDatum(top_left);
  }
};

const SubMenuItem WifiApp::_ctxActs[3] = {
  {"Connecter",   "Rejoindre ce reseau", "ENT", nullptr, 0, false, 0.f, 0},
  {"Scanner",     "Actualiser la liste", "r",   nullptr, 0, false, 0.f, 0},
  {"Deconnecter", "Couper la session",   "x",   nullptr, 0, false, 0.f, 0xFF7B72},
};

AppBase* createWifiApp() { return new WifiApp(); }
