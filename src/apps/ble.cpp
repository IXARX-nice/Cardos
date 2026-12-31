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
#include <stdio.h>

class BleApp : public AppBase {
public:
  const char* title() const override { return "Bluetooth"; }
  bool wantsTextInput() const override { return _mode == 2 && _hidStarted; }
  bool wantsEsc() const override { return true; }

  void onEnter() override {
    SYS.s.btOn = true;
    if (!BLEDevice::getInitialized()) BLEDevice::init("CardputerADV");
    startAsyncScan();
  }

  void onExit() override {
    stopScanWait();
    stopAdvertise();
    if (_hidStarted) {
      BLEDevice::deinit(false);
      _hidStarted = false;
      _hidConnected = false;
      _hid = nullptr;
      _inputReport = nullptr;
      SYS.s.btOn = false;
    }
    if (_serverCb) {
      delete _serverCb;
      _serverCb = nullptr;
    }
    _devs.clear();
    _scanTmp.clear();
  }

  void onUpdate(const InputState& in) override {
    if (_scanDone) {
      _scanDone = false;
      _scanning = false;
      _scanTask = nullptr;
      _devs = _scanTmp;
      _scanTmp.clear();
      for (size_t i = 0; i < _devs.size(); i++)
        for (size_t j = i + 1; j < _devs.size(); j++)
          if (_devs[j].rssi > _devs[i].rssi) { Dev t = _devs[i]; _devs[i] = _devs[j]; _devs[j] = t; }
      _scannedOnce = true;
      _sel = 0;
      _scroll = 0;
      toast(String(_devs.size()) + " appareils BLE", 1400);
      AudioFX::ok();
    }

    if (!(_mode == 2 && _hidStarted)) {
      if (in.pTab) { _mode = (_mode + 1) % 3; AudioFX::tabSwitch(); }
      else if (in.pShiftTab) { _mode = (_mode + 2) % 3; AudioFX::tabSwitch(); }
    }

    switch (_mode) {
      case 0: updateScan(in); break;
      case 1: updateBeacon(in); break;
      case 2: updateHid(in); break;
    }
    draw();
  }

private:
  int _mode = 0; // 0 scan 1 beacon 2 HID
  volatile bool _scanning = false;
  volatile bool _scanDone = false;
  volatile bool _cancelScan = false;
  uint32_t _scanStartMs = 0;
  TaskHandle_t _scanTask = nullptr;
  bool _scannedOnce = false;

  struct Dev { String name; int rssi = -127; String addr; };
  std::vector<Dev> _devs;
  std::vector<Dev> _scanTmp;
  int _sel = 0, _scroll = 0;

  bool _advertising = false;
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

  static float distM(int rssi) {
    float d = powf(10.f, (-59.f - rssi) / 20.f);
    if (d < 0.1f) d = 0.1f;
    if (d > 999.f) d = 999.f;
    return d;
  }

  static void scanTaskEntry(void* param) {
    BleApp* self = (BleApp*)param;
    BLEScan* scan = BLEDevice::getScan();
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);
    BLEScanResults results = scan->start(4, false);
    if (!self->_cancelScan) {
      self->_scanTmp.clear();
      int cnt = results.getCount();
      if (cnt > 48) cnt = 48;
      self->_scanTmp.reserve(cnt);
      for (int i = 0; i < cnt; i++) {
        BLEAdvertisedDevice d = results.getDevice(i);
        Dev dev;
        dev.name = d.getName().length() ? String(d.getName().c_str()) : String("(sans nom)");
        dev.rssi = d.getRSSI();
        dev.addr = String(d.getAddress().toString().c_str());
        self->_scanTmp.push_back(dev);
      }
    }
    scan->clearResults();
    self->_scanDone = true;
    self->_scanTask = nullptr;
    vTaskDelete(nullptr);
  }

  void startAsyncScan() {
    if (_scanning || _scanTask != nullptr) return;
    _cancelScan = false;
    _scanDone = false;
    _scanTmp.clear();
    _scanStartMs = millis();
    _scanning = true;
    BaseType_t ok = xTaskCreatePinnedToCore(scanTaskEntry, "ble_scan", 4096, this, 1, &_scanTask, 0);
    if (ok != pdPASS) {
      _scanning = false;
      _scanTask = nullptr;
      toast("Scan BLE indispo (RAM)");
      AudioFX::err();
    }
  }

  void stopScanWait() {
    if (!_scanning && _scanTask == nullptr) return;
    _cancelScan = true;
    BLEScan* scan = BLEDevice::getScan();
    if (scan) scan->stop();
    uint32_t t0 = millis();
    while (_scanTask != nullptr && millis() - t0 < 2000) {
      delay(15);
    }
    _scanning = false;
    _scanDone = false;
    _scanTask = nullptr;
  }

  void updateScan(const InputState& in) {
    if (_scanning) return;
    int n = (int)_devs.size();
    if (in.pDown && _sel < n - 1) { _sel++; AudioFX::navTick(); }
    if (in.pUp && _sel > 0) { _sel--; AudioFX::navTick(); }
    if (in.pEnter || in.pressed('r')) startAsyncScan();
  }

  void stopAdvertise() {
    if (_advertising) {
      if (_advRef) _advRef->stop();
      _advertising = false;
    }
  }

  void startBeacon() {
    stopScanWait();
    BLEAdvertising* adv = BLEDevice::getAdvertising();
    _advRef = adv;
    adv->stop();
    std::string mfg;
    mfg.push_back((char)0x4C); mfg.push_back((char)0x00);
    mfg.push_back(0x02); mfg.push_back(0x15);
    const uint8_t uuid[16] = {0x43,0x61,0x72,0x64,0x4F,0x53,0x2D,0x41,0x44,0x56,0x2D,0x42,0x45,0x41,0x43,0x4F};
    for (int i = 0; i < 16; i++) mfg.push_back((char)uuid[i]);
    mfg.push_back(0x00); mfg.push_back(0x01);
    mfg.push_back(0x00); mfg.push_back(0x01);
    mfg.push_back((char)0xC5);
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
      if (_advertising) { stopAdvertise(); toast("Beacon arrete"); AudioFX::back(); }
      else { startBeacon(); toast("iBeacon actif"); AudioFX::ok(); }
    }
  }

  static const uint8_t _reportMap[63];

  void startHid() {
    stopScanWait();
    BLEServer* server = BLEDevice::createServer();
    if (_serverCb) { delete _serverCb; _serverCb = nullptr; }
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
    adv->setAppearance(0x03C1);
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
      if (in.pEnter) { startHid(); toast("HID pret: appairez-le"); AudioFX::ok(); }
      return;
    }
    if (in.changed && _inputReport && _hidConnected) {
      uint8_t report[8] = {0, 0, 0, 0, 0, 0, 0, 0};
      report[0] = in.modifiers;
      for (int i = 0; i < in.hidCount && i < 6; i++) report[2 + i] = in.hid[i];
      _inputReport->setValue(report, 8);
      _inputReport->notify();
    }
    if (in.pDel) {
      stopAdvertise();
      BLEDevice::deinit(false);
      if (_serverCb) { delete _serverCb; _serverCb = nullptr; }
      _hid = nullptr; _inputReport = nullptr; _hidStarted = false; _hidConnected = false;
      BLEDevice::init("CardputerADV");
      toast("HID arrete");
      AudioFX::back();
    }
  }

  void draw() {
    const Theme& t = th();
    static const char* TABS[3] = {"Scan", "Beacon", "Clavier HID"};
    drawTabBar(TABS, 3, _mode);
    int y0 = CONTENT_Y + 21;
    if (_mode == 0) {
      if (_scanning) {
        drawScanSpinner(scrW() / 2, 68, 13, t.primary, t.surfaceContainerHighest, millis());
        CANVAS->setFont(&fonts::Font2);
        CANVAS->setTextColor(t.text);
        CANVAS->setTextDatum(middle_center);
        CANVAS->drawString("Scan BLE en cours...", scrW() / 2, 92);
        char ebuf[24];
        snprintf(ebuf, sizeof(ebuf), "%us / 4s", (unsigned)min(4u, (unsigned)((millis() - _scanStartMs) / 1000)));
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(ebuf, scrW() / 2, 106);
        CANVAS->setTextDatum(top_left);
        return;
      }
      std::vector<String> labels;
      labels.reserve(_devs.size() + 1);
      for (auto& d : _devs) {
        char buf[72];
        snprintf(buf, sizeof(buf), "%s %ddBm ~%.1fm", d.name.c_str(), d.rssi, distM(d.rssi));
        labels.push_back(buf);
      }
      if (!_scannedOnce) labels.push_back("ENT = lancer le scan");
      else if (labels.empty()) labels.push_back("(rien — ENT pour rescanner)");
      _scroll = drawMenuList(4, y0, scrW() - 8, 13, labels, _sel, _scroll, t.primaryContainer, 14);
      CANVAS->drawFastHLine(0, scrH() - 13, scrW(), t.outlineVariant);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->setTextDatum(middle_left);
      CANVAS->drawString("ENT/r:Scan  TAB:Onglet", 6, scrH() - 6);
      CANVAS->setTextDatum(top_left);
    } else if (_mode == 1) {
      if (_advertising) drawPulseDot(scrW() / 2, 54, 4, t.primary, millis());
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(_advertising ? t.primary : t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString(_advertising ? "iBeacon ACTIF" : "Beacon arrete", scrW() / 2, 72);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("CardOS-Bacon  |  ENT = Start/Stop", scrW() / 2, 94);
      CANVAS->setTextDatum(top_left);
    } else {
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(_hidConnected ? t.ok : t.text);
      CANVAS->setTextDatum(middle_center);
      if (!_hidStarted) {
        CANVAS->drawString("Clavier BLE HID", scrW() / 2, 58);
        CANVAS->setFont(&fonts::Font2);
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString("ENT = activer  puis appairez", scrW() / 2, 78);
        CANVAS->drawString("'Cardputer ADV KB'", scrW() / 2, 92);
      } else {
        CANVAS->drawString(_hidConnected ? "HID connecte : tapez !" : "Attente appairage...", scrW() / 2, 62);
        CANVAS->setFont(&fonts::Font2);
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString("Toutes touches transmises", scrW() / 2, 80);
        CANVAS->drawString("Fn+Del = arreter HID", scrW() / 2, 95);
      }
      CANVAS->setTextDatum(top_left);
    }
  }
};

const uint8_t BleApp::_reportMap[63] = {
  0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01,
  0x75, 0x01, 0x95, 0x08, 0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x01, 0x95, 0x05, 0x75, 0x01,
  0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02, 0x95, 0x01, 0x75, 0x03, 0x91, 0x01, 0x95, 0x06,
  0x75, 0x08, 0x15, 0x00, 0x25, 0x65, 0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00, 0xC0
};

AppBase* createBleApp() { return new BleApp(); }
