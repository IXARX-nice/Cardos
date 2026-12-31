#include <Arduino.h>
#include <SD.h>
#include <M5Cardputer.h>
#include "config.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/audio.h"
#include "core/storage.h"
#include "core/input.h"
#include "ui/launcher.h"
#include "ui/quickmenu.h"
#include "apps/apps.h"

static std::vector<AppDef> g_apps;
static Launcher* g_launcher = nullptr;
static QuickMenu g_quick;
static AppBase* g_app = nullptr;
static InputState g_in;
static bool g_pendingShot = false;
static uint32_t g_lastLowBatBeep = 0;

static void closeApp() {
  if (g_app) {
    g_app->onExit();
    delete g_app;
    g_app = nullptr;
  }
}

static void bootSplash() {
  const Theme& t = SYS.theme();
  uint32_t t0 = millis();
  while (millis() - t0 < 1100) {
    M5Cardputer.update();
    float f = (millis() - t0) / 1100.f;
    clearBg();
    int w = 150, h = 64;
    int x = (scrW() - w) / 2, y = (scrH() - h) / 2 - 6;
    CANVAS->fillRoundRect(x, y, w, h, 18, t.surface);
    CANVAS->drawRoundRect(x, y, w, h, 18, mixColor(t.accent, t.surface, 0.4f));
    CANVAS->setTextFont(&fonts::FreeSans9pt7b);
    CANVAS->setTextColor(t.accent);
    CANVAS->setTextDatum(middle_center);
    CANVAS->drawString(CARDOS_NAME, scrW() / 2, y + 22);
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("v" CARDOS_VERSION " — M5Cardputer ADV", scrW() / 2, y + 38);
    CANVAS->setTextDatum(top_left);
    progressBar(x + 14, y + h - 12, w - 28, 6, easeOutCubic(f), t.accent);
    CANVAS->pushSprite(0, 0);
    delay(16);
  }
}

void setup() {
  Serial.begin(115200);
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true); // true = clavier actif (TCA8418 sur l'ADV)

  SYS.begin();          // reglages NVS + luminosite + volume
  uiInit();             // sprite double-buffer 240x135
  STO.begin();          // SD (SPI2) + LittleFS, creation des dossiers
  AudioFX::init();      // formes d'onde + volume

  buildAppRegistry(g_apps);
  g_launcher = new Launcher(g_apps);

  bootSplash();
  AudioFX::bootChime();
  toast("CardOS pret — G0 = menu rapide", 2200);
}

void loop() {
  M5Cardputer.update();
  pollInput(g_in);

  // --- Bouton G0 : menu rapide global (appui court), quelle que soit l'app ---
  if (M5Cardputer.BtnA.wasClicked()) {
    g_quick.toggle();
  }

  // Verrouillage clavier : on avale les touches sauf dans le menu rapide
  InputState in = g_in;
  if (SYS.s.kbdLock && !g_quick.active) {
    InputState empty;
    empty.now = in.now;
    in = empty;
  }

  // --- Menu rapide ouvert : l'app est en pause, on dessine l'overlay ---
  if (g_quick.active) {
    QuickAction qa = g_quick.update(in);
    switch (qa) {
      case QuickAction::Home:
        closeApp();
        break;
      case QuickAction::Screenshot:
        g_pendingShot = true;
        break;
      case QuickAction::Sleep:
        closeApp();
        SYS.deepSleep(); // ne revient pas (reboot au reveil)
        break;
      default:
        break;
    }
    if (g_quick.active) {
      g_quick.draw(); // le sprite conserve la frame precedente dessous
      CANVAS->pushSprite(0, 0);
      delay(20);
      return;
    }
    // menu ferme ce frame : on retombe sur le rendu normal ci-dessous
  }

  // --- Lampe torche : ecran blanc luminosite max ---
  if (SYS.s.torch) {
    CANVAS->fillScreen(0xFFFFFF);
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(0x888888);
    CANVAS->setTextDatum(bottom_center);
    CANVAS->drawString("TORCHE — G0 pour le menu", scrW() / 2, scrH() - 4);
    CANVAS->setTextDatum(top_left);
    CANVAS->pushSprite(0, 0);
    delay(30);
    return;
  }

  // --- Rendu normal ---
  clearBg();
  if (g_app) {
    if (!g_app->fullscreen()) drawStatusBar(g_app->title());
    if (in.pEsc && g_app->wantsEsc()) {
      AudioFX::back();
      closeApp();
    } else {
      g_app->onUpdate(in);
      if (g_app && g_app->finished) closeApp();
      else if (g_app && !g_app->fullscreen()) drawStatusBar(g_app->title());
    }
  } else {
    drawStatusBar("CardOS ADV");
    int idx = g_launcher->update(in);
    g_launcher->draw();
    // Le launcher redessine le fond : on repousse la barre de statut par-dessus
    drawStatusBar("CardOS ADV");
    if (idx >= 0 && idx < (int)g_apps.size()) {
      g_app = g_apps[idx].create();
      if (g_app) g_app->onEnter();
    }
  }

  // Capture d'ecran demandee depuis le menu rapide (frame propre, sans overlay)
  if (g_pendingShot) {
    g_pendingShot = false;
    if (SYS.screenshot(*CANVAS)) toast("Capture sauvee dans " DIR_SHOTS);
    else toast("Capture impossible (SD ?)");
  }

  drawToast();
  CANVAS->pushSprite(0, 0);

  // Alerte batterie faible (une fois par minute)
  if (millis() - g_lastLowBatBeep > 60000) {
    int lvl = SYS.batteryLevel();
    if (lvl >= 0 && lvl <= 12 && !SYS.charging()) {
      g_lastLowBatBeep = millis();
      AudioFX::lowBattery();
      toast("Batterie faible: " + String(lvl) + "%", 2600);
    }
  }
  delay(6);
}
