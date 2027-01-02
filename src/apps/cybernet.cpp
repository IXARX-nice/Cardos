#include "apps/apps.h"
#include "config.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/cyberdeck.h"
#include "core/wifi_mgr.h"
#include "core/storage.h"
#include "core/audio.h"
#include <SD.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <stdio.h>
#include <vector>

class CyberNetApp : public AppBase {
public:
  const char* title() const override { return "Cyber Net"; }
  bool wantsEsc() const override { return !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active || (_tab == 1 && _tcp.connected()); }

  void onEnter() override {
    _tab = 0;
    loadSocks();
    draw();
  }

  void onExit() override {
    if (_tcp.connected()) _tcp.stop();
  }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      if (_prompt.update(in)) {
        if (!_prompt.cancelled && _prompt.value.length() > 0) {
          String v = _prompt.value;
          switch (_promptMode) {
            case 1: _host = v; break;
            case 2: { int p = v.toInt(); if (p > 0 && p < 65536) _port = p; break; }
            case 3: _scanHost = v; break;
            case 4: _socksHost = v; STO.writeFile(&SD, FILE_SOCKS5, _socksHost + ":" + String(_socksPort)); break;
            case 5: { int p = v.toInt(); if (p > 0 && p < 65536) _socksPort = p; STO.writeFile(&SD, FILE_SOCKS5, _socksHost + ":" + String(_socksPort)); break; }
            default: break;
          }
        }
        _promptMode = 0;
      }
      draw();
      return;
    }

    if (in.pTab) { _tab = (_tab + 1) % 5; AudioFX::tabSwitch(); }
    if (in.pShiftTab) { _tab = (_tab + 4) % 5; AudioFX::tabSwitch(); }

    if (_tab == 0) updatePcap(in);
    else if (_tab == 1) updateTelnet(in);
    else if (_tab == 2) updateDns(in);
    else if (_tab == 3) updatePorts(in);
    else updateSocks(in);

    draw();
  }

private:
  int _tab = 0;
  TextPrompt _prompt;
  int _promptMode = 0;

  mutable WiFiClient _tcp;
  String _host = "192.168.1.1";
  int _port = 23;
  std::vector<String> _termLines;
  String _termIn;

  struct PortRes { int port; bool open; String banner; };
  std::vector<PortRes> _scanRes;
  String _scanHost = "192.168.1.1";
  bool _scanning = false;
  int _scanIdx = 0;
  static constexpr int N_PORTS = 11;

  String _socksHost = "192.168.1.10";
  int _socksPort = 1080;
  String _socksStatus;

  void openPrompt(int mode, const char* lbl, const String& init, int maxLen = 40) {
    _promptMode = mode;
    _prompt.open(lbl, init, false, maxLen);
  }

  void loadSocks() {
    if (!STO.sdOk || !SD.exists(FILE_SOCKS5)) return;
    String txt = STO.readFile(&SD, FILE_SOCKS5, 128);
    txt.trim();
    int col = txt.indexOf(':');
    if (col > 0) {
      _socksHost = txt.substring(0, col);
      int p = txt.substring(col + 1).toInt();
      if (p > 0 && p < 65536) _socksPort = p;
    }
  }

  void pushTerm(const String& s) {
    _termLines.push_back(s);
    while (_termLines.size() > 30) _termLines.erase(_termLines.begin());
  }

  void updatePcap(const InputState& in) {
    if (in.pEnter) {
      if (PassivePcap::running()) { PassivePcap::stop(); AudioFX::back(); }
      else {
        if (!PassivePcap::start(PassivePcap::hopEnabled())) { toast(L3("SD requise", "SD required", "SD richiesta"), 1600); AudioFX::err(); }
        else AudioFX::ok();
      }
    }
    if (in.pressed('h')) { PassivePcap::setHop(!PassivePcap::hopEnabled()); AudioFX::click(); }
  }

  void updateTelnet(const InputState& in) {
    if (_tcp.connected()) {
      while (_tcp.available()) {
        char c = (char)_tcp.read();
        if (c == '\r') continue;
        if (c == '\n') { pushTerm(_termIn); _termIn = ""; }
        else if (c >= 32 && c < 127 && _termIn.length() < 38) _termIn += c;
      }
      if (in.ctrl && in.pressed('c')) { uint8_t b = 3; _tcp.write(&b, 1); AudioFX::click(); }
      else if (in.ctrl && in.pressed('q')) { _tcp.stop(); pushTerm(L3("[Deconnecte]", "[Disconnected]", "[Disconnesso]")); }
      else if (in.pEnter) { _tcp.print(_termIn + "\r\n"); pushTerm("> " + _termIn); _termIn = ""; }
      else if (in.pBackspace && _termIn.length() > 0) _termIn.remove(_termIn.length() - 1);
      else {
        for (size_t i = 0; i < in.chars.length(); i++) {
          char c = in.chars[i];
          if (c >= 32 && c < 127 && _termIn.length() < 36) _termIn += c;
        }
      }
    } else {
      if (in.pressed('h')) openPrompt(1, L3("Hote TCP/Telnet", "TCP/Telnet host", "Host TCP/Telnet"), _host, 48);
      if (in.pressed('p')) openPrompt(2, L3("Port", "Port", "Porta"), String(_port), 6);
      if (in.pEnter) {
        if (!WIFI_MGR.isConnected()) { toast(L3("Wi-Fi requis", "Wi-Fi required", "Wi-Fi richiesto"), 1500); return; }
        pushTerm(String(L3("Connexion ", "Connecting ", "Connessione ")) + _host + ":" + String(_port));
        if (_tcp.connect(_host.c_str(), (uint16_t)_port, 3000)) { pushTerm(L3("[Connecte]", "[Connected]", "[Connesso]")); AudioFX::ok(); }
        else { pushTerm(L3("[Echec]", "[Failed]", "[Fallito]")); AudioFX::err(); }
      }
    }
  }

  void updateDns(const InputState& in) {
    if (in.pEnter) {
      if (DnsSinkhole::running()) { DnsSinkhole::stop(); AudioFX::back(); }
      else {
        if (!DnsSinkhole::start()) { toast(L3("Wi-Fi requis", "Wi-Fi required", "Wi-Fi richiesto"), 1600); AudioFX::err(); }
        else AudioFX::ok();
      }
    }
    if (in.pressed('r')) { DnsSinkhole::reloadRules(); AudioFX::click(); toast(L3("Regles rechargees", "Rules reloaded", "Regole ricaricate"), 1200); }
  }

  void updatePorts(const InputState& in) {
    static const int PORTS[N_PORTS] = {21, 22, 23, 53, 80, 123, 443, 1883, 3000, 8080, 8443};
    if (in.pressed('h')) openPrompt(3, L3("Cible LAN", "LAN target", "Target LAN"), _scanHost, 40);
    if (in.pEnter && !_scanning) {
      if (!WIFI_MGR.isConnected()) { toast(L3("Wi-Fi requis", "Wi-Fi required", "Wi-Fi richiesto"), 1500); return; }
      _scanRes.clear();
      _scanIdx = 0;
      _scanning = true;
      AudioFX::click();
    }
    if (in.pressed('s') && !_scanRes.empty() && STO.sdOk) {
      String csv = "host,port,open,banner\n";
      for (const auto& pr : _scanRes) {
        csv += _scanHost + "," + String(pr.port) + "," + (pr.open ? "1" : "0") + ",\"" + pr.banner + "\"\n";
      }
      if (STO.writeFile(&SD, String(DIR_NOTES) + "/scan.csv", csv)) {
        toast(L3("Exporte scan.csv", "Saved scan.csv", "Salvato scan.csv"), 1500);
        AudioFX::ok();
      }
    }
    if (_scanning) {
      int pt = PORTS[_scanIdx];
      WiFiClient c;
      bool ok = c.connect(_scanHost.c_str(), (uint16_t)pt, 320);
      String bn;
      if (ok) {
        uint32_t t0 = millis();
        while (millis() - t0 < 180 && !c.available()) delay(10);
        while (c.available() && bn.length() < 22) {
          char ch = (char)c.read();
          if (ch >= 32 && ch < 127) bn += ch;
        }
        c.stop();
      }
      _scanRes.push_back({pt, ok, bn});
      _scanIdx++;
      if (_scanIdx >= N_PORTS) { _scanning = false; AudioFX::notify(); }
    }
  }

  void updateSocks(const InputState& in) {
    if (in.pressed('h')) openPrompt(4, "SOCKS5 Host", _socksHost, 40);
    if (in.pressed('p')) openPrompt(5, "SOCKS5 Port", String(_socksPort), 6);
    if (in.pEnter) {
      if (!WIFI_MGR.isConnected()) { toast(L3("Wi-Fi requis", "Wi-Fi required", "Wi-Fi richiesto"), 1500); return; }
      WiFiClient c;
      if (c.connect(_socksHost.c_str(), (uint16_t)_socksPort, 2000)) {
        uint8_t hello[3] = {0x05, 0x01, 0x00};
        c.write(hello, 3);
        uint32_t t0 = millis();
        while (millis() - t0 < 500 && c.available() < 2) delay(10);
        if (c.available() >= 2) {
          uint8_t v = (uint8_t)c.read();
          uint8_t m = (uint8_t)c.read();
          _socksStatus = (v == 5 && m == 0) ? "SOCKS5 OK (no-auth)" : ("SOCKS5 " + String(v) + "/" + String(m));
          AudioFX::ok();
        } else {
          _socksStatus = L3("TCP OK, pas de SOCKS", "TCP OK, no SOCKS", "TCP OK, no SOCKS");
        }
        c.stop();
      } else {
        _socksStatus = L3("Injoignable", "Unreachable", "Irraggiungibile");
        AudioFX::err();
      }
    }
  }

  void draw() {
    const Theme& t = th();
    clearBg();
    const char* tabs[5] = {"PCAP", "Telnet", "DNS", L3("Ports", "Ports", "Porte"), "SOCKS5"};
    drawTabBar(tabs, 5, _tab);
    int y = CONTENT_Y + 20;

    if (_tab == 0) {
      bool run = PassivePcap::running();
      cardOutlined(6, y, scrW() - 12, 34, t.surfaceContainer, run ? t.ok : t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(run ? t.ok : t.sub);
      char ln1[44];
      snprintf(ln1, sizeof(ln1), "%s  CH:%u  Hop:%s",
               run ? L3("CAPTURE PASSIVE", "PASSIVE CAPTURE", "CATTURA PASSIVA") : L3("ARRETE", "STOPPED", "FERMO"),
               PassivePcap::currentChannel(), PassivePcap::hopEnabled() ? "ON" : "OFF");
      CANVAS->drawString(ln1, 12, y + 6);
      CANVAS->setTextColor(t.text);
      snprintf(ln1, sizeof(ln1), "Pkts:%lu  %lu KB  #%lu",
               (unsigned long)PassivePcap::packetCount(),
               (unsigned long)(PassivePcap::bytesWritten() / 1024u),
               (unsigned long)PassivePcap::fileIndex());
      CANVAS->drawString(ln1, 12, y + 19);
      auto top = PassivePcap::topSsids();
      int sy = y + 39;
      for (size_t i = 0; i < top.size() && i < 3; i++) {
        char b[42];
        snprintf(b, sizeof(b), "%-16.16s %ddBm x%lu", top[i].ssid, top[i].rssi, (unsigned long)top[i].seen);
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(b, 8, sy);
        sy += 11;
      }
      drawFooterBar(L3("ENT:Start/Stop  H:Hop  Tab:Ong.", "ENT:Start/Stop  H:Hop  Tab:Tab", "ENT:Avvia/Stop  H:Hop  Tab:Sch."));
    } else if (_tab == 1) {
      CANVAS->setFont(&fonts::Font0);
      if (!_tcp.connected()) {
        CANVAS->setTextColor(t.primary);
        CANVAS->drawString(_host + ":" + String(_port), 8, y + 2);
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(L3("TCP/Telnet (SSH lourd differe)", "TCP/Telnet (full SSH deferred)", "TCP/Telnet (SSH rimandato)"), 8, y + 14);
        int sy = y + 28;
        for (size_t i = (_termLines.size() > 4 ? _termLines.size() - 4 : 0); i < _termLines.size(); i++) {
          CANVAS->setTextColor(t.text);
          CANVAS->drawString(_termLines[i].substring(0, 36), 8, sy);
          sy += 11;
        }
        drawFooterBar(L3("ENT:Conn  H:Hote  P:Port", "ENT:Conn  H:Host  P:Port", "ENT:Conn  H:Host  P:Porta"));
      } else {
        int sy = y;
        for (size_t i = (_termLines.size() > 5 ? _termLines.size() - 5 : 0); i < _termLines.size(); i++) {
          CANVAS->setTextColor(t.text);
          CANVAS->drawString(_termLines[i].substring(0, 38), 6, sy);
          sy += 10;
        }
        CANVAS->fillRect(4, scrH() - 28, scrW() - 8, 12, t.surfaceContainerLowest);
        CANVAS->setTextColor(t.primary);
        CANVAS->drawString("> " + _termIn, 6, scrH() - 26);
        drawFooterBar(L3("ENT:Envoi  Ctrl+Q:Quitter", "ENT:Send  Ctrl+Q:Quit", "ENT:Invia  Ctrl+Q:Esci"));
      }
    } else if (_tab == 2) {
      bool run = DnsSinkhole::running();
      cardOutlined(6, y, scrW() - 12, 46, t.surfaceContainer, run ? t.ok : t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(run ? t.ok : t.sub);
      CANVAS->drawString(run ? "UDP:53 ON" : "UDP:53 OFF", 12, y + 7);
      CANVAS->setTextColor(t.text);
      char b[42];
      snprintf(b, sizeof(b), L3("Bloq:%lu  OK:%lu  Regles:%u", "Blk:%lu  OK:%lu  Rules:%u", "Bloc:%lu  OK:%lu  Reg:%u"),
               (unsigned long)DnsSinkhole::blockedCount(),
               (unsigned long)DnsSinkhole::allowedCount(),
               (unsigned)DnsSinkhole::ruleCount());
      CANVAS->drawString(b, 12, y + 20);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(String(L3("Dernier: ", "Last: ", "Ultimo: ")) + DnsSinkhole::lastDomain().substring(0, 24), 12, y + 32);
      CANVAS->drawString(FILE_DNSBLOCK, 10, y + 54);
      drawFooterBar(L3("ENT:Start/Stop  R:Recharger", "ENT:Start/Stop  R:Reload", "ENT:Avvia/Stop  R:Ricarica"));
    } else if (_tab == 3) {
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.primary);
      CANVAS->drawString(_scanHost + (_scanning ? " ..." : ""), 8, y);
      int sy = y + 12, openShown = 0;
      for (const auto& pr : _scanRes) {
        if (!pr.open) continue;
        char b[42];
        snprintf(b, sizeof(b), "%d OPEN  %.22s", pr.port, pr.banner.c_str());
        CANVAS->setTextColor(t.ok);
        CANVAS->drawString(b, 8, sy);
        sy += 11;
        if (++openShown >= 5) break;
      }
      if (!_scanning && openShown == 0 && !_scanRes.empty()) {
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(L3("Aucun port ouvert", "No open ports", "Nessuna porta aperta"), 8, y + 16);
      }
      drawFooterBar(L3("ENT:Scan  H:Cible  S:CSV", "ENT:Scan  H:Target  S:CSV", "ENT:Scan  H:Target  S:CSV"));
    } else {
      cardOutlined(6, y, scrW() - 12, 46, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(String("SOCKS5: ") + _socksHost + ":" + String(_socksPort), 12, y + 8);
      CANVAS->setTextColor(t.primary);
      CANVAS->drawString(_socksStatus.length() ? _socksStatus : String(L3("ENT pour tester", "Press ENT to probe", "ENT per test")), 12, y + 22);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(L3("WireGuard differe (Flash)", "WireGuard deferred (Flash)", "WireGuard rimandato (Flash)"), 12, y + 34);
      drawFooterBar(L3("ENT:Tester  H:Hote  P:Port", "ENT:Probe  H:Host  P:Port", "ENT:Test  H:Host  P:Porta"));
    }

    if (_prompt.active) _prompt.draw();
  }
};

AppBase* createCyberNetApp() { return new CyberNetApp(); }
