#include "apps/apps.h"
#include "core/ui.h"
#include "core/storage.h"
#include "core/audio.h"
#include "core/system.h"
#include "ui/submenu.h"
#include <WiFi.h>
#include <vector>
#include <map>
#include <stdio.h>

// Scanner Wi-Fi : RSSI/canal/chiffrement, connexion + mots de passe sur SD.
// Touches sans conflit WASD : r = rescanner, x = deconnecter, m = menu actions.
class WifiApp : public AppBase {
public:
  const char* title() const override { return "Wi-Fi"; }
  bool wantsEsc() const override { return !_prompt.active && !_connecting && !_ctxMenu.active(); }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    if (!SYS.s.wifiOn) SYS.setWifi(true);
    loadKnown();
    _needScan = true;
    _ctxMenu.configure("Wi-Fi", "Actions", _ctxInfo, 1, _ctxActs, 3);
    _ctxMenu.setSplitWidth(96);
  }
  void onExit() override {
    WiFi.scanDelete();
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
        else if (a == 1) _needScan = true;
        else if (a == 2 && WiFi.status() == WL_CONNECTED) {
          WiFi.disconnect(true);
          toast("Deconnecte");
        }
      }
      return;
    }
    if (_needScan) {
      doScan();
      _needScan = false;
    }
    if (_connecting) {
      updateConnecting();
      draw();
      return;
    }
    int n = (int)_nets.size();
    if (in.pDown && _sel < n - 1) { _sel++; AudioFX::navTick(); }
    if (in.pUp && _sel > 0) { _sel--; AudioFX::navTick(); }
    if (in.pressed('r')) _needScan = true;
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
    uint8_t bssid[6] = {0};
  };
  std::vector<Net> _nets;
  int _sel = 0, _scroll = 0;
  bool _needScan = false;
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

  void doScan() {
    int n = WiFi.scanNetworks(false, false);
    _nets.clear();
    for (int i = 0; i < n; i++) {
      Net net;
      net.ssid = WiFi.SSID(i);
      net.rssi = WiFi.RSSI(i);
      net.ch = WiFi.channel(i);
      net.enc = (wifi_auth_mode_t)WiFi.encryptionType(i);
      uint8_t* b = WiFi.BSSID(i);
      if (b) memcpy(net.bssid, b, 6);
      if (net.ssid.length()) _nets.push_back(net);
    }
    WiFi.scanDelete(); // libere la RAM de scan (important sans PSRAM)
    for (size_t i = 0; i < _nets.size(); i++)
      for (size_t j = i + 1; j < _nets.size(); j++)
        if (_nets[j].rssi > _nets[i].rssi) { Net t = _nets[i]; _nets[i] = _nets[j]; _nets[j] = t; }
    if (_nets.empty() || _sel >= (int)_nets.size()) _sel = 0;
    _scroll = 0;
    toast(String(_nets.size()) + " reseaux trouves");
  }

  void startConnect(const String& pass) {
    if (_nets.empty()) return;
    _pendingSsid = _nets[_sel].ssid;
    _pendingPass = pass;
    WiFi.disconnect(true);
    delay(50);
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
    if (_connecting) {
      drawScanSpinner(scrW() / 2, 46, 12, t.primary, t.surfaceContainerHighest, millis());
      CANVAS->setTextFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(middle_center);
      char sbuf[32];
      truncateText(_pendingSsid.c_str(), scrW() - 24, sbuf, sizeof(sbuf));
      CANVAS->drawString(sbuf, scrW() / 2, 72);
      CANVAS->setTextDatum(top_left);
      progressBar(32, 90, scrW() - 64, 6, (millis() - _connectStart) / 12000.f, t.primary);
      return;
    }
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(WiFi.status() == WL_CONNECTED ? t.ok : t.sub);
    CANVAS->setTextDatum(top_left);
    String head = WiFi.status() == WL_CONNECTED
                      ? ("OK: " + WiFi.SSID() + " " + WiFi.localIP().toString())
                      : (String(_nets.size()) + " reseaux  (r:scanner  m:actions)");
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
    CANVAS->setTextFont(&fonts::Font2);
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
