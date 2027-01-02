#include "ui/cmdpalette.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/logic3.h"
#include "core/appregistry.h"
#include "core/system.h"
#include "core/wifi_mgr.h"
#include "core/ota_mgr.h"
#include "core/cyberdeck.h"
#include "core/audio.h"
#include <algorithm>

enum PalAction : int {
  PA_NONE = -1,
  PA_TOGGLE_DND = 0,
  PA_CYCLE_PWR = 1,
  PA_TOGGLE_WIFI = 2,
  PA_SHOT = 3,
  PA_CHECK_OTA = 4,
  PA_TOGGLE_PCAP = 5,
  PA_TOGGLE_DNS = 6,
  PA_EXPORT_LOADOUT = 7,
  PA_REBOOT = 8
};

void CommandPalette::open() {
  _open = true;
  _query = "";
  _sel = 0;
  rebuild();
  resetInputEdges();
  AudioFX::paneSwitch();
}

void CommandPalette::close() {
  _open = false;
  resetInputEdges();
}

void CommandPalette::rebuild() {
  _results.clear();
  auto addAct = [&](const char* lbl, const char* tag, int aid) {
    int sc = CardLogic3::fuzzyScore(_query.c_str(), lbl);
    if (sc < 0) sc = CardLogic3::fuzzyScore(_query.c_str(), tag);
    if (sc >= 0) _results.push_back({String(lbl), String(tag), String(""), aid, sc + 4});
  };

  addAct(L3("Basculer DND", "Toggle DND", "Attiva/Dis. DND"), "ACT", PA_TOGGLE_DND);
  addAct(L3("Profil CPU Eco/Perf", "Cycle CPU Eco/Perf", "Ciclo CPU Eco/Perf"), "ACT", PA_CYCLE_PWR);
  addAct(L3("Basculer Wi-Fi", "Toggle Wi-Fi", "Attiva/Dis. Wi-Fi"), "ACT", PA_TOGGLE_WIFI);
  addAct(L3("Capture ecran BMP", "Take screenshot", "Cattura schermo"), "ACT", PA_SHOT);
  addAct(L3("Verifier MAJ OTA", "Check OTA update", "Controlla OTA"), "ACT", PA_CHECK_OTA);
  addAct(PassivePcap::running() ? L3("Stopper PCAP passif", "Stop passive PCAP", "Ferma PCAP passivo")
                                : L3("Demarrer PCAP passif", "Start passive PCAP", "Avvia PCAP passivo"), "BG", PA_TOGGLE_PCAP);
  addAct(DnsSinkhole::running() ? L3("Stopper DNS Sinkhole", "Stop DNS Sinkhole", "Ferma DNS Sinkhole")
                                : L3("Demarrer DNS Sinkhole", "Start DNS Sinkhole", "Avvia DNS Sinkhole"), "BG", PA_TOGGLE_DNS);
  addAct(L3("Exporter loadout", "Export loadout", "Esporta loadout"), "ACT", PA_EXPORT_LOADOUT);
  addAct(L3("Redemarrer CardOS", "Reboot CardOS", "Riavvia CardOS"), "SYS", PA_REBOOT);

  const auto& apps = REGISTRY.allApps();
  for (const auto& a : apps) {
    const char* nm = appDisplayName(a.manifest.id.c_str(), a.manifest.name.c_str());
    int sc = CardLogic3::fuzzyScore(_query.c_str(), nm);
    if (sc < 0) sc = CardLogic3::fuzzyScore(_query.c_str(), a.manifest.id.c_str());
    if (sc >= 0) {
      _results.push_back({String(nm), String("APP"), String(a.manifest.id.c_str()), PA_NONE, sc});
    }
  }

  std::sort(_results.begin(), _results.end(), [](const Entry& a, const Entry& b) {
    return a.score > b.score;
  });
  if (_results.size() > 14) _results.resize(14);
  if (_sel >= (int)_results.size()) _sel = _results.empty() ? 0 : (int)_results.size() - 1;
}

bool CommandPalette::update(const InputState& in, String& outLaunchAppId, bool& outWantShot) {
  outLaunchAppId = "";
  outWantShot = false;
  if (!_open) return false;

  if (in.pEsc) { AudioFX::back(); close(); return false; }
  if (in.pUp && _sel > 0) { _sel--; AudioFX::navTick(); return false; }
  if (in.pDown && _sel + 1 < (int)_results.size()) { _sel++; AudioFX::navTick(); return false; }

  bool qChanged = false;
  if (in.pBackspace && _query.length() > 0) {
    _query.remove(_query.length() - 1);
    qChanged = true;
  }
  for (size_t i = 0; i < in.chars.length(); i++) {
    char c = in.chars[i];
    if (c >= 32 && c < 127 && _query.length() < 20) {
      _query += c;
      qChanged = true;
    }
  }
  if (qChanged) {
    _sel = 0;
    rebuild();
    return false;
  }

  if (in.pEnter && !_results.empty()) {
    Entry e = _results[_sel];
    close();
    if (e.appId.length() > 0) {
      outLaunchAppId = e.appId;
      AudioFX::ok();
      return true;
    }
    switch (e.actionId) {
      case PA_TOGGLE_DND:
        SYS.setDnd(!SYS.s.dnd);
        toast(SYS.s.dnd ? L3("DND actif", "DND on", "DND attivo") : L3("DND off", "DND off", "DND off"), 1400);
        break;
      case PA_CYCLE_PWR:
        SYS.setPowerProfile((SYS.s.powerProfile + 1) % 3);
        toast(SYS.s.powerProfile == 0 ? "CPU 80MHz" : (SYS.s.powerProfile == 1 ? "CPU 160MHz" : "CPU 240MHz"), 1400);
        break;
      case PA_TOGGLE_WIFI:
        SYS.setWifi(!WIFI_MGR.isEnabled());
        break;
      case PA_SHOT:
        outWantShot = true;
        break;
      case PA_CHECK_OTA:
        OTA_MGR.checkAsync();
        toast(L3("Verif OTA...", "Checking OTA...", "Controllo OTA..."), 1400);
        break;
      case PA_TOGGLE_PCAP:
        if (PassivePcap::running()) {
          PassivePcap::stop();
          toast(L3("PCAP stoppe", "PCAP stopped", "PCAP fermato"), 1500);
        } else {
          bool ok = PassivePcap::start(true);
          toast(ok ? L3("PCAP actif (fond)", "PCAP running (bg)", "PCAP attivo (bg)")
                   : L3("PCAP KO (SD?)", "PCAP failed (SD?)", "PCAP KO (SD?)"), 1800);
        }
        break;
      case PA_TOGGLE_DNS:
        if (DnsSinkhole::running()) {
          DnsSinkhole::stop();
          toast(L3("DNS stoppe", "DNS stopped", "DNS fermato"), 1500);
        } else {
          bool ok = DnsSinkhole::start();
          toast(ok ? L3("DNS Sinkhole ON", "DNS Sinkhole ON", "DNS Sinkhole ON")
                   : L3("DNS KO (Wi-Fi?)", "DNS failed (Wi-Fi?)", "DNS KO (Wi-Fi?)"), 1800);
        }
        break;
      case PA_EXPORT_LOADOUT: {
        String err;
        bool ok = LoadoutMgr::exportLoadout("cyberdeck", err);
        toast(ok ? L3("Loadout exporte", "Loadout saved", "Loadout salvato") : err, 1800);
        break;
      }
      case PA_REBOOT:
        SYS.reboot();
        break;
      default: break;
    }
    AudioFX::ok();
    return true;
  }
  return false;
}

void CommandPalette::draw() const {
  if (!_open) return;
  const Theme& t = th();
  int w = scrW(), h = scrH();
  int px = 12, py = 10, pw = w - 24, ph = h - 20;
  cardOutlined(px, py, pw, ph, t.surfaceContainerHigh, t.primary, Shape::CARD);

  // Champ de recherche
  CANVAS->fillRoundRect(px + 6, py + 6, pw - 12, 18, 6, t.surfaceContainerLowest);
  CANVAS->setFont(&fonts::Font0);
  CANVAS->setTextColor(t.primary);
  CANVAS->setTextDatum(middle_left);
  CANVAS->drawString(">", px + 11, py + 15);
  CANVAS->setTextColor(t.text);
  String shown = _query.length() ? _query : String(L3("Chercher app ou action...", "Search app or action...", "Cerca app o azione..."));
  if (!_query.length()) CANVAS->setTextColor(t.sub);
  CANVAS->drawString(shown, px + 20, py + 15);

  // Resultats (5 visibles)
  int vis = 5;
  int start = (_sel >= vis) ? (_sel - vis + 1) : 0;
  int y = py + 29;
  for (int i = 0; i < vis && start + i < (int)_results.size(); i++) {
    int idx = start + i;
    const Entry& e = _results[idx];
    bool isSel = (idx == _sel);
    if (isSel) {
      CANVAS->fillRoundRect(px + 6, y, pw - 12, 15, 5, t.primaryContainer);
    }
    CANVAS->setTextColor(isSel ? t.onPrimaryContainer : t.text);
    CANVAS->setTextDatum(middle_left);
    char lb[30];
    truncateText(e.label.c_str(), pw - 56, lb, sizeof(lb));
    CANVAS->drawString(lb, px + 11, y + 7);
    CANVAS->setTextDatum(middle_right);
    CANVAS->setTextColor(isSel ? t.primary : t.sub);
    CANVAS->drawString(e.tag, px + pw - 11, y + 7);
    y += 16;
  }

  CANVAS->setTextDatum(top_left);
}
