#include "apps/apps.h"
#include "core/wifi_mgr.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/audio.h"
#include "config.h"
#include <WiFi.h>
#include <stdio.h>

// =============================================================================
// Wi-Fi repense (3 onglets via Tab / Shift+Tab, 100% asynchrone, zero freeze)
// - Reseaux    : scan auto + barres signal 4 niveaux + cadenas + badge OK/SAV
// - Enregistres: gestion des reseaux connus (connecter / oublier)
// - Statut     : IP, passerelle, DNS, MAC, RSSI, auto-reconnexion, ON/OFF
// =============================================================================

static void drawWifiBars(int x, int y, int32_t rssi, uint32_t col, uint32_t dim) {
  int lvl = (rssi >= -55) ? 4 : (rssi >= -67) ? 3 : (rssi >= -78) ? 2 : 1;
  for (int b = 0; b < 4; b++) {
    int bh = 3 + b * 2;
    int bx = x + b * 4;
    int by = y + (9 - bh);
    CANVAS->fillRoundRect(bx, by, 3, bh, 1, b < lvl ? col : dim);
  }
}

static void drawSpinner(int cx, int cy, int r, uint32_t col, uint32_t track, uint32_t ms) {
  float a = (float)((ms / 4) % 360);
  CANVAS->drawArc(cx, cy, r, r - 3, 0.f, 360.f, track);
  CANVAS->drawArc(cx, cy, r, r - 3, a, a + 115.f, col);
}

class WifiApp : public AppBase {
public:
  const char* title() const override { return "Wi-Fi"; }
  bool wantsEsc() const override { return !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    _tab = 0;
    _sel = 0;
    _scroll = 0;
    if (!WIFI_MGR.isEnabled()) WIFI_MGR.setEnabled(true);
    if (WIFI_MGR.scanned().empty() && !WIFI_MGR.isScanning()) WIFI_MGR.startScan();
  }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      bool done = _prompt.update(in);
      draw();
      if (done) {
        if (!_prompt.cancelled) {
          WIFI_MGR.connect(_pendingSsid, _prompt.value, true);
          AudioFX::click();
        }
      } else {
        _prompt.draw();
      }
      return;
    }

    if (in.pTab) { _tab = (_tab + 1) % 3; _sel = 0; _scroll = 0; AudioFX::tabSwitch(); }
    if (in.pShiftTab) { _tab = (_tab + 2) % 3; _sel = 0; _scroll = 0; AudioFX::tabSwitch(); }

    if (WIFI_MGR.isScanning() && in.pressed('c')) {
      WIFI_MGR.cancelScan();
      AudioFX::back();
    }

    if (_tab == 0) updateScanTab(in);
    else if (_tab == 1) updateSavedTab(in);
    else updateStatusTab(in);

    draw();
  }

private:
  int _tab = 0; // 0=Reseaux, 1=Enregistres, 2=Statut
  int _sel = 0;
  int _scroll = 0;
  String _pendingSsid;
  TextPrompt _prompt;

  void updateScanTab(const InputState& in) {
    if (in.pressed('r')) {
      if (WIFI_MGR.startScan()) AudioFX::click();
      else AudioFX::err();
      return;
    }
    if (in.pressed('x') && WIFI_MGR.isConnected()) {
      WIFI_MGR.disconnect(true);
      toast("Deconnecte", 1100);
      AudioFX::back();
      return;
    }
    const auto& nets = WIFI_MGR.scanned();
    int n = (int)nets.size();
    if (n == 0) return;
    if (in.pDown) { _sel = (_sel + 1) % n; AudioFX::navTick(); }
    if (in.pUp)   { _sel = (_sel - 1 + n) % n; AudioFX::navTick(); }
    if (in.pEnter || in.pSpace) {
      const ScannedNet& net = nets[(size_t)_sel];
      if (net.enc == WIFI_AUTH_OPEN) {
        WIFI_MGR.connect(net.ssid, "", true);
        AudioFX::click();
      } else {
        _pendingSsid = net.ssid;
        _prompt.open("Cle " + net.ssid, WIFI_MGR.passwordFor(net.ssid), true, 63);
      }
    }
  }

  void updateSavedTab(const InputState& in) {
    const auto& saved = WIFI_MGR.saved();
    int n = (int)saved.size();
    if (n == 0) return;
    if (_sel >= n) _sel = n - 1;
    if (in.pDown) { _sel = (_sel + 1) % n; AudioFX::navTick(); }
    if (in.pUp)   { _sel = (_sel - 1 + n) % n; AudioFX::navTick(); }
    if (in.pEnter || in.pSpace) {
      const SavedNet& sn = saved[(size_t)_sel];
      WIFI_MGR.connect(sn.ssid, sn.pass, false);
      toast("Connexion " + sn.ssid, 1200);
      AudioFX::click();
      _tab = 2;
    } else if (in.pDel || in.pressed('x')) {
      String ssid = saved[(size_t)_sel].ssid;
      WIFI_MGR.forgetNetwork(ssid);
      toast("Oublie: " + ssid, 1200);
      AudioFX::back();
      if (_sel >= (int)WIFI_MGR.saved().size() && _sel > 0) _sel--;
    }
  }

  void updateStatusTab(const InputState& in) {
    if (in.pDown) { _sel = (_sel + 1) % 3; AudioFX::navTick(); }
    if (in.pUp)   { _sel = (_sel - 1 + 3) % 3; AudioFX::navTick(); }
    if (in.pEnter || in.pSpace) {
      if (_sel == 0) {
        WIFI_MGR.setEnabled(!WIFI_MGR.isEnabled());
        toast(WIFI_MGR.isEnabled() ? "Wi-Fi ON" : "Wi-Fi OFF", 1100);
        AudioFX::ok();
      } else if (_sel == 1) {
        bool nv = !SYS.s.wifiAutoBoot;
        SYS.setWifiAutoBoot(nv);
        WIFI_MGR.autoReconnect = nv;
        toast(nv ? "Auto-reconn. ON" : "Auto-reconn. OFF", 1200);
        AudioFX::ok();
      } else {
        if (WIFI_MGR.isConnected()) {
          WIFI_MGR.disconnect(true);
          toast("Deconnecte", 1100);
          AudioFX::back();
        } else {
          WIFI_MGR.connectBestSaved();
          AudioFX::click();
        }
      }
    }
  }

  void draw() {
    const Theme& t = th();
    clearBg();
    static const char* const TABS[3] = {"Reseaux", "Connus", "Statut"};
    drawTabBar(TABS, 3, _tab, CONTENT_Y + 1);
    if (_tab == 0) drawScanTab();
    else if (_tab == 1) drawSavedTab();
    else drawStatusTab();
  }

  void drawScanTab() {
    const Theme& t = th();
    if (WIFI_MGR.isConnecting()) {
      drawSpinner(scrW() / 2, CONTENT_Y + 46, 12, t.primary, t.surfaceContainerHighest, millis());
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString("Connexion...", scrW() / 2, CONTENT_Y + 70);
      progressBar(36, CONTENT_Y + 84, scrW() - 72, 5, WIFI_MGR.connectElapsedMs() / 12000.f, t.primary);
      CANVAS->setTextDatum(top_left);
      return;
    }
    if (WIFI_MGR.isScanning()) {
      drawSpinner(scrW() / 2, CONTENT_Y + 48, 12, t.primary, t.surfaceContainerHighest, millis());
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString("Scan Wi-Fi...", scrW() / 2, CONTENT_Y + 72);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("c = annuler", scrW() / 2, CONTENT_Y + 86);
      CANVAS->setTextDatum(top_left);
      return;
    }
    const auto& nets = WIFI_MGR.scanned();
    int n = (int)nets.size();
    int y0 = CONTENT_Y + 19;
    if (n == 0) {
      cardOutlined(10, y0 + 12, scrW() - 20, 48, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("Aucun reseau — r pour scanner", scrW() / 2, y0 + 36);
      CANVAS->setTextDatum(top_left);
    } else {
      const int rowH = 19;
      int vis = (scrH() - y0 - 14) / rowH;
      if (vis < 1) vis = 1;
      if (_sel < _scroll) _scroll = _sel;
      if (_sel >= _scroll + vis) _scroll = _sel - vis + 1;
      char buf[28];
      for (int i = 0; i < vis; i++) {
        int idx = _scroll + i;
        if (idx >= n) break;
        const ScannedNet& net = nets[(size_t)idx];
        int y = y0 + i * rowH;
        bool sel = (idx == _sel);
        bool isCur = WIFI_MGR.isConnected() && WiFi.SSID() == net.ssid;
        if (sel) {
          CANVAS->fillRoundRect(5, y, scrW() - 10, rowH - 2, Shape::INNER, t.surfaceContainerHigh);
          CANVAS->drawRoundRect(5, y, scrW() - 10, rowH - 2, Shape::INNER, isCur ? t.ok : t.primary);
        }
        drawWifiBars(10, y + 4, net.rssi, isCur ? t.ok : t.primary, t.outlineVariant);
        truncateText(net.ssid.c_str(), 126, buf, sizeof(buf));
        CANVAS->setFont(&fonts::Font2);
        CANVAS->setTextColor(isCur ? t.ok : (sel ? t.onPrimaryContainer : t.text));
        CANVAS->drawString(buf, 30, y + 2);
        if (isCur) drawBadge(scrW() - 34, y + 2, "OK", t.ok, contrastOn(t.ok));
        else if (WIFI_MGR.isSaved(net.ssid)) drawBadge(scrW() - 38, y + 2, "SAV", t.primaryContainer, t.onPrimaryContainer);
        else if (net.enc != WIFI_AUTH_OPEN) {
          CANVAS->setTextDatum(top_right);
          CANVAS->setTextColor(t.sub);
          CANVAS->drawString("SEC", scrW() - 10, y + 2);
          CANVAS->setTextDatum(top_left);
        }
      }
    }
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("ENT:Conn  r:Scan  x:Deco  Tab:Onglet", 6, scrH() - 11);
  }

  void drawSavedTab() {
    const Theme& t = th();
    const auto& saved = WIFI_MGR.saved();
    int n = (int)saved.size();
    int y0 = CONTENT_Y + 20;
    if (n == 0) {
      cardOutlined(10, y0 + 12, scrW() - 20, 48, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("Aucun reseau enregistre", scrW() / 2, y0 + 36);
      CANVAS->setTextDatum(top_left);
      return;
    }
    const int rowH = 19;
    int vis = (scrH() - y0 - 14) / rowH;
    if (vis < 1) vis = 1;
    if (_sel < _scroll) _scroll = _sel;
    if (_sel >= _scroll + vis) _scroll = _sel - vis + 1;
    char buf[30];
    for (int i = 0; i < vis; i++) {
      int idx = _scroll + i;
      if (idx >= n) break;
      const SavedNet& sn = saved[(size_t)idx];
      int y = y0 + i * rowH;
      bool sel = (idx == _sel);
      bool isCur = WIFI_MGR.isConnected() && WiFi.SSID() == sn.ssid;
      if (sel) {
        CANVAS->fillRoundRect(5, y, scrW() - 10, rowH - 2, Shape::INNER, t.surfaceContainerHigh);
        CANVAS->drawRoundRect(5, y, scrW() - 10, rowH - 2, Shape::INNER, isCur ? t.ok : t.primary);
      }
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(isCur ? t.ok : t.text);
      truncateText(sn.ssid.c_str(), 155, buf, sizeof(buf));
      CANVAS->drawString(buf, 11, y + 2);
      if (isCur) drawBadge(scrW() - 34, y + 2, "OK", t.ok, contrastOn(t.ok));
    }
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("ENT:Connecter  Del/x:Oublier", 6, scrH() - 11);
  }

  void drawStatusTab() {
    const Theme& t = th();
    int y0 = CONTENT_Y + 19;
    cardOutlined(6, y0, scrW() - 12, 46, t.surfaceContainer, t.outlineVariant, Shape::CARD);
    CANVAS->setFont(&fonts::Font2);
    bool conn = WIFI_MGR.isConnected();
    CANVAS->setTextColor(conn ? t.ok : t.amber);
    char hdr[40];
    snprintf(hdr, sizeof(hdr), "%s", WIFI_MGR.statusLabel().c_str());
    CANVAS->drawString(hdr, 12, y0 + 5);
    CANVAS->setTextColor(t.sub);
    if (conn) {
      String l1 = "IP " + WiFi.localIP().toString() + "  " + String(WiFi.RSSI()) + "dBm";
      String l2 = "GW " + WiFi.gatewayIP().toString() + "  CH" + String(WiFi.channel());
      CANVAS->drawString(l1.c_str(), 12, y0 + 18);
      CANVAS->drawString(l2.c_str(), 12, y0 + 30);
    } else {
      uint32_t wait = WIFI_MGR.nextRetryInSec();
      String l1 = "MAC " + WiFi.macAddress();
      String l2 = wait > 0 ? (String("Reessai auto dans ") + wait + "s") : String("Aucun reseau actif");
      CANVAS->drawString(l1.c_str(), 12, y0 + 18);
      CANVAS->drawString(l2.c_str(), 12, y0 + 30);
    }
    const char* rows[3] = {"Radio Wi-Fi", "Auto-reconnexion", conn ? "Deconnecter" : "Reconn. favori"};
    const char* vals[3] = {
      WIFI_MGR.isEnabled() ? "ON" : "OFF",
      SYS.s.wifiAutoBoot ? "ON" : "OFF",
      conn ? "DECO" : "AUTO"
    };
    int ry = y0 + 50;
    for (int i = 0; i < 3; i++) {
      bool sel = (_sel == i);
      CANVAS->fillRoundRect(6, ry, scrW() - 12, 14, Shape::INNER,
                            sel ? t.surfaceContainerHigh : t.surfaceContainerLow);
      if (sel) CANVAS->drawRoundRect(6, ry, scrW() - 12, 14, Shape::INNER, t.primary);
      CANVAS->setTextColor(sel ? t.primary : t.text);
      CANVAS->drawString(rows[i], 12, ry + 1);
      CANVAS->setTextDatum(top_right);
      CANVAS->setTextColor(sel ? t.onPrimaryContainer : t.sub);
      CANVAS->drawString(vals[i], scrW() - 12, ry + 1);
      CANVAS->setTextDatum(top_left);
      ry += 16;
    }
  }
};

AppBase* createWifiApp() { return new WifiApp(); }
