#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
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
  bool wantsEsc() const override { return !_inspect; }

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
      toast(String(_devs.size()) + L3(" appareils BLE", " BLE devices", " disp. BLE"), 1400);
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

  struct Dev { String name; int rssi = -127; String addr; String mfgHex; String svcUuid; };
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
        dev.name = d.getName().length() ? String(d.getName().c_str()) : String(L3("(sans nom)", "(no name)", "(senza nome)"));
        dev.rssi = d.getRSSI();
        dev.addr = String(d.getAddress().toString().c_str());
        if (d.haveManufacturerData()) {
          std::string md = d.getManufacturerData();
          char hx[4];
          for (size_t k = 0; k < md.size() && k < 8; k++) {
            snprintf(hx, sizeof(hx), "%02X", (uint8_t)md[k]);
            dev.mfgHex += hx;
          }
        }
        if (d.haveServiceUUID()) dev.svcUuid = String(d.getServiceUUID().toString().c_str()).substring(0, 18);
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
      toast(L3("Scan BLE indispo (RAM)", "BLE scan unavail. (RAM)", "Scan BLE non disp. (RAM)"));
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

  bool _inspect = false;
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
    if (in.pressed('i') && !_devs.empty()) { _inspect = !_inspect; AudioFX::click(); }
      if (_inspect && in.pEsc) { _inspect = false; return; }
      if (in.pEnter) {
      if (_advertising) { stopAdvertise(); toast(L3("Beacon arrete", "Beacon stopped", "Beacon fermato")); AudioFX::back(); }
      else { startBeacon(); toast(L3("iBeacon actif", "iBeacon active", "iBeacon attivo")); AudioFX::ok(); }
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
      if (in.pEnter) { startHid(); toast(L3("HID pret: appairez-le", "HID ready: pair now", "HID pronto: abbina")); AudioFX::ok(); }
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
      toast(L3("HID arrete", "HID stopped", "HID fermato"));
      AudioFX::back();
    }
  }

  void draw() {
    const Theme& t = th();
    const char* TABS[3] = {"Scan", "Beacon", L3("Clavier HID", "HID Keybd", "Tast. HID")};
    drawTabBar(TABS, 3, _mode);
    int y0 = CONTENT_Y + 21;
    if (_mode == 0) {
      if (_scanning) {
        drawScanSpinner(scrW() / 2, 68, 13, t.primary, t.surfaceContainerHighest, millis());
        CANVAS->setFont(&fonts::Font2);
        CANVAS->setTextColor(t.text);
        CANVAS->setTextDatum(middle_center);
        CANVAS->drawString(L3("Scan BLE en cours...", "Scanning BLE...", "Scansione BLE..."), scrW() / 2, 92);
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
      if (!_scannedOnce) labels.push_back(L3("ENT = lancer le scan", "ENT = start scan", "ENT = avvia scan"));
      else if (labels.empty()) labels.push_back(L3("(rien - ENT pour rescanner)", "(none - ENT to rescan)", "(nulla - ENT riscansiona)"));
      if (_inspect && !_devs.empty() && _sel < (int)_devs.size()) {
        const Dev& dv = _devs[(size_t)_sel];
        cardOutlined(8, y0 + 2, scrW() - 16, 72, t.surfaceContainer, t.primary, Shape::CARD);
        CANVAS->setFont(&fonts::Font2);
        CANVAS->setTextColor(t.primary);
        CANVAS->drawString(dv.name.c_str(), 14, y0 + 7);
        CANVAS->setFont(&fonts::Font0);
        CANVAS->setTextColor(t.text);
        CANVAS->drawString((String("MAC: ") + dv.addr).c_str(), 14, y0 + 26);
        char rb[32]; snprintf(rb, sizeof(rb), "RSSI: %d dBm (~%.1fm)", dv.rssi, distM(dv.rssi));
        CANVAS->drawString(rb, 14, y0 + 37);
        CANVAS->setTextColor(t.secondary);
        CANVAS->drawString((String("SVC: ") + (dv.svcUuid.length() ? dv.svcUuid : String("--"))).c_str(), 14, y0 + 48);
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString((String("MFG: ") + (dv.mfgHex.length() ? dv.mfgHex : String("--"))).c_str(), 14, y0 + 59);
        drawFooterBar(L3("i/ESC:Fermer inspecteur", "i/ESC:Close inspector", "i/ESC:Chiudi ispettore"));
      } else {
        _scroll = drawMenuList(4, y0, scrW() - 8, 13, labels, _sel, _scroll, t.primaryContainer, 14);
        drawFooterBar(L3("ENT:Scan  i:Details  Tab:Onglet", "ENT:Scan  i:Inspect  Tab:Tab", "ENT:Scan  i:Dettagli  Tab:Sch."));
      }
    } else if (_mode == 1) {
      if (_advertising) drawPulseDot(scrW() / 2, 54, 4, t.primary, millis());
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(_advertising ? t.primary : t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString(_advertising ? L3("iBeacon ACTIF", "iBeacon ACTIVE", "iBeacon ATTIVO") : L3("Beacon arrete", "Beacon stopped", "Beacon fermato"), scrW() / 2, 72);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("CardOS-Bacon  |  ENT = Start/Stop", scrW() / 2, 94);
      CANVAS->setTextDatum(top_left);
    } else {
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(_hidConnected ? t.ok : t.text);
      CANVAS->setTextDatum(middle_center);
      if (!_hidStarted) {
        CANVAS->drawString(L3("Clavier BLE HID", "BLE HID Keyboard", "Tastiera BLE HID"), scrW() / 2, 58);
        CANVAS->setFont(&fonts::Font2);
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(L3("ENT = activer  puis appairez", "ENT = enable  then pair", "ENT = attiva  poi abbina"), scrW() / 2, 78);
        CANVAS->drawString("'Cardputer ADV KB'", scrW() / 2, 92);
      } else {
        CANVAS->drawString(_hidConnected ? L3("HID connecte : tapez !", "HID connected: type!", "HID connesso: scrivi!") : L3("Attente appairage...", "Waiting to pair...", "Attesa abbinamento..."), scrW() / 2, 62);
        CANVAS->setFont(&fonts::Font2);
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(L3("Toutes touches transmises", "All keys forwarded", "Tutti i tasti inviati"), scrW() / 2, 80);
        CANVAS->drawString(L3("Fn+Del = arreter HID", "Fn+Del = stop HID", "Fn+Del = ferma HID"), scrW() / 2, 95);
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
