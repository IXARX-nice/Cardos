#include "apps/apps.h"
#include "core/appregistry.h"
#include "core/capp.h"
#include "core/storage.h"
#include "core/system.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/audio.h"
#include "config.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <SD.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdio.h>
#include <vector>

// =============================================================================
// App Store — Catalogue distant de paquets .capp (GitHub / HTTPS custom)
// - Charge index.json de facon asynchrone (spinner fluide, zero freeze).
// - Telecharge EXCLUSIVEMENT vers SD:/cardos/download/<id>-<ver>.capp
//   (via .part puis rename atomique). L'installation passe par App Installer.
// =============================================================================

struct StoreTaskState {
  volatile bool running = false;
  volatile bool done = false;
  volatile bool ok = false;
  volatile bool cancel = false;
  volatile int mode = 0; // 0=catalog, 1=download
  volatile uint32_t bytesGot = 0;
  volatile uint32_t bytesTot = 0;
  String url;
  String destPath;
  String payload;
  String err;
};

static StoreTaskState g_st;

static void storeWorkerTask(void* /*arg*/) {
  String url = g_st.url;
  String dest = g_st.destPath;
  int mode = g_st.mode;
  g_st.bytesGot = 0;
  g_st.bytesTot = 0;
  g_st.payload = "";
  g_st.err = "";
  bool ok = false;

  if (WiFi.status() != WL_CONNECTED) {
    g_st.err = L3("Wi-Fi non connecte", "Wi-Fi disconnected", "Wi-Fi disconnesso");
  } else {
    HTTPClient http;
    WiFiClientSecure sec;
    WiFiClient plain;
    http.setTimeout(8000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    bool began = false;
    if (url.startsWith("https://")) {
      sec.setInsecure();
      began = http.begin(sec, url);
    } else if (url.startsWith("http://")) {
      began = http.begin(plain, url);
    } else {
      g_st.err = L3("URL invalide", "Invalid URL", "URL non valido");
    }
    if (began) {
      int code = http.GET();
      if (code == 200) {
        if (mode == 0) {
          String body = http.getString();
          if (body.length() > 32768) {
            g_st.err = L3("Catalogue trop volumineux", "Catalog too large", "Catalogo troppo grande");
          } else {
            g_st.payload = body;
            ok = true;
          }
        } else {
          // Streaming download vers .capp.part puis rename
          if (!STO.sdOk) {
            g_st.err = L3("Carte SD absente", "SD card missing", "Scheda SD assente");
          } else {
            int tot = http.getSize();
            if (tot > 0) g_st.bytesTot = (uint32_t)tot;
            String part = dest + ".part";
            STO.ensureParentDirs(&SD, part);
            File f = SD.open(part.c_str(), "w");
            if (!f) {
              g_st.err = L3("Echec ouverture SD", "SD open failed", "Apertura SD fallita");
            } else {
              WiFiClient* stream = http.getStreamPtr();
              uint8_t buf[512];
              uint32_t total = 0;
              uint32_t lastRx = millis();
              while (http.connected() && (tot < 0 || total < (uint32_t)tot)) {
                if (g_st.cancel) break;
                size_t av = stream->available();
                if (av > 0) {
                  size_t toRead = av > sizeof(buf) ? sizeof(buf) : av;
                  int rd = stream->readBytes(buf, toRead);
                  if (rd > 0) {
                    f.write(buf, (size_t)rd);
                    total += (uint32_t)rd;
                    g_st.bytesGot = total;
                    lastRx = millis();
                    if (total > 131072) { g_st.err = L3("Paquet > 128 Ko", "Package > 128 KB", "Pacchetto > 128 KB"); break; }
                  }
                } else {
                  if (millis() - lastRx > 6000) break;
                  delay(5);
                }
              }
              f.close();
              if (g_st.cancel || g_st.err.length() > 0 || total == 0) {
                SD.remove(part.c_str());
                if (g_st.err.length() == 0 && !g_st.cancel) g_st.err = L3("Telechargement vide", "Empty download", "Download vuoto");
              } else {
                if (SD.exists(dest.c_str())) SD.remove(dest.c_str());
                if (SD.rename(part.c_str(), dest.c_str())) ok = true;
                else g_st.err = L3("Rename final echoue", "Final rename failed", "Rinomina finale fallita");
              }
            }
          }
        }
      } else {
        g_st.err = String("HTTP ") + code;
      }
      http.end();
    } else if (g_st.err.length() == 0) {
      g_st.err = L3("Connexion impossible", "Connection failed", "Connessione fallita");
    }
  }
  g_st.ok = ok;
  g_st.done = true;
  g_st.running = false;
  vTaskDelete(nullptr);
}

class AppStoreApp : public AppBase {
public:
  const char* title() const override { return "Store"; }
  bool wantsEsc() const override { return true; }

  void onEnter() override {
    REGISTRY.reload();
    _tab = 0;
    _sel = 0;
    _scroll = 0;
    _spin = 0.f;
    _dlMsg = "";
    _err = "";
    _catalog.clear();
    _filtered.clear();
    startCatalogFetch();
  }

  void onExit() override {
    if (g_st.running) g_st.cancel = true;
  }

  void onUpdate(const InputState& in) override {
    _spin += in.dt * 260.f;
    if (_spin >= 360.f) _spin -= 360.f;

    if (g_st.done) {
      g_st.done = false;
      if (g_st.mode == 0) {
        if (g_st.ok) {
          _catalog.clear();
          if (CardApp::parseStoreIndexJson(g_st.payload.c_str(), g_st.payload.length(), _catalog)) {
            _err = "";
            applyFilter();
          } else {
            _err = L3("Catalogue JSON invalide", "Invalid catalog JSON", "JSON catalogo invalido");
          }
          g_st.payload = "";
        } else {
          _err = g_st.err;
        }
      } else {
        if (g_st.ok) {
          _dlMsg = L3("Telecharge -> /cardos/download/", "Downloaded -> /cardos/download/", "Scaricato -> /cardos/download/");
          toast(L3("Pret dans App Installer !", "Ready in App Installer!", "Pronto in App Installer!"), 2000);
          AudioFX::notify();
        } else {
          _err = g_st.err;
          toast(g_st.err, 1800);
          AudioFX::err();
        }
      }
    }

    if (!g_st.running) {
      if (in.pTab) { _tab = (_tab + 1) % 4; applyFilter(); AudioFX::tabSwitch(); }
      if (in.pShiftTab) { _tab = (_tab + 3) % 4; applyFilter(); AudioFX::tabSwitch(); }
      if (in.pressed('r')) startCatalogFetch();
      int n = (int)_filtered.size();
      if (n > 0) {
        if (in.pDown) { _sel = (_sel + 1) % n; AudioFX::navTick(); }
        if (in.pUp)   { _sel = (_sel - 1 + n) % n; AudioFX::navTick(); }
        if (in.pEnter || in.pSpace) startDownload(_filtered[(size_t)_sel]);
      }
    }
    draw();
  }

private:
  int _tab = 0; // 0=Tous, 1=Outils, 2=Jeux, 3=Maj
  int _sel = 0;
  int _scroll = 0;
  float _spin = 0.f;
  String _err;
  String _dlMsg;
  std::vector<CardApp::StoreEntry> _catalog;
  std::vector<int> _filtered;

  void startCatalogFetch() {
    if (g_st.running) return;
    if (WiFi.status() != WL_CONNECTED) {
      _err = L3("Connectez le Wi-Fi d'abord", "Connect Wi-Fi first", "Connetti prima il Wi-Fi");
      return;
    }
    _err = "";
    _dlMsg = "";
    g_st.cancel = false;
    g_st.done = false;
    g_st.ok = false;
    g_st.mode = 0;
    g_st.url = SYS.activeStoreUrl();
    g_st.destPath = "";
    g_st.running = true;
    xTaskCreate(storeWorkerTask, "store_dl", 8192, nullptr, 1, nullptr);
  }

  void startDownload(int catIdx) {
    if (g_st.running || catIdx < 0 || catIdx >= (int)_catalog.size()) return;
    if (!STO.sdOk) { toast(L3("Carte SD requise", "SD card required", "Scheda SD richiesta"), 1600); AudioFX::err(); return; }
    const auto& e = _catalog[(size_t)catIdx];
    _err = "";
    _dlMsg = "";
    g_st.cancel = false;
    g_st.done = false;
    g_st.ok = false;
    g_st.mode = 1;
    g_st.url = e.downloadUrl.c_str();
    g_st.destPath = String(DIR_DOWNLOAD) + "/" + e.id.c_str() + "-" + e.version.c_str() + ".capp";
    g_st.running = true;
    xTaskCreate(storeWorkerTask, "store_dl", 8192, nullptr, 1, nullptr);
  }

  void applyFilter() {
    _filtered.clear();
    for (int i = 0; i < (int)_catalog.size(); i++) {
      const auto& e = _catalog[(size_t)i];
      if (_tab == 0) _filtered.push_back(i);
      else if (_tab == 1 && e.category == "outil") _filtered.push_back(i);
      else if (_tab == 2 && e.category == "jeu") _filtered.push_back(i);
      else if (_tab == 3) {
        String inst = REGISTRY.installedVersion(String(e.id.c_str()));
        if (inst.length() > 0 && inst != String(e.version.c_str())) _filtered.push_back(i);
      }
    }
    _sel = 0;
    _scroll = 0;
  }

  void draw() {
    const Theme& t = th();
    clearBg();
    const char* TABS[4] = {L3("Tous", "All", "Tutti"), L3("Outils", "Tools", "Strum."), L3("Jeux", "Games", "Giochi"), L3("Maj", "Upd", "Agg")};
    drawTabBar(TABS, 4, _tab, CONTENT_Y + 1);

    if (g_st.running) {
      int cx = scrW() / 2;
      int cy = CONTENT_Y + 46;
      CANVAS->drawArc(cx, cy, 13, 10, _spin, _spin + 220.f, t.primary);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(g_st.mode == 0 ? L3("Chargement catalogue...", "Loading catalog...", "Caricamento catalogo...") : L3("Telechargement .capp...", "Downloading .capp...", "Scaricamento .capp..."),
                         cx, cy + 24);
      if (g_st.mode == 1) {
        float frac = (g_st.bytesTot > 0) ? ((float)g_st.bytesGot / (float)g_st.bytesTot) : 0.35f;
        progressBar(40, cy + 38, scrW() - 80, 6, frac, t.primary);
      }
      CANVAS->setTextDatum(top_left);
      return;
    }

    if (_err.length() > 0 && _catalog.empty()) {
      cardOutlined(10, CONTENT_Y + 26, scrW() - 20, 58,
                   t.surfaceContainer, t.amber, Shape::CARD);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(t.amber);
      CANVAS->drawString(_err.c_str(), scrW() / 2, CONTENT_Y + 48);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(L3("r = Reessayer  Tab = Filtrer", "r = Retry  Tab = Filter", "r = Riprova  Tab = Filtra"), scrW() / 2, CONTENT_Y + 66);
      CANVAS->setTextDatum(top_left);
      return;
    }

    int n = (int)_filtered.size();
    if (n == 0) {
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(t.sub);
      CANVAS->setFont(&fonts::Font0); CANVAS->drawString(tr(StrId::EMPTY), scrW() / 2, CONTENT_Y + 56);
      CANVAS->setTextDatum(top_left);
      return;
    }

    const int rowH = 22;
    int y0 = CONTENT_Y + 20;
    int vis = (scrH() - y0 - 15) / rowH;
    if (vis < 1) vis = 1;
    if (_sel < _scroll) _scroll = _sel;
    if (_sel >= _scroll + vis) _scroll = _sel - vis + 1;

    char buf[34];
    for (int i = 0; i < vis; i++) {
      int idx = _scroll + i;
      if (idx >= n) break;
      const auto& e = _catalog[(size_t)_filtered[(size_t)idx]];
      int y = y0 + i * rowH;
      bool sel = (idx == _sel);
      if (sel) {
        CANVAS->fillRoundRect(6, y, scrW() - 12, rowH - 2, Shape::INNER, t.surfaceContainerHigh);
        CANVAS->drawRoundRect(6, y, scrW() - 12, rowH - 2, Shape::INNER, e.color);
      }
      CANVAS->fillRoundRect(10, y + 3, 18, 14, 4, e.color);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(contrastOn(e.color));
      CANVAS->drawString(e.glyph.c_str(), 19, y + 10);
      CANVAS->setTextDatum(top_left);
      truncateText(e.name.c_str(), 120, buf, sizeof(buf));
      CANVAS->setTextColor(sel ? t.onPrimaryContainer : t.text);
      CANVAS->drawString(buf, 33, y + 3);
      String cur = REGISTRY.installedVersion(String(e.id.c_str()));
      if (cur.length() > 0 && cur == String(e.version.c_str()))
        drawBadge(scrW() - 36, y + 3, "OK", t.ok, contrastOn(t.ok));
      else if (cur.length() > 0)
        drawBadge(scrW() - 40, y + 3, L3("MAJ", "UPD", "AGG"), t.amber, contrastOn(t.amber));
      else {
        char vbuf[16];
        snprintf(vbuf, sizeof(vbuf), "v%s", e.version.c_str());
        CANVAS->setTextDatum(top_right);
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(vbuf, scrW() - 10, y + 3);
        CANVAS->setTextDatum(top_left);
      }
    }
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(_dlMsg.length() > 0 ? t.ok : t.sub);
    if (_dlMsg.length() > 0) drawFooterBar(_dlMsg.c_str(), t.primary);
    else drawFooterBar(tr(StrId::FTR_STORE));
  }
};

AppBase* createAppStoreApp() { return new AppStoreApp(); }
