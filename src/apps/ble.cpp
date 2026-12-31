#include "apps/apps.h"
#include "core/ui.h"
#include "core/audio.h"
#include "core/system.h"
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEAdvertising.h>
#include <BLEHIDDevice.h>
#include <BLEUtils.h>
#include <vector>
#include <math.h>

// Bluetooth : scanner BLE (distance estimee par RSSI), beacon iBeacon educatif,
// et clavier HID sans fil (service HID 0x1812, rapport 8 octets) pour piloter un PC/tel.
class BleApp : public AppBase {
public:
  const char* title() const override { return "Bluetooth"; }
  bool fullScreenHid() const { return _mode == 2 && _hidStarted; }

  void onEnter() override {
    SYS.s.btOn = true;
    if (!BLEDevice::getInitialized()) BLEDevice::init("CardputerADV");
  }
  void onExit() override {
    stopAdvertise();
    if (_hidStarted) {
      stopAdvertise();
      BLEDevice::deinit(false);
      SYS.s.btOn = false;
      _hidStarted = false;
    }
  }

  void onUpdate(const InputState& in) override {
    if (_pendingScan) {
      _pendingScan = false;
      doScan();
    }
    if (in.pTab) { _mode = (_mode + 1) % 3; AudioFX::click(); }
    switch (_mode) {
      case 0: updateScan(in); break;
      case 1: updateBeacon(in); break;
      case 2: updateHid(in); break;
    }
    draw();
  }

private:
  int _mode = 0; // 0 scan 1 beacon 2 HID
  bool _pendingScan = false;
  bool _scannedOnce = false;
  struct Dev { String name; int rssi = -127; String addr; };
  std::vector<Dev> _devs;
  int _sel = 0, _scroll = 0;
  bool _advertising = false;
  // HID
  bool _hidStarted = false;
  bool _hidConnected = false;
  BLEHIDDevice* _hid = nullptr;
  BLECharacteristic* _inputReport = nullptr;
  BLEAdvertising* _advRef = nullptr;

  class ServerCb : public BLEServerCallbacks {
  public:
    BleApp* app = nullptr;
    void onConnect(BLEServer*) override { if (app) app->_hidConnected = true; }
    void onDisconnect(BLEServer*) override { if (app) app->_hidConnected = false; }
  };
  ServerCb* _serverCb = nullptr;

  float distM(int rssi) {
    // Modele log-distance, -59 dBm mesure a 1 m (valeur typique beacon)
    float d = powf(10.f, (-59.f - rssi) / 20.f);
    if (d < 0.1f) d = 0.1f;
    if (d > 999.f) d = 999.f;
    return d;
  }

  void doScan() {
    BLEScan* scan = BLEDevice::getScan();
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);
    BLEScanResults results = scan->start(5, false);
    _devs.clear();
    for (int i = 0; i < results.getCount(); i++) {
      BLEAdvertisedDevice d = results.getDevice(i);
      Dev dev;
      dev.name = d.getName().length() ? String(d.getName().c_str()) : String("(sans nom)");
      dev.rssi = d.getRSSI();
      dev.addr = String(d.getAddress().toString().c_str());
      _devs.push_back(dev);
    }
    // Tri par RSSI decroissant
    for (size_t i = 0; i < _devs.size(); i++)
      for (size_t j = i + 1; j < _devs.size(); j++)
        if (_devs[j].rssi > _devs[i].rssi) { Dev t = _devs[i]; _devs[i] = _devs[j]; _devs[j] = t; }
    _scannedOnce = true;
    _sel = 0; _scroll = 0;
    toast(String(_devs.size()) + " appareils BLE");
    AudioFX::ok();
  }

  void updateScan(const InputState& in) {
    int n = (int)_devs.size();
    if (in.pDown && _sel < n - 1) { _sel++; AudioFX::click(); }
    if (in.pUp && _sel > 0) { _sel--; AudioFX::click(); }
    if (in.pEnter) _pendingScan = true;
  }

  void stopAdvertise() {
    if (_advertising) {
      if (_advRef) _advRef->stop();
      _advertising = false;
    }
  }

  void startBeacon() {
    BLEAdvertising* adv = BLEDevice::getAdvertising();
    _advRef = adv;
    adv->stop();
    // iBeacon : 0x004C (Apple) + 0x0215 + UUID + major/minor + puissance mesuree
    std::string mfg;
    mfg.push_back((char)0x4C); mfg.push_back((char)0x00);
    mfg.push_back(0x02); mfg.push_back(0x15);
    // UUID CardOS : 43 61 72 64 4F 53 2D 41 44 56 2D 42 45 41 43 4F ("CardOS-ADV-BEACO")
    const uint8_t uuid[16] = {0x43,0x61,0x72,0x64,0x4F,0x53,0x2D,0x41,0x44,0x56,0x2D,0x42,0x45,0x41,0x43,0x4F};
    for (int i = 0; i < 16; i++) mfg.push_back((char)uuid[i]);
    mfg.push_back(0x00); mfg.push_back(0x01); // major
    mfg.push_back(0x00); mfg.push_back(0x01); // minor
    mfg.push_back((char)0xC5);                // -59 dBm a 1 m
    BLEAdvertisementData data;
    data.setName("CardOS-Bacon");
    data.setManufacturerData(mfg);
    adv->setAdvertisementData(data);
    adv->setScanResponse(true);
    adv->start();
    _advertising = true;
  }

  void updateBeacon(const InputState& in) {
    if (in.pEnter) {
      if (_advertising) { stopAdvertise(); toast("Beacon arrete"); }
      else { startBeacon(); toast("iBeacon CardOS-Bacon actif"); AudioFX::ok(); }
    }
  }

  static const uint8_t _reportMap[63];

  void startHid() {
    BLEServer* server = BLEDevice::createServer();
    _serverCb = new ServerCb();
    _serverCb->app = this;
    server->setCallbacks(_serverCb);
    _hid = new BLEHIDDevice(server);
    _hid->manufacturer()->setValue("M5Stack");
    _hid->pnp(0x01, 0x02E5, 0xABCD, 0x0110);
    _hid->hidInfo(0x00, 0x02);
    _hid->reportMap((uint8_t*)_reportMap, sizeof(_reportMap));
    _hid->startServices();
    _inputReport = _hid->inputReport(1);
    BLEAdvertising* adv = BLEDevice::getAdvertising();
    _advRef = adv;
    adv->setAppearance(0x03C1); // HID_KEYBOARD
    adv->addServiceUUID(BLEUUID((uint16_t)0x1812));
    adv->setScanResponse(true);
    adv->start();
    _advertising = true;
    _hid->setBatteryLevel(100);
    _hidStarted = true;
    SYS.s.btOn = true;
  }

  void updateHid(const InputState& in) {
    if (!_hidStarted) {
      if (in.pEnter) { startHid(); toast("Clavier HID pret: appairez-le"); AudioFX::ok(); }
      return;
    }
    if (in.changed && _inputReport && _hidConnected) {
      uint8_t report[8] = {0, 0, 0, 0, 0, 0, 0, 0};
      report[0] = in.modifiers;
      for (int i = 0; i < in.hidCount && i < 6; i++) report[2 + i] = in.hid[i];
      // Touches de navigation Fn+; , . / deja traduites dans ks.hid_keys
      _inputReport->setValue(report, 8);
      _inputReport->notify();
    }
    if (in.pDel) {
      stopAdvertise();
      BLEDevice::deinit(false);
      delete _serverCb; _serverCb = nullptr;
      _hid = nullptr; _inputReport = nullptr; _hidStarted = false;
      BLEDevice::init("CardputerADV"); // pret pour le scan
      toast("HID arrete");
    }
  }

  void drawTabs() {
    const char* names[3] = {"Scan", "Beacon", "Clavier HID"};
    int w = 72;
    for (int i = 0; i < 3; i++) chip(6 + i * (w + 4), CONTENT_Y + 1, w, 15, names[i], _mode == i);
  }

  void draw() {
    const Theme& t = th();
    drawTabs();
    int y0 = CONTENT_Y + 21;
    if (_mode == 0) {
      if (_pendingScan) {
        CANVAS->setTextFont(&fonts::FreeSans9pt7b);
        CANVAS->setTextColor(t.text);
        CANVAS->setTextDatum(middle_center);
        CANVAS->drawString("Scan BLE en cours (5 s)...", scrW() / 2, 70);
        CANVAS->setTextDatum(top_left);
        return;
      }
      std::vector<String> labels;
      for (auto& d : _devs) {
        char buf[72];
        snprintf(buf, sizeof(buf), "%s %ddBm ~%.1fm", d.name.c_str(), d.rssi, distM(d.rssi));
        labels.push_back(buf);
      }
      if (!_scannedOnce) labels.push_back("Entree = lancer le scan");
      else if (labels.empty()) labels.push_back("(rien — Entree pour rescanner)");
      _scroll = drawMenuList(4, y0, scrW() - 8, 13, labels, _sel, _scroll, t.accentSoft);
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->setTextDatum(bottom_left);
      CANVAS->drawString("Distance estimee via RSSI (modele -59 dBm/1m)", 6, scrH() - 2);
      CANVAS->setTextDatum(top_left);
    } else if (_mode == 1) {
      CANVAS->setTextFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString(_advertising ? "iBeacon EN COURS" : "Beacon arrete", scrW() / 2, 55);
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("Nom: CardOS-Bacon (usage educatif)", scrW() / 2, 72);
      CANVAS->drawString("Entree = demarrer / arreter", scrW() / 2, 90);
      CANVAS->setTextDatum(top_left);
      if (_advertising) {
        float p = 0.5f + 0.5f * sinf(millis() / 300.f);
        CANVAS->fillCircle(scrW() / 2, 45, 3 + (int)(p * 4), t.accent);
      }
    } else {
      CANVAS->setTextFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(middle_center);
      if (!_hidStarted) {
        CANVAS->drawString("Clavier Bluetooth HID", scrW() / 2, 50);
        CANVAS->setTextFont(&fonts::Font2);
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString("Entree = activer le clavier", scrW() / 2, 68);
        CANVAS->drawString("puis appairez 'Cardputer ADV KB'", scrW() / 2, 82);
      } else {
        CANVAS->drawString(_hidConnected ? "HID connecte : tapez !" : "HID en attente d'appairage...", scrW() / 2, 55);
        CANVAS->setTextFont(&fonts::Font2);
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString("Toutes les touches sont transmises", scrW() / 2, 72);
        CANVAS->drawString("Del = arreter le clavier HID", scrW() / 2, 88);
      }
      CANVAS->setTextDatum(top_left);
    }
  }
};

// Descripteur HID clavier standard (8 octets : modificateurs, reserve, 6 touches)
const uint8_t BleApp::_reportMap[63] = {
  0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01,
  0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x01, 0x95, 0x05, 0x75, 0x01,
  0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02, 0x95, 0x01, 0x75, 0x03, 0x91, 0x01, 0x95, 0x06,
  0x75, 0x08, 0x15, 0x00, 0x25, 0x65, 0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00, 0xC0
};

AppBase* createBleApp() { return new BleApp(); }
