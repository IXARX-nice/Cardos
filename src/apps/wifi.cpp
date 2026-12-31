#include "apps/apps.h"
#include "core/ui.h"
#include "core/storage.h"
#include "core/audio.h"
#include "core/system.h"
#include <WiFi.h>
#include <vector>
#include <map>

// Scanner Wi-Fi : RSSI/canal/chiffrement, connexion + mots de passe sauvegardes sur SD.
class WifiApp : public AppBase {
public:
  const char* title() const override { return "Wi-Fi"; }
  bool wantsEsc() const override { return !_prompt.active && !_connecting; }

  void onEnter() override {
    if (!SYS.s.wifiOn) SYS.setWifi(true);
    loadKnown();
    _needScan = true;
  }
  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      if (_prompt.update(in) && !_prompt.cancelled) startConnect(_prompt.value);
      else if (_prompt.active) { _prompt.draw(); return; }
      if (!_prompt.active && _prompt.cancelled) { draw(); return; }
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
    if (in.pDown && _sel < n - 1) { _sel++; AudioFX::click(); }
    if (in.pUp && _sel > 0) { _sel--; AudioFX::click(); }
    if (in.pressed('s')) _needScan = true;
    if (in.pEnter && n > 0) {
      const Net& net = _nets[_sel];
      if (net.enc == WIFI_AUTH_OPEN) startConnect("");
      else _prompt.open("Mot de passe " + net.ssid, _known[net.ssid], true, 63);
    }
    if (in.pressed('d') && WiFi.status() == WL_CONNECTED) {
      WiFi.disconnect(true);
      toast("Deconnecte");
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
    // Tri par RSSI decroissant
    for (size_t i = 0; i < _nets.size(); i++)
      for (size_t j = i + 1; j < _nets.size(); j++)
        if (_nets[j].rssi > _nets[i].rssi) { Net t = _nets[i]; _nets[i] = _nets[j]; _nets[j] = t; }
    if (_sel >= (int)_nets.size()) _sel = 0;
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
      if (SYS.syncNtp(3000)) toast("Connecte + NTP synchronise");
      else toast("Connecte: " + WiFi.localIP().toString());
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
      CANVAS->setTextFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString("Connexion a " + _pendingSsid, scrW() / 2, 55);
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("..." , scrW() / 2, 72);
      CANVAS->setTextDatum(top_left);
      progressBar(30, 90, scrW() - 60, 8, (millis() - _connectStart) / 12000.f, t.accent);
      return;
    }
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(top_left);
    String head = WiFi.status() == WL_CONNECTED
                      ? ("Connecte: " + WiFi.SSID() + "  " + WiFi.localIP().toString())
                      : (String(_nets.size()) + " reseaux  (s=scanner)");
    CANVAS->drawString(head, 6, CONTENT_Y + 1);
    CANVAS->setTextDatum(top_left);

    std::vector<String> labels;
    for (auto& net : _nets) {
      char buf[64];
      const char* enc = net.enc == WIFI_AUTH_OPEN ? "ouvert"
                        : net.enc == WIFI_AUTH_WPA2_PSK ? "WPA2"
                        : net.enc == WIFI_AUTH_WPA3_PSK ? "WPA3"
                        : net.enc == WIFI_AUTH_WPA_WPA2_PSK ? "WPA" : "WEP?";
      snprintf(buf, sizeof(buf), "%s  %ddBm ch%d %s", net.ssid.c_str(), (int)net.rssi, net.ch, enc);
      labels.push_back(buf);
    }
    if (labels.empty()) labels.push_back("(aucun reseau)");
    int y0 = CONTENT_Y + 13;
    _scroll = drawMenuList(4, y0, scrW() - 34, 13, labels, _sel, _scroll, t.accentSoft);
    // Graphique RSSI a droite
    int rows = (scrH() - y0 - 12) / 13;
    for (int i = 0; i < rows && _scroll + i < (int)_nets.size(); i++) {
      int yy = y0 + i * 13 + 2;
      float fr = (_nets[_scroll + i].rssi + 100) / 70.f;
      if (fr < 0) fr = 0; if (fr > 1) fr = 1;
      uint32_t col = fr > 0.6f ? t.ok : fr > 0.3f ? t.amber : t.danger;
      progressBar(scrW() - 26, yy + 2, 20, 5, fr, col);
    }
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(bottom_left);
    CANVAS->drawString("Entree=Connecter d=Deconnecter s=Scanner", 6, scrH() - 2);
    CANVAS->setTextDatum(top_left);
  }
};

AppBase* createWifiApp() { return new WifiApp(); }
