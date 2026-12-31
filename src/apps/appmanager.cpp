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
    _menu.configure("Apps", "Gestionnaire", _items.data(), (int)_items.size(),
                    _actions, NACT);
    _menu.setSel(0);
  }

  void onUpdate(const InputState& in) override {
    if (in.pressed('r')) {
      REGISTRY.reload();
      rebuildItems();
      toast("Liste actualisee", 900);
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
    _actions[0] = {"Lancer", "Ouvre l'app", "ENT", nullptr, 0, false, 0.f, th().ok};
    _actions[1] = {a.hidden ? "Afficher" : "Masquer", "Visibilite launcher", nullptr,
                   a.hidden ? "OFF" : "ON", 1, !a.hidden, 0.f, 0};
    _actions[2] = {"Exporter", "Vers /cardos/download", nullptr, ".capp", 0, false, 0.f, th().primary};
    _actions[3] = {"Supprimer", a.isNative ? "SYS protegee" : "Efface du stockage",
                   nullptr, a.isNative ? "LOCK" : "DEL", 0, false, 0.f,
                   a.isNative ? th().sub : th().danger};
    _menu.setActions(_actions, NACT);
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
      String lbl = a.hidden ? (String("(") + a.manifest.name.c_str() + ")")
                            : String(a.manifest.name.c_str());
      char pbuf[24];
      CardApp::formatPermsShort(a.manifest.permissions, pbuf, sizeof(pbuf));
      String dsc = String(a.manifest.author.c_str()) + " v" + a.manifest.version.c_str()
                   + "\n" + a.manifest.summary.c_str()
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
        toast("Visibilite mise a jour", 1000);
        break;
      case 2: { // Exporter .capp
        fs::FS* fs = STO.defaultFs();
        String outPath, err;
        if (CappFS::exportApp(fs, id, outPath, err)) {
          toast("Exporte dans download/", 1600);
          AudioFX::ok();
        } else {
          toast(err, 1800);
          AudioFX::err();
        }
        break;
      }
      case 3: { // Supprimer
        if (isNative) {
          toast("App systeme protegee", 1400);
          AudioFX::err();
          break;
        }
        String err;
        if (REGISTRY.uninstall(id, err)) {
          toast("App supprimee", 1400);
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
