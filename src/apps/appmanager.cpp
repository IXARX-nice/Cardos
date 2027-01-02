#include "apps/apps.h"
#include "core/appregistry.h"
#include "core/capp_fs.h"
#include "core/storage.h"
#include "core/ui.h"
#include "core/audio.h"
#include "ui/submenu.h"
#include "config.h"
#include <stdio.h>
#include <vector>
#include "core/i18n.h"

// =============================================================================
// App Manager — Gestion unifiee des apps systeme (SYS) et utilisateur (SD)
// - Volet gauche : liste complete des apps installees (avec badge SYS / SD).
// - Volet droit  : actions rapides (Lancer, Masquer/Afficher, Exporter .capp,
//                  Desinstaller pour les apps .capp uniquement).
// =============================================================================

class AppManagerApp : public AppBase {
public:
  const char* title() const override { return "Apps"; }
  bool wantsEsc() const override { return _menu.activePane() == 0; }

  void onEnter() override {
    REGISTRY.reload();
    _menu.setEmbedded(true);
    _menu.setSplitWidth(122);
    rebuildItems();
    _menu.configure("Apps", L3("Gestionnaire", "Manager", "Gestore"), _items.data(), (int)_items.size(),
                    _actions, NACT);
    _menu.setSel(0);
  }

  void onUpdate(const InputState& in) override {
    if (in.pressed('r')) {
      REGISTRY.reload();
      rebuildItems();
      toast(L3("Liste actualisee", "List refreshed", "Elenco aggiornato"), 900);
      AudioFX::ok();
    }
    if (in.pEsc && _menu.activePane() == 1) {
      _menu.setPane(0);
      AudioFX::back();
      draw();
      return;
    }
    SubMenuResult r = _menu.update(in);
    if (r.event == SubMenuEvent::SelectionChanged) {
      syncActionsForSel(r.itemIdx);
    } else if (r.event == SubMenuEvent::ItemActivated) {
      syncActionsForSel(r.itemIdx);
      _menu.setPane(1);
    } else if (r.event == SubMenuEvent::ActionActivated) {
      runAction(r.itemIdx, r.actionIdx);
    }
    draw();
  }

private:
  static constexpr int NACT = 4;
  SubMenu _menu;
  std::vector<SubMenuItem> _items;
  std::vector<String> _labels;
  std::vector<String> _descs;
  std::vector<String> _vals;
  SubMenuItem _actions[NACT];

  void syncActionsForSel(int idx) {
    const auto& all = REGISTRY.allApps();
    if (idx < 0 || idx >= (int)all.size()) return;
    const RegisteredApp& a = all[(size_t)idx];
    _actions[0] = {L3("Lancer", "Launch", "Avvia"), L3("Ouvre l'app", "Open app", "Apri app"), "ENT", nullptr, 0, false, 0.f, th().ok};
    _actions[1] = {a.hidden ? L3("Afficher", "Show", "Mostra") : L3("Masquer", "Hide", "Nascondi"), L3("Visibilite launcher", "Launcher visibility", "Visibilita launcher"), nullptr,
                   a.hidden ? "OFF" : "ON", 1, !a.hidden, 0.f, 0};
    _actions[2] = {L3("Exporter", "Export", "Esporta"), L3("Vers /cardos/download", "To /cardos/download", "Su /cardos/download"), nullptr, ".capp", 0, false, 0.f, th().primary};
    _actions[3] = {L3("Supprimer", "Delete", "Elimina"), a.isNative ? L3("SYS protegee", "SYS protected", "SYS protetta") : L3("Efface du stockage", "Remove from storage", "Rimuovi da archivio"),
                   nullptr, a.isNative ? "LOCK" : "DEL", 0, false, 0.f,
                   a.isNative ? th().sub : th().danger};
    _menu.setActions(_actions, NACT);
  }

  static const char* appDisplaySummary(const char* id, const char* fallback) {
    if (strcmp(id, "files") == 0) return L3("Explorateur SD / LittleFS", "SD / LittleFS explorer", "Esplora SD / LittleFS");
    if (strcmp(id, "notes") == 0) return L3("Editeur texte rapide", "Quick text editor", "Editor testo rapido");
    if (strcmp(id, "calc") == 0) return L3("Calculatrice scientifique", "Scientific calculator", "Calcolatrice scientifica");
    if (strcmp(id, "clock") == 0) return L3("Heure, chrono, minuteurs", "Time, watch, timers", "Ora, crono, timer");
    if (strcmp(id, "nettools") == 0) return L3("Ping, DNS, infos IP", "Ping, DNS, IP info", "Ping, DNS, info IP");
    if (strcmp(id, "ble") == 0) return L3("Scan BLE et clavier HID", "BLE scan & HID keyboard", "Scan BLE e tastiera HID");
    if (strcmp(id, "security") == 0) return L3("Test force mot de passe", "Password strength test", "Test forza password");
    if (strcmp(id, "ir") == 0) return L3("Telecommande IR TX", "IR TX remote", "Telecomando IR TX");
    if (strcmp(id, "audio") == 0) return L3("Lecteur WAV, synthe, mic", "WAV player, synth, mic", "Player WAV, synth, mic");
    if (strcmp(id, "gpio") == 0) return L3("Scanner I2C et broches", "I2C & pin scanner", "Scanner I2C e pin");
    if (strcmp(id, "ebook") == 0) return L3("Lecteur texte / livres", "Text / book reader", "Lettore testo / libri");
    if (strcmp(id, "snake") == 0) return L3("Snake classique fluide", "Classic smooth Snake", "Snake classico fluido");
    if (strcmp(id, "tetris") == 0) return L3("Tetris retro Material", "Retro Material Tetris", "Tetris retro Material");
    if (strcmp(id, "flappy") == 0) return L3("Flappy Bird equilibre", "Balanced Flappy Bird", "Flappy Bird bilanciato");
    if (strcmp(id, "geodash") == 0) return L3("Runner rythmique neon", "Neon rhythm runner", "Runner ritmico neon");
    if (strcmp(id, "game2048") == 0) return L3("Puzzle 2048 tactile", "2048 number puzzle", "Puzzle 2048");
    if (strcmp(id, "chip8") == 0) return L3("Emulateur ROMs CHIP-8", "CHIP-8 ROM emulator", "Emulatore ROM CHIP-8");
    if (strcmp(id, "app-manager") == 0) return L3("Gerer et exporter apps", "Manage & export apps", "Gestisci ed esporta app");
    if (strcmp(id, "app-installer") == 0) return L3("Installer .capp download", "Install .capp packages", "Installa pacchetti .capp");
    if (strcmp(id, "app-store") == 0) return L3("Telecharger des .capp", "Download .capp apps", "Scarica app .capp");
    if (strcmp(id, "app-studio") == 0) return L3("Creer ses apps CardScript", "Create CardScript apps", "Crea app CardScript");
    if (strcmp(id, "terminal") == 0) return L3("Console systeme locale", "Local system console", "Console di sistema");
    if (strcmp(id, "converter") == 0) return L3("Unites & bases DEC/HEX/BIN", "Units & DEC/HEX/BIN", "Unita e basi DEC/HEX/BIN");
    if (strcmp(id, "todo") == 0) return L3("Checklist persistante", "Persistent checklist", "Checklist salvata");
    if (strcmp(id, "secvault") == 0) return L3("MDP, TOTP, AES, Canaux", "PW, TOTP, AES, Ch1-14", "PW, TOTP, AES, Canali");
    if (strcmp(id, "audiolab") == 0) return L3("FFT, Accordeur, dB", "FFT, Tuner, dB meter", "FFT, Accord., fonometro");
    if (strcmp(id, "toolkit") == 0) return L3("QR Code & Morse TX", "QR Code & Morse TX", "QR Code e Morse TX");
    if (strcmp(id, "netpro") == 0) return L3("ESP-NOW, WoL, MQTT, Meteo", "ESP-NOW, WoL, MQTT, Wx", "ESP-NOW, WoL, MQTT, Meteo");
    if (strcmp(id, "mines") == 0) return L3("Demineur classique", "Classic Minesweeper", "Prato fiorito classico");
    if (strcmp(id, "breakout") == 0) return L3("Casse-briques retro", "Retro Breakout game", "Breakout retro");
    if (strcmp(id, "scores") == 0) return L3("Tableau scores unifie", "Unified high scores", "Classifica unificata");
    if (strcmp(id, "cybernet") == 0) return L3("PCAP, Telnet, DNS, Ports", "PCAP, Telnet, DNS, Ports", "PCAP, Telnet, DNS, Porte");
    if (strcmp(id, "hwdeck") == 0) return L3("UART, Logic, CapBus, IMU", "UART, Logic, CapBus, IMU", "UART, Logic, CapBus, IMU");
    if (strcmp(id, "cybersec") == 0) return L3("AES-GCM, Secrets, HEX", "AES-GCM, Secrets, HEX", "AES-GCM, Segreti, HEX");
    if (strcmp(id, "codepad") == 0) return L3("Editeur onglets + Run", "Tabbed editor + Run", "Editor schede + Run");
    if (strcmp(id, "deckinfo") == 0) return L3("Thermique, Loadouts, BG", "Thermal, Loadouts, BG", "Termica, Loadout, BG");
    if (strcmp(id, "settings") == 0) return L3("Systeme, themes, store", "System, themes, store", "Sistema, temi, store");
    return fallback;
  }

  void rebuildItems() {
    const auto& all = REGISTRY.allApps();
    _items.clear();
    _labels.clear();
    _descs.clear();
    _vals.clear();
    _items.reserve(all.size());
    _labels.reserve(all.size());
    _descs.reserve(all.size());
    _vals.reserve(all.size());
    for (size_t i = 0; i < all.size(); i++) {
      const RegisteredApp& a = all[i];
      const char* dnm = appDisplayName(a.manifest.id.c_str(), a.manifest.name.c_str());
      String lbl = a.hidden ? (String("(") + dnm + ")") : String(dnm);
      char pbuf[24];
      CardApp::formatPermsShort(a.manifest.permissions, pbuf, sizeof(pbuf));
      String dsc = String(a.manifest.author.c_str()) + " v" + a.manifest.version.c_str()
                   + "\n" + appDisplaySummary(a.manifest.id.c_str(), a.manifest.summary.c_str())
                   + "\nPerm: " + pbuf;
      String val = a.isNative ? "SYS" : "SD";
      _labels.push_back(lbl);
      _descs.push_back(dsc);
      _vals.push_back(val);
    }
    for (size_t i = 0; i < all.size(); i++) {
      SubMenuItem it;
      it.label = _labels[i].c_str();
      it.desc = _descs[i].c_str();
      it.shortcut = "m";
      it.value = _vals[i].c_str();
      it.kind = 3;
      it.flag = false;
      it.frac = 0.f;
      it.accent = all[i].manifest.color;
      _items.push_back(it);
    }
    _menu.setItems(_items.data(), (int)_items.size());
    syncActionsForSel(_menu.sel());
  }

  void runAction(int idx, int act) {
    const auto& all = REGISTRY.allApps();
    if (idx < 0 || idx >= (int)all.size()) return;
    String id = all[(size_t)idx].manifest.id.c_str();
    bool isNative = all[(size_t)idx].isNative;
    switch (act) {
      case 0: // Lancer
        REGISTRY.requestLaunch(id);
        finished = true;
        AudioFX::ok();
        break;
      case 1: // Masquer / Afficher
        REGISTRY.setHidden(id, !all[(size_t)idx].hidden);
        rebuildItems();
        AudioFX::click();
        toast(L3("Visibilite mise a jour", "Visibility updated", "Visibilita aggiornata"), 1000);
        break;
      case 2: { // Exporter .capp
        fs::FS* fs = STO.defaultFs();
        String outPath, err;
        if (CappFS::exportApp(fs, id, outPath, err)) {
          toast(L3("Exporte dans download/", "Exported to download/", "Esportata in download/"), 1600);
          AudioFX::ok();
        } else {
          toast(err, 1800);
          AudioFX::err();
        }
        break;
      }
      case 3: { // Supprimer
        if (isNative) {
          toast(L3("App systeme protegee", "Protected system app", "App di sistema protetta"), 1400);
          AudioFX::err();
          break;
        }
        String err;
        if (REGISTRY.uninstall(id, err)) {
          toast(L3("App supprimee", "App deleted", "App eliminata"), 1400);
          AudioFX::notify();
          rebuildItems();
          _menu.setPane(0);
          _menu.setSel(idx > 0 ? idx - 1 : 0);
        } else {
          toast(err, 1800);
          AudioFX::err();
        }
        break;
      }
      default: break;
    }
  }

  void draw() {
    clearBg();
    _menu.draw();
  }
};

AppBase* createAppManagerApp() { return new AppManagerApp(); }
