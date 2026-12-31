#include <Arduino.h>
#include <SD.h>
#include <M5Cardputer.h>
#include "config.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/audio.h"
#include "core/storage.h"
#include "core/input.h"
#include "core/anim.h"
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
static SlidePanel g_appEnterAnim;

static void closeApp() {
  if (g_app) {
    g_app->onExit();
    delete g_app;
    g_app = nullptr;
  }
  resetInputEdges();
  resetListCursorAnim();
  if (g_launcher) g_launcher->onFocus();
}

static void bootSplash() {
  const Theme& t = SYS.theme();
  uint32_t t0 = millis();
  constexpr uint32_t DUR = 950;
  while (millis() - t0 < DUR) {
    M5Cardputer.update();
    float f = (float)(millis() - t0) / (float)DUR;
    float e = easeOutExpo(f);
    clearBg();
    int w = 166, h = 68;
    int x = (scrW() - w) / 2;
    int y = (scrH() - h) / 2 - 4 + (int)((1.f - e) * 14.f);
    CANVAS->fillRoundRect(x, y, w, h, Shape::SHEET, t.surfaceContainerLow);
    CANVAS->drawRoundRect(x, y, w, h, Shape::SHEET, t.primary);
    CANVAS->fillRect(x + 14, y, 36, 2, t.primary);

    CANVAS->setTextFont(&fonts::FreeSans9pt7b);
    CANVAS->setTextColor(t.primary);
    CANVAS->setTextDatum(middle_center);
    CANVAS->drawString(CARDOS_NAME, scrW() / 2, y + 22);
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString("v" CARDOS_VERSION "  ESP32-S3  240x135", scrW() / 2, y + 39);
    CANVAS->setTextDatum(top_left);
    progressBar(x + 14, y + h - 13, w - 28, 5, easeOutCubic(f), t.primary);
    CANVAS->pushSprite(0, 0);
    delay(16);
  }
}

void setup() {
  Serial.begin(115200);
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true); // true = clavier actif (TCA8418 sur l'ADV)

  SYS.begin();     // reglages NVS + luminosite + volume
  uiInit();        // sprite double-buffer 240x135
  STO.begin();     // SD (SPI2) + LittleFS, creation des dossiers
  AudioFX::init(); // formes d'onde + volume

  buildAppRegistry(g_apps);
  g_launcher = new Launcher(g_apps);
  g_appEnterAnim.openDur = 0.16f;
  g_appEnterAnim.snapOpen();

  bootSplash();
  AudioFX::bootChime();
  toast("CardOS pret  G0=Menu", 2000);
}

void loop() {
  M5Cardputer.update();

  // Bouton G0 : centre de controle global (appui court)
  bool g0Clicked = M5Cardputer.BtnA.wasClicked();

  // En mode menu rapide ou launcher, la saisie directe WASD / ;.,/ / ` est active.
  // Dans une app, elle est desactivee seulement si l'app demande du texte libre.
  bool textMode = (!g_quick.active && g_app && g_app->wantsTextInput());
  pollInput(g_in, textMode, g0Clicked);

  if (g0Clicked) {
    g_quick.toggle();
    g_in.consumeNav();
  }

  // Verrouillage clavier : avale les touches sauf dans le menu rapide
  InputState in = g_in;
  if (SYS.s.kbdLock && !g_quick.active) {
    in.consumeNav();
    in.up = in.down = in.left = in.right = false;
    in.enter = in.esc = in.tab = in.backspace = in.del = in.space = false;
  }

  // --- Menu rapide G0 : met l'app en pause et empeche toute fuite d'input ---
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
        SYS.deepSleep();
        break;
      case QuickAction::Reboot:
        closeApp();
        SYS.reboot();
        break;
      default:
        break;
    }
    if (g_quick.active) {
      if (!g_app) {
        g_launcher->draw();
        drawStatusBar("CardOS ADV");
      } else {
        clearBg();
        if (!g_app->fullscreen()) drawStatusBar(g_app->title());
      }
      g_quick.draw();
      drawToast(in.dt);
      CANVAS->pushSprite(0, 0);
      delay(16);
      return;
    }
    // Le menu vient de se fermer ce frame : purge les fronts residuels
    // pour ne JAMAIS fermer l'app ni lancer une tuile par accident !
    in.consumeNav();
  } else {
    g_quick.tickAnim(in.dt);
  }

  // --- Lampe torche : ecran blanc luminosite max ---
  if (SYS.s.torch) {
    CANVAS->fillScreen(0xFFFFFF);
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(0x555555);
    CANVAS->setTextDatum(bottom_center);
    CANVAS->drawString("TORCHE — G0 pour le menu", scrW() / 2, scrH() - 5);
    CANVAS->setTextDatum(top_left);
    CANVAS->pushSprite(0, 0);
    delay(24);
    return;
  }

  // --- Rendu principal ---
  clearBg();
  g_appEnterAnim.update(in.dt);

  if (g_app) {
    if (in.pEsc && g_app->wantsEsc()) {
      AudioFX::back();
      closeApp();
      g_launcher->draw();
      drawStatusBar("CardOS ADV");
    } else {
      g_app->onUpdate(in);
      if (g_app && g_app->finished) {
        closeApp();
        g_launcher->draw();
        drawStatusBar("CardOS ADV");
      } else if (g_app && !g_app->fullscreen()) {
        drawStatusBar(g_app->title());
      }
    }
  } else {
    int idx = g_launcher->update(in);
    g_launcher->draw();
    drawStatusBar("CardOS ADV");
    if (idx >= 0 && idx < (int)g_apps.size()) {
      g_app = g_apps[idx].create();
      if (g_app) {
        resetInputEdges();
        resetListCursorAnim();
        g_app->onEnter();
        g_appEnterAnim.snapClosed();
        g_appEnterAnim.open();
      }
    }
  }

  // Si QuickMenu est en cours de fermeture animee, termine le slide proprement
  if (g_quick.isVisible()) g_quick.draw();

  // Capture d'ecran demandee depuis le menu rapide (frame propre)
  if (g_pendingShot) {
    g_pendingShot = false;
    if (SYS.screenshot(*CANVAS)) toast("Capture sauvee " DIR_SHOTS);
    else toast("Capture impossible (SD ?)");
  }

  drawToast(in.dt);
  CANVAS->pushSprite(0, 0);

  // Alerte batterie faible (une fois par minute)
  if (millis() - g_lastLowBatBeep > 60000) {
    int lvl = SYS.batteryLevel();
    if (lvl >= 0 && lvl <= 12 && !SYS.charging()) {
      g_lastLowBatBeep = millis();
      AudioFX::lowBattery();
      toast("Batterie faible " + String(lvl) + "%", 2400);
    }
  }
  delay(8);
}
