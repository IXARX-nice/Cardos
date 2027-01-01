#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/audio.h"
#include "core/wifi_mgr.h"
#include "core/storage.h"
#include "core/system.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <esp_now.h>
#include <SD.h>
#include <stdio.h>
#include <vector>

// Buffer reception ESP-NOW (statique et borne)
static String s_enMsgs[8];
static int s_enCount = 0;
static volatile bool s_enDirty = false;
static const uint8_t BROADCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

static void onEspNowRecv(const uint8_t* mac, const uint8_t* data, int len) {
  if (!data || len <= 0) return;
  char msg[65];
  int n = (len > 64) ? 64 : len;
  memcpy(msg, data, (size_t)n);
  msg[n] = '\0';
  char tag[10];
  snprintf(tag, sizeof(tag), "%02X%02X: ", mac[4], mac[5]);
  String line = String(tag) + String(msg);
  if (s_enCount < 8) {
    s_enMsgs[s_enCount++] = line;
  } else {
    for (int i = 0; i < 7; i++) s_enMsgs[i] = s_enMsgs[i + 1];
    s_enMsgs[7] = line;
  }
  s_enDirty = true;
}

static bool parseMac(const String& s, uint8_t out[6]) {
  int vals[6];
  if (sscanf(s.c_str(), "%x:%x:%x:%x:%x:%x", &vals[0], &vals[1], &vals[2], &vals[3], &vals[4], &vals[5]) != 6) return false;
  for (int i = 0; i < 6; i++) out[i] = (uint8_t)vals[i];
  return true;
}

static bool sendWol(const String& macStr) {
  uint8_t mac[6];
  if (!parseMac(macStr, mac)) return false;
  uint8_t pkt[102];
  memset(pkt, 0xFF, 6);
  for (int i = 0; i < 16; i++) memcpy(pkt + 6 + i * 6, mac, 6);
  WiFiUDP udp;
  IPAddress bcast = WiFi.localIP();
  bcast[3] = 255;
  if (!udp.beginPacket(bcast, 9)) return false;
  udp.write(pkt, sizeof(pkt));
  return udp.endPacket() == 1;
}

// Minimal MQTT 3.1.1 CONNECT + PUBLISH (QoS 0, zero lib externe)
static bool mqttPublishTcp(const String& host, uint16_t port, const String& topic, const String& payload) {
  WiFiClient c;
  if (!c.connect(host.c_str(), port, 4000)) return false;
  // CONNECT packet
  uint8_t conn[64];
  int cp = 0;
  conn[cp++] = 0x10;
  uint8_t cidLen = 8;
  conn[cp++] = (uint8_t)(10 + 2 + cidLen);
  conn[cp++] = 0; conn[cp++] = 4; conn[cp++] = 'M'; conn[cp++] = 'Q'; conn[cp++] = 'T'; conn[cp++] = 'T';
  conn[cp++] = 4; // v3.1.1
  conn[cp++] = 0x02; // clean session
  conn[cp++] = 0; conn[cp++] = 30; // keepalive
  conn[cp++] = 0; conn[cp++] = cidLen;
  memcpy(conn + cp, "CardOSv2", cidLen); cp += cidLen;
  c.write(conn, (size_t)cp);
  delay(80);
  // PUBLISH packet
  int tl = topic.length(), pl = payload.length();
  if (tl + pl + 4 > 120) { c.stop(); return false; }
  uint8_t pub[128];
  int pp = 0;
  pub[pp++] = 0x30;
  pub[pp++] = (uint8_t)(2 + tl + pl);
  pub[pp++] = (uint8_t)(tl >> 8); pub[pp++] = (uint8_t)(tl & 0xFF);
  memcpy(pub + pp, topic.c_str(), (size_t)tl); pp += tl;
  memcpy(pub + pp, payload.c_str(), (size_t)pl); pp += pl;
  c.write(pub, (size_t)pp);
  c.flush();
  c.stop();
  return true;
}

class NetProApp : public AppBase {
public:
  const char* title() const override { return L3("Net Pro", "Net Pro", "Net Pro"); }
  bool wantsEsc() const override { return !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    _tab = 0;
    _enInit = false;
    _wolMac = STO.sdOk && SD.exists(FILE_WOL) ? STO.readFile(&SD, FILE_WOL, 32) : String("AA:BB:CC:DD:EE:FF");
    _wolMac.trim();
    _httpUrl = "https://httpbin.org/get";
    _httpRes = "";
    _mqttHost = "192.168.1.10";
    _mqttTopic = "cardos/cmd";
    _mqttMsg = "hello";
    _weatherLat = "43.70"; // Nice default
    _weatherLon = "7.26";
    _weatherRes = "";
  }

  void onExit() override {
    if (_enInit) { esp_now_deinit(); _enInit = false; }
  }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      if (_prompt.update(in) && !_prompt.cancelled) {
        String v = _prompt.value; v.trim();
        if (_pKind == 1 && v.length() > 0) sendEspNow(v);
        else if (_pKind == 2 && v.length() > 0) {
          _wolMac = v;
          if (STO.sdOk) { SD.mkdir(DIR_SYSTEM); STO.writeFile(&SD, FILE_WOL, _wolMac); }
        } else if (_pKind == 3 && v.length() > 0) { _httpUrl = v; }
        else if (_pKind == 4 && v.length() > 0) { _mqttHost = v; }
        else if (_pKind == 5 && v.length() > 0) { _mqttTopic = v; }
        else if (_pKind == 6 && v.length() > 0) { _mqttMsg = v; }
      }
      draw();
      _prompt.draw();
      return;
    }

    if (in.pTab || in.pShiftTab) {
      _tab = (_tab + (in.pTab ? 1 : 4)) % 5;
      AudioFX::tabSwitch();
    }

    if (_tab == 0) { // ESP-NOW Chat
      if (!_enInit) initEspNow();
      if (s_enDirty) { s_enDirty = false; if (!SYS.s.dnd) AudioFX::notify(); }
      if (in.pEnter) { _pKind = 1; _prompt.open(L3("Message ESP-NOW", "ESP-NOW message", "Messaggio ESP-NOW"), "", false, 60); }
    } else if (_tab == 1) { // WoL
      if (in.pressed('e')) { _pKind = 2; _prompt.open("MAC (AA:BB:CC:DD:EE:FF)", _wolMac, false, 18); }
      if (in.pEnter) {
        if (!WIFI_MGR.isConnected()) toast(L3("Wi-Fi requis", "Wi-Fi required", "Wi-Fi richiesto"));
        else if (sendWol(_wolMac)) { toast(L3("Paquet WoL envoye !", "WoL packet sent!", "Pacchetto WoL inviato!")); AudioFX::ok(); }
        else { toast(L3("MAC invalide", "Invalid MAC", "MAC non valido")); AudioFX::err(); }
      }
    } else if (_tab == 2) { // HTTP GET tester
      if (in.pressed('e')) { _pKind = 3; _prompt.open("URL HTTP(S)", _httpUrl, false, 120); }
      if (in.pEnter) runHttpGet();
    } else if (_tab == 3) { // MQTT Publish
      if (in.pressed('h')) { _pKind = 4; _prompt.open(L3("Broker IP", "Broker IP", "IP Broker"), _mqttHost, false, 32); }
      if (in.pressed('t')) { _pKind = 5; _prompt.open("Topic MQTT", _mqttTopic, false, 48); }
      if (in.pressed('m')) { _pKind = 6; _prompt.open("Payload", _mqttMsg, false, 48); }
      if (in.pEnter) {
        if (!WIFI_MGR.isConnected()) toast(L3("Wi-Fi requis", "Wi-Fi required", "Wi-Fi richiesto"));
        else if (mqttPublishTcp(_mqttHost, 1883, _mqttTopic, _mqttMsg)) { toast(L3("MQTT publie !", "MQTT published!", "MQTT pubblicato!")); AudioFX::ok(); }
        else { toast(L3("MQTT echec", "MQTT failed", "MQTT fallito")); AudioFX::err(); }
      }
    } else if (_tab == 4) { // Open-Meteo Weather
      if (in.pEnter || in.pressed('r')) fetchWeather();
    }
    draw();
  }

private:
  int _tab = 0, _pKind = 0;
  bool _enInit = false;
  String _wolMac, _httpUrl, _httpRes, _mqttHost, _mqttTopic, _mqttMsg;
  String _weatherLat, _weatherLon, _weatherRes;
  TextPrompt _prompt;

  void initEspNow() {
    WiFi.mode(WIFI_STA);
    if (esp_now_init() == ESP_OK) {
      esp_now_register_recv_cb(onEspNowRecv);
      esp_now_peer_info_t peer = {};
      memcpy(peer.peer_addr, BROADCAST_MAC, 6);
      peer.channel = 0;
      peer.encrypt = false;
      esp_now_add_peer(&peer);
      _enInit = true;
    }
  }

  void sendEspNow(const String& msg) {
    if (!_enInit) initEspNow();
    if (!_enInit) { toast(L3("ESP-NOW KO", "ESP-NOW failed", "ESP-NOW fallito")); return; }
    esp_now_send(BROADCAST_MAC, (const uint8_t*)msg.c_str(), msg.length());
    String line = String(L3("Moi: ", "Me: ", "Io: ")) + msg;
    if (s_enCount < 8) s_enMsgs[s_enCount++] = line;
    else { for (int i = 0; i < 7; i++) s_enMsgs[i] = s_enMsgs[i + 1]; s_enMsgs[7] = line; }
    AudioFX::ok();
  }

  void runHttpGet() {
    if (!WIFI_MGR.isConnected()) { _httpRes = L3("Wi-Fi non connecte", "Wi-Fi disconnected", "Wi-Fi disconnesso"); return; }
    uint32_t t0 = millis();
    HTTPClient http;
    WiFiClientSecure sc;
    bool ok = false;
    if (_httpUrl.startsWith("https://")) { sc.setInsecure(); ok = http.begin(sc, _httpUrl); }
    else ok = http.begin(_httpUrl);
    if (!ok) { _httpRes = L3("URL invalide", "Invalid URL", "URL invalido"); return; }
    http.setTimeout(6000);
    int code = http.GET();
    uint32_t ms = millis() - t0;
    String body = (code > 0) ? http.getString().substring(0, 140) : String("");
    http.end();
    body.replace("\n", " "); body.replace("\r", "");
    _httpRes = "HTTP " + String(code) + " (" + String(ms) + "ms)\n" + body;
    if (code >= 200 && code < 300) AudioFX::ok(); else AudioFX::err();
  }

  void fetchWeather() {
    if (!WIFI_MGR.isConnected()) { _weatherRes = L3("Wi-Fi non connecte", "Wi-Fi disconnected", "Wi-Fi disconnesso"); return; }
    String url = "https://api.open-meteo.com/v1/forecast?latitude=" + _weatherLat +
                 "&longitude=" + _weatherLon + "&current_weather=true";
    WiFiClientSecure sc; sc.setInsecure();
    HTTPClient http; http.setTimeout(7000);
    if (!http.begin(sc, url)) { _weatherRes = L3("Erreur HTTPS", "HTTPS error", "Errore HTTPS"); return; }
    int code = http.GET();
    if (code != 200) { _weatherRes = "HTTP " + String(code); http.end(); return; }
    String j = http.getString();
    http.end();
    int cw = j.indexOf("\"current_weather\":");
    if (cw < 0) cw = 0;
    auto grabNum = [&](const char* key) -> String {
      int k = j.indexOf(String("\"") + key + "\":", cw);
      if (k < 0) return "--";
      int p = k + strlen(key) + 3;
      String out;
      while (p < (int)j.length() && ((j[p] >= '0' && j[p] <= '9') || j[p] == '.' || j[p] == '-')) out += j[p++];
      return out;
    };
    _weatherRes = grabNum("temperature") + " C  |  " + grabNum("windspeed") + " km/h";
    AudioFX::ok();
  }

  void draw() {
    const Theme& t = th();
    const char* TABS[5] = {"P2P", "WoL", "HTTP", "MQTT", L3("Meteo", "Wx", "Meteo")};
    drawTabBar(TABS, 5, _tab);
    int y0 = CONTENT_Y + 21;

    if (_tab == 0) {
      CANVAS->setFont(&fonts::Font0);
      int y = y0 + 2;
      if (s_enCount == 0) {
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(L3("Chat ESP-NOW hors ligne (ch.1)", "Offline ESP-NOW chat (ch.1)", "Chat ESP-NOW offline (can.1)"), 8, y + 18);
      } else {
        for (int i = 0; i < s_enCount && y < scrH() - 16; i++) {
          CANVAS->setTextColor(s_enMsgs[i].startsWith(L3("Moi:", "Me:", "Io:")) ? t.primary : t.text);
          char cb[40]; truncateText(s_enMsgs[i].c_str(), scrW() - 14, cb, sizeof(cb));
          CANVAS->drawString(cb, 8, y);
          y += 10;
        }
      }
      drawFooterBar(L3("ENT:Ecrire  Tab:Onglet", "ENT:Write  Tab:Tab", "ENT:Scrivi  Tab:Sch."));
    } else if (_tab == 1) {
      cardOutlined(10, y0 + 6, scrW() - 20, 56, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(t.primary);
      CANVAS->drawString("Wake-on-LAN", scrW() / 2, y0 + 22);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(_wolMac.c_str(), scrW() / 2, y0 + 44);
      CANVAS->setTextDatum(top_left);
      drawFooterBar(L3("ENT:Reveiller  e:MAC  Tab:Onglet", "ENT:Wake  e:MAC  Tab:Tab", "ENT:Sveglia  e:MAC  Tab:Sch."));
    } else if (_tab == 2) {
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.primary);
      char ub[42]; truncateText(_httpUrl.c_str(), scrW() - 14, ub, sizeof(ub));
      CANVAS->drawString(ub, 8, y0 + 2);
      CANVAS->setTextColor(t.text);
      int pos = 0, y = y0 + 16;
      while (pos < (int)_httpRes.length() && y < scrH() - 16) {
        int nl = _httpRes.indexOf('\n', pos);
        String ln = (nl < 0) ? _httpRes.substring(pos) : _httpRes.substring(pos, nl);
        char lb[44]; truncateText(ln.c_str(), scrW() - 14, lb, sizeof(lb));
        CANVAS->drawString(lb, 8, y);
        y += 10;
        if (nl < 0) break;
        pos = nl + 1;
      }
      drawFooterBar(L3("ENT:GET  e:URL  Tab:Onglet", "ENT:GET  e:URL  Tab:Tab", "ENT:GET  e:URL  Tab:Sch."));
    } else if (_tab == 3) {
      cardOutlined(8, y0 + 4, scrW() - 16, 62, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString((String("Host: ") + _mqttHost + ":1883").c_str(), 14, y0 + 14);
      CANVAS->drawString((String("Topic: ") + _mqttTopic).c_str(), 14, y0 + 30);
      CANVAS->setTextColor(t.primary);
      CANVAS->drawString((String("Msg: ") + _mqttMsg).c_str(), 14, y0 + 46);
      drawFooterBar(L3("ENT:Pub  h:Host t:Topic m:Msg", "ENT:Pub  h:Host t:Topic m:Msg", "ENT:Pub  h:Host t:Topic m:Msg"));
    } else {
      cardOutlined(10, y0 + 6, scrW() - 20, 56, t.surfaceContainer, t.primary, Shape::CARD);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.primary);
      CANVAS->drawString("Open-Meteo", scrW() / 2, y0 + 22);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(_weatherRes.length() ? _weatherRes.c_str() : L3("ENT pour charger", "ENT to fetch", "ENT per caricare"), scrW() / 2, y0 + 44);
      CANVAS->setTextDatum(top_left);
      drawFooterBar(L3("ENT/r:Actualiser  Tab:Onglet", "ENT/r:Refresh  Tab:Tab", "ENT/r:Aggiorna  Tab:Sch."));
    }
  }
};

AppBase* createNetProApp() { return new NetProApp(); }
