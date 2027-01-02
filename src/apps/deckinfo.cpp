#include "apps/apps.h"
#include "config.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/cyberdeck.h"
#include "core/system.h"
#include "core/wifi_mgr.h"
#include "core/audio.h"
#include <stdio.h>
#include <vector>

class DeckInfoApp : public AppBase {
public:
  const char* title() const override { return "Cyberdeck"; }
  bool wantsEsc() const override { return !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    _tab = 0;
    _loadouts = LoadoutMgr::list();
    _sel = 0;
    draw();
  }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      if (_prompt.update(in)) {
        if (!_prompt.cancelled && _prompt.value.length() > 0) {
          String err;
          if (LoadoutMgr::exportLoadout(_prompt.value, err)) {
            toast(L3("Loadout exporte!", "Loadout saved!", "Loadout salvato!"), 1500);
            _loadouts = LoadoutMgr::list();
            AudioFX::ok();
          } else { toast(err, 1600); AudioFX::err(); }
        }
      }
      draw();
      return;
    }

    if (in.pTab) { _tab = (_tab + 1) % 3; AudioFX::tabSwitch(); }
    if (in.pShiftTab) { _tab = (_tab + 2) % 3; AudioFX::tabSwitch(); }

    if (_tab == 0) {
      if (in.pEnter) { ThermalMgr::setAutoThrottle(!ThermalMgr::autoThrottle()); AudioFX::click(); }
    } else if (_tab == 1) {
      if (in.pUp && _sel > 0) { _sel--; AudioFX::navTick(); }
      if (in.pDown && _sel + 1 < (int)_loadouts.size()) { _sel++; AudioFX::navTick(); }
      if (in.pressed('e')) _prompt.open(L3("Nom loadout", "Loadout name", "Nome loadout"), "deck1", false, 18);
      if (in.pEnter && !_loadouts.empty() && _sel < (int)_loadouts.size()) {
        String err;
        if (LoadoutMgr::importLoadout(_loadouts[_sel], err)) { toast(L3("Loadout applique!", "Loadout applied!", "Loadout applicato!"), 1500); AudioFX::ok(); }
        else { toast(err, 1600); AudioFX::err(); }
      }
    } else {
      if (in.pressed('1')) { if (PassivePcap::running()) PassivePcap::stop(); else PassivePcap::start(true); AudioFX::click(); }
      if (in.pressed('2')) { if (DnsSinkhole::running()) DnsSinkhole::stop(); else DnsSinkhole::start(); AudioFX::click(); }
    }
    draw();
  }

private:
  int _tab = 0;
  TextPrompt _prompt;
  std::vector<String> _loadouts;
  int _sel = 0;

  void draw() {
    const Theme& t = th();
    clearBg();
    const char* tabs[3] = {
      L3("Energie", "Power", "Energia"),
      "Loadouts",
      L3("Taches", "Tasks", "Task")
    };
    drawTabBar(tabs, 3, _tab);
    int y = CONTENT_Y + 20;

    if (_tab == 0) {
      cardOutlined(6, y, scrW() - 12, 60, t.surfaceContainer, ThermalMgr::throttled() ? t.danger : t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font0);
      char b[46];
      CANVAS->setTextColor(ThermalMgr::dieTempC() >= 68.f ? t.danger : t.primary);
      snprintf(b, sizeof(b), L3("Temp CPU: %.1f C  (%u MHz)", "CPU Temp: %.1f C  (%u MHz)", "Temp CPU: %.1f C  (%u MHz)"),
               ThermalMgr::dieTempC(), (unsigned)getCpuFrequencyMhz());
      CANVAS->drawString(b, 12, y + 8);
      CANVAS->setTextColor(t.text);
      snprintf(b, sizeof(b), L3("Conso est.: ~%d mW", "Est. draw: ~%d mW", "Consumo st.: ~%d mW"),
               ThermalMgr::estimatedMw());
      CANVAS->drawString(b, 12, y + 21);
      snprintf(b, sizeof(b), "BAT %d%%  %d mV  Heap %uK",
               SYS.batteryLevel(), SYS.batteryVoltageMv(), (unsigned)(ESP.getFreeHeap() / 1024));
      CANVAS->drawString(b, 12, y + 34);
      CANVAS->setTextColor(ThermalMgr::autoThrottle() ? t.ok : t.sub);
      CANVAS->drawString(ThermalMgr::autoThrottle() ? "Auto-throttle 72C: ON" : "Auto-throttle 72C: OFF", 12, y + 47);
      drawFooterBar(L3("ENT:Auto-throttle  Tab:Ong.", "ENT:Auto-throttle  Tab:Tab", "ENT:Auto-throttle  Tab:Sch."));
    } else if (_tab == 1) {
      CANVAS->setFont(&fonts::Font0);
      int start = (_sel >= 4) ? (_sel - 3) : 0;
      for (int i = 0; i < 4 && start + i < (int)_loadouts.size(); i++) {
        int idx = start + i;
        bool isS = (idx == _sel);
        if (isS) CANVAS->fillRoundRect(6, y + i * 14, scrW() - 12, 13, 4, t.primaryContainer);
        CANVAS->setTextColor(isS ? t.onPrimaryContainer : t.text);
        CANVAS->drawString(_loadouts[idx].substring(0, 32), 10, y + i * 14 + 3);
      }
      if (_loadouts.empty()) {
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(L3("(aucun loadout)", "(no loadouts)", "(nessun loadout)"), 12, y + 10);
      }
      drawFooterBar(L3("E:Exporter  ENT:Appliquer", "E:Export  ENT:Apply", "E:Esporta  ENT:Applica"));
    } else {
      cardOutlined(6, y, scrW() - 12, 54, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(PassivePcap::running() ? t.ok : t.sub);
      char b[46];
      snprintf(b, sizeof(b), "1) PCAP passif: %s (%lu pkts)",
               PassivePcap::running() ? "ON" : "OFF", (unsigned long)PassivePcap::packetCount());
      CANVAS->drawString(b, 12, y + 10);
      CANVAS->setTextColor(DnsSinkhole::running() ? t.ok : t.sub);
      snprintf(b, sizeof(b), "2) DNS Sinkhole: %s (%lu blk)",
               DnsSinkhole::running() ? "ON" : "OFF", (unsigned long)DnsSinkhole::blockedCount());
      CANVAS->drawString(b, 12, y + 25);
      CANVAS->setTextColor(t.primary);
      snprintf(b, sizeof(b), L3("Services actifs: %d", "Active bg tasks: %d", "Task attivi: %d"), BgTasks::activeCount());
      CANVAS->drawString(b, 12, y + 40);
      drawFooterBar(L3("1:PCAP  2:DNS  Tab:Ong.", "1:PCAP  2:DNS  Tab:Tab", "1:PCAP  2:DNS  Tab:Sch."));
    }
    if (_prompt.active) _prompt.draw();
  }
};

AppBase* createDeckInfoApp() { return new DeckInfoApp(); }
