#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include "core/system.h"
#include <WiFi.h>
#include <lwip/sockets.h>
#include <vector>

// Analyseur reseau : infos IP, ping TCP mesure, scanner de ports, decouverte LAN.
// Les sondes TCP utilisent l'API sockets lwip avec timeout court (non destructif).
static bool tcpProbe(const String& ip, uint16_t port, uint16_t timeoutMs, uint32_t* elapsedMs) {
  int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0) return false;
  struct timeval tv;
  tv.tv_sec = timeoutMs / 1000;
  tv.tv_usec = (timeoutMs % 1000) * 1000;
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  addr.sin_addr.s_addr = inet_addr(ip.c_str());
  uint32_t t0 = millis();
  int r = connect(fd, (struct sockaddr*)&addr, sizeof(addr));
  uint32_t dt = millis() - t0;
  close(fd);
  if (elapsedMs) *elapsedMs = dt;
  return r == 0;
}

class NetToolsApp : public AppBase {
public:
  const char* title() const override { return "NetTools"; }
  bool wantsEsc() const override { return !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      bool done = _prompt.update(in);
      draw();
      if (done) {
        if (!_prompt.cancelled) {
          _target = _prompt.value;
          _target.trim();
        }
      } else {
        _prompt.draw();
      }
      return;
    }
    if (in.pTab) { _tab = (_tab + 1) % 4; AudioFX::tabSwitch(); }
    else if (in.pShiftTab) { _tab = (_tab + 3) % 4; AudioFX::tabSwitch(); }
    switch (_tab) {
      case 1: updatePing(in); break;
      case 2: updatePorts(in); break;
      case 3: updateLan(in); break;
      default: break;
    }
    if (in.pressed('e') && _tab > 0) _prompt.open("Cible (IP)", _target, false, 15);
    if (in.pEnter && _tab == 1 && !_pingRunning) { _pingRunning = true; _pingCount = 0; _pingOk = 0; _pingSamples.clear(); }
    if (in.pEnter && _tab == 2 && !_portRunning) startPortScan();
    if (in.pEnter && _tab == 3 && !_lanRunning) startLanScan();
    draw();
  }

private:
  int _tab = 0; // 0 infos 1 ping 2 ports 3 LAN
  String _target = "";
  TextPrompt _prompt;
  // ping
  bool _pingRunning = false;
  int _pingCount = 0, _pingOk = 0;
  uint32_t _pingLast = 0, _pingMin = 0xFFFFFFFF, _pingMax = 0, _pingSum = 0;
  std::vector<uint32_t> _pingSamples;
  // ports
  bool _portRunning = false;
  std::vector<uint16_t> _portsToScan;
  size_t _portIdx = 0;
  std::vector<uint16_t> _portsOpen;
  // LAN
  bool _lanRunning = false;
  IPAddress _lanBase;
  int _lanNext = 1, _lanEnd = 64;
  std::vector<String> _lanFound;

  String targetOrGateway() {
    if (_target.length()) return _target;
    return WiFi.gatewayIP().toString();
  }

  void updatePing(const InputState& in) {
    if (in.pDel || in.pBackspace) { _pingRunning = false; _pingSamples.clear(); _pingCount = _pingOk = 0; }
    if (!_pingRunning) return;
    if (millis() - _pingLast < 300) return;
    _pingLast = millis();
    uint32_t dt = 0;
    bool ok = tcpProbe(targetOrGateway(), 53, 800, &dt);
    if (ok) {
      _pingOk++;
      if (dt < _pingMin) _pingMin = dt;
      if (dt > _pingMax) _pingMax = dt;
      _pingSum += dt;
      _pingSamples.push_back(dt);
      if (_pingSamples.size() > 40) _pingSamples.erase(_pingSamples.begin());
    }
    _pingCount++;
    if (_pingCount >= 20) { _pingRunning = false; AudioFX::ok(); }
    (void)in;
  }

  void startPortScan() {
    _portsToScan = {21, 22, 23, 25, 53, 80, 110, 143, 443, 445, 1883, 3306, 8080, 8443, 8883};
    _portsOpen.clear();
    _portIdx = 0;
    _portRunning = true;
  }
  void updatePorts(const InputState& in) {
    if (in.pBackspace) { _portRunning = false; return; }
    if (!_portRunning) return;
    // 2 ports par frame pour garder l'UI responsive
    for (int k = 0; k < 2 && _portIdx < _portsToScan.size(); k++, _portIdx++) {
      uint16_t p = _portsToScan[_portIdx];
      if (tcpProbe(targetOrGateway(), p, 250, nullptr)) _portsOpen.push_back(p);
    }
    if (_portIdx >= _portsToScan.size()) {
      _portRunning = false;
      AudioFX::ok();
      toast(String(_portsOpen.size()) + " ports ouverts");
    }
  }

  void startLanScan() {
    _lanFound.clear();
    _lanBase = WiFi.gatewayIP();
    _lanNext = 1;
    _lanEnd = 64;
    _lanRunning = true;
  }
  void updateLan(const InputState& in) {
    if (in.pBackspace) { _lanRunning = false; return; }
    if (!_lanRunning) return;
    for (int k = 0; k < 3 && _lanNext <= _lanEnd; k++, _lanNext++) {
      IPAddress ip = _lanBase;
      ip[3] = (uint8_t)_lanNext;
      String s = ip.toString();
      if (tcpProbe(s, 80, 120, nullptr) || tcpProbe(s, 443, 120, nullptr)) _lanFound.push_back(s);
    }
    if (_lanNext > _lanEnd) {
      _lanRunning = false;
      AudioFX::ok();
      toast(String(_lanFound.size()) + " hote(s) trouve(s)");
    }
  }

  void drawTabs() {
    static const char* names[4] = {"Infos", "Ping", "Ports", "LAN"};
    drawTabBar(names, 4, _tab);
  }

  void drawLines(const std::vector<String>& lines) {
    const Theme& t = th();
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.text);
    CANVAS->setTextDatum(top_left);
    int y = CONTENT_Y + 22;
    for (auto& l : lines) {
      if (y > scrH() - 14) break;
      CANVAS->drawString(l, 8, y);
      y += 11;
    }
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(_tab == 0 ? "Tab = onglet suivant" : "Entree = lancer  e = cible  Tab = onglet", 8, scrH() - 11);
    CANVAS->setTextDatum(top_left);
    (void)t;
  }

  void draw() {
    drawTabs();
    if (_tab == 0) {
      std::vector<String> lines;
      if (WiFi.status() == WL_CONNECTED) {
        char mac[20];
        uint8_t m[6];
        WiFi.macAddress(m);
        snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
        lines = {
          "SSID: " + WiFi.SSID(),
          "IP: " + WiFi.localIP().toString(),
          "Passerelle: " + WiFi.gatewayIP().toString(),
          "Masque: " + WiFi.subnetMask().toString(),
          "DNS: " + WiFi.dnsIP().toString(),
          "MAC: " + String(mac),
          "RSSI: " + String(WiFi.RSSI()) + " dBm  Canal " + String(WiFi.channel()),
        };
      } else {
        lines = {"Non connecte au Wi-Fi.", "Ouvrez l'app Wi-Fi pour vous connecter."};
      }
      drawLines(lines);
    } else if (_tab == 1) {
      std::vector<String> lines;
      lines.push_back("Cible: " + targetOrGateway() + " (TCP/53)");
      if (_pingCount == 0) lines.push_back("Entree pour demarrer (20 sondes)");
      else {
        lines.push_back("Envoyes: " + String(_pingCount) + "  OK: " + String(_pingOk));
        if (_pingOk) {
          lines.push_back("Min: " + String(_pingMin) + " ms  Max: " + String(_pingMax) + " ms");
          lines.push_back("Moy: " + String(_pingSum / _pingOk) + " ms");
        }
      }
      drawLines(lines);
      // Graphique de latence
      const Theme& t = th();
      int gx = 8, gy = scrH() - 34, gw = scrW() - 16, gh = 20;
      CANVAS->fillRoundRect(gx, gy, gw, gh, 6, t.surface);
      uint32_t mx = 1;
      for (auto v : _pingSamples) if (v > mx) mx = v;
      int n = (int)_pingSamples.size();
      for (int i = 0; i < n; i++) {
        int bw = gw / 40;
        int bh = (int)(_pingSamples[i] * (gh - 4) / (float)mx);
        if (bh < 1) bh = 1;
        CANVAS->fillRect(gx + i * bw, gy + gh - bh, max(1, bw - 1), bh, t.accent);
      }
    } else if (_tab == 2) {
      std::vector<String> lines;
      lines.push_back("Cible: " + targetOrGateway());
      if (_portRunning) lines.push_back("Scan " + String(_portIdx) + "/" + String(_portsToScan.size()) + "...");
      else lines.push_back("Entree pour scanner 15 ports courants");
      lines.push_back("Ouverts: " + (String)(_portsOpen.empty() ? "aucun" : ""));
      for (auto p : _portsOpen) lines.push_back("  port " + String(p) + " OUVERT");
      drawLines(lines);
    } else {
      std::vector<String> lines;
      lines.push_back("Sous-reseau: " + String(WiFi.gatewayIP().toString()));
      if (_lanRunning) lines.push_back("Scan .1-.64: " + String(_lanNext) + "/64");
      else lines.push_back("Entree pour decouvrir (80/443)");
      for (auto& s : _lanFound) lines.push_back("  hote " + s);
      drawLines(lines);
    }
  }
};

AppBase* createNetToolsApp() { return new NetToolsApp(); }
