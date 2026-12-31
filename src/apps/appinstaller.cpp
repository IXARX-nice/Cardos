#include "apps/apps.h"
#include "core/appregistry.h"
#include "core/capp_fs.h"
#include "core/storage.h"
#include "core/ui.h"
#include "core/audio.h"
#include "config.h"
#include <SD.h>
#include <stdio.h>
#include <vector>

// =============================================================================
// App Installer — Installe EXCLUSIVEMENT depuis SD:/cardos/download/*.capp
// - Affiche l'apercu du manifest (nom, auteur, version, API, permissions).
// - Permet d'installer (avec reload live du launcher), lancer ou supprimer.
// =============================================================================

class AppInstallerApp : public AppBase {
public:
  const char* title() const override { return "Installer"; }
  bool wantsEsc() const override { return _mode == 0; }

  void onEnter() override {
    _mode = 0;
    _sel = 0;
    _scroll = 0;
    _status = "";
    rescan();
  }

  void onUpdate(const InputState& in) override {
    if (_mode == 1) { // Apercu manifest
      if (in.pEsc) {
        _mode = 0;
        AudioFX::back();
      } else if (in.pEnter || in.pSpace) {
        doInstall();
      } else if (in.pressed('d') || in.pDel) {
        deleteSelectedPackage();
      }
      drawPreview();
      return;
    }
    if (_mode == 2) { // Installation reussie
      if (in.pEnter || in.pSpace) {
        REGISTRY.requestLaunch(String(_manifest.id.c_str()));
        finished = true;
        AudioFX::ok();
      } else if (in.pressed('d') || in.pDel) {
        deleteSelectedPackage();
        _mode = 0;
        rescan();
      } else if (in.pEsc) {
        _mode = 0;
        rescan();
        AudioFX::back();
      }
      drawSuccess();
      return;
    }
    // Mode 0 : liste SD:/cardos/download/*.capp
    if (in.pressed('r')) {
      rescan();
      AudioFX::ok();
      toast("Dossier download actualise", 900);
    }
    int n = (int)_pkgs.size();
    if (n > 0) {
      if (in.pDown) { _sel = (_sel + 1) % n; AudioFX::navTick(); }
      if (in.pUp)   { _sel = (_sel - 1 + n) % n; AudioFX::navTick(); }
      if (in.pEnter || in.pSpace) {
        openPreview();
      } else if (in.pDel) {
        deleteSelectedPackage();
      }
    }
    drawList();
  }

private:
  int _mode = 0; // 0=liste, 1=preview, 2=succes
  std::vector<String> _pkgs;
  int _sel = 0;
  int _scroll = 0;
  CardApp::AppManifest _manifest;
  String _selectedPath;
  String _status;

  void rescan() {
    _pkgs = CappFS::listDownloadPackages();
    if (_sel >= (int)_pkgs.size()) _sel = _pkgs.empty() ? 0 : (int)_pkgs.size() - 1;
    if (_scroll > _sel) _scroll = _sel;
  }

  void openPreview() {
    if (_sel < 0 || _sel >= (int)_pkgs.size()) return;
    _selectedPath = String(DIR_DOWNLOAD) + "/" + _pkgs[(size_t)_sel];
    String err;
    if (!CappFS::readManifest(&SD, _selectedPath, _manifest, err)) {
      _status = err;
      toast(err, 1800);
      AudioFX::err();
      return;
    }
    _status = "";
    _mode = 1;
    AudioFX::click();
  }

  void doInstall() {
    CardApp::AppManifest installed;
    String err;
    if (CappFS::installPackage(&SD, _selectedPath, installed, err)) {
      _manifest = installed;
      REGISTRY.reload();
      _mode = 2;
      AudioFX::notify();
      toast("Installe: " + String(installed.name.c_str()), 1600);
    } else {
      _status = err;
      AudioFX::err();
      toast(err, 2000);
    }
  }

  void deleteSelectedPackage() {
    if (_sel < 0 || _sel >= (int)_pkgs.size() || !STO.sdOk) return;
    String p = String(DIR_DOWNLOAD) + "/" + _pkgs[(size_t)_sel];
    if (STO.removePath(&SD, p)) {
      toast("Paquet supprime", 1200);
      AudioFX::click();
      rescan();
    } else {
      toast("Suppression echouee", 1400);
      AudioFX::err();
    }
  }

  void drawList() {
    const Theme& t = th();
    clearBg();
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("Source: SD:/cardos/download", 8, CONTENT_Y + 2);
    if (!STO.sdOk) {
      cardOutlined(10, CONTENT_Y + 22, scrW() - 20, 62,
                   t.surfaceContainer, t.amber, Shape::CARD);
      CANVAS->setTextColor(t.amber);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString("Carte SD absente", scrW() / 2, CONTENT_Y + 42);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("Inserez une SD avec /cardos/download", scrW() / 2, CONTENT_Y + 62);
      CANVAS->setTextDatum(top_left);
      return;
    }
    if (_pkgs.empty()) {
      cardOutlined(10, CONTENT_Y + 22, scrW() - 20, 66,
                   t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString("Aucun paquet .capp", scrW() / 2, CONTENT_Y + 42);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("Telechargez via Store ou copiez", scrW() / 2, CONTENT_Y + 60);
      CANVAS->drawString("dans /cardos/download/", scrW() / 2, CONTENT_Y + 74);
      CANVAS->setTextDatum(top_left);
      return;
    }
    _scroll = drawMenuList(6, CONTENT_Y + 18, scrW() - 12, 18, _pkgs, _sel, _scroll, t.primary, 13);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("ENT=Apercu  r=Actualiser  Del=Suppr", 8, scrH() - 11);
  }

  void drawPreview() {
    const Theme& t = th();
    clearBg();
    cardOutlined(6, CONTENT_Y + 4, scrW() - 12, scrH() - CONTENT_Y - 18,
                 t.surfaceContainer, t.primary, Shape::CARD);
    // Pastille icone
    CANVAS->fillRoundRect(14, CONTENT_Y + 12, 28, 22, 6, _manifest.color);
    CANVAS->setFont(&fonts::FreeSans9pt7b);
    CANVAS->setTextColor(contrastOn(_manifest.color));
    CANVAS->setTextDatum(middle_center);
    CANVAS->drawString(_manifest.glyph.c_str(), 28, CONTENT_Y + 23);
    CANVAS->setTextDatum(top_left);
    // Nom + version
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.text);
    char buf[34];
    truncateText(_manifest.name.c_str(), 120, buf, sizeof(buf));
    CANVAS->drawString(buf, 48, CONTENT_Y + 11);
    String curVer = REGISTRY.installedVersion(String(_manifest.id.c_str()));
    bool isUpd = curVer.length() > 0;
    CANVAS->setTextColor(isUpd ? t.amber : t.ok);
    String meta = String("v") + _manifest.version.c_str() + (isUpd ? " (MAJ)" : " (NOUVEAU)");
    CANVAS->drawString(meta.c_str(), 48, CONTENT_Y + 24);
    // Details
    CANVAS->setTextColor(t.sub);
    truncateText((String("Auteur: ") + _manifest.author.c_str()).c_str(), scrW() - 28, buf, sizeof(buf));
    CANVAS->drawString(buf, 14, CONTENT_Y + 42);
    char pbuf[32];
    CardApp::formatPermsShort(_manifest.permissions, pbuf, sizeof(pbuf));
    CANVAS->drawString((String("Perms: ") + pbuf).c_str(), 14, CONTENT_Y + 55);
    truncateText(_manifest.summary.c_str(), scrW() - 28, buf, sizeof(buf));
    CANVAS->setTextColor(t.text);
    CANVAS->drawString(buf, 14, CONTENT_Y + 69);
    if (_status.length() > 0) {
      CANVAS->setTextColor(t.danger);
      truncateText(_status.c_str(), scrW() - 28, buf, sizeof(buf));
      CANVAS->drawString(buf, 14, CONTENT_Y + 83);
    }
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("ENT=Installer  d=Suppr  ESC=Retour", 8, scrH() - 11);
  }

  void drawSuccess() {
    const Theme& t = th();
    clearBg();
    cardOutlined(10, CONTENT_Y + 12, scrW() - 20, 74,
                 t.surfaceContainer, t.ok, Shape::CARD);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextDatum(middle_center);
    CANVAS->setTextColor(t.ok);
    CANVAS->drawString("Installation reussie !", scrW() / 2, CONTENT_Y + 30);
    CANVAS->setTextColor(t.text);
    CANVAS->drawString(_manifest.name.c_str(), scrW() / 2, CONTENT_Y + 48);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("Ajoutee dans /cardos/application/", scrW() / 2, CONTENT_Y + 66);
    CANVAS->setTextDatum(top_left);
    CANVAS->drawString("ENT=Lancer  d=Suppr .capp  ESC=Fin", 8, scrH() - 11);
  }
};

AppBase* createAppInstallerApp() { return new AppInstallerApp(); }
