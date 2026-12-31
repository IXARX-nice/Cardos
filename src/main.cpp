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
#include "core/appregistry.h"
#include "ui/launcher.h"
#include "ui/quickmenu.h"
#include "apps/apps.h"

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

static void launchApp(const RegisteredApp& ra) {
  closeApp();
  g_app = REGISTRY.createInstance(ra);
  if (g_app) {
    resetInputEdges();
    resetListCursorAnim();
    g_app->onEnter();
    g_appEnterAnim.snapClosed();
    g_appEnterAnim.open();
  }
}

static void bootSplash() {
  const Theme& t = SYS.theme();
  uint32_t t0 = millis();
  constexpr uint32_t DUR = 900;
  while (millis() - t0 < DUR) {
    M5Cardputer.update();
    float f = (float)(millis() - t0) / (float)DUR;
    float e = easeOutExpo(f);
    clearBg();
    int w = 168, h = 68;
    int x = (scrW() - w) / 2;
    int y = (scrH() - h) / 2 - 4 + (int)((1.f - e) * 14.f);
    CANVAS->fillRoundRect(x, y, w, h, Shape::SHEET, t.surfaceContainerLow);
    CANVAS->drawRoundRect(x, y, w, h, Shape::SHEET, t.primary);
    CANVAS->fillRect(x + 14, y, 36, 2, t.primary);
    CANVAS->setFont(&fonts::FreeSans9pt7b);
    CANVAS->setTextColor(t.primary);
    CANVAS->setTextDatum(middle_center);
    CANVAS->drawString(CARDOS_NAME, scrW() / 2, y + 22);
    CANVAS->setFont(&fonts::Font2);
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
  M5Cardputer.begin(cfg, true);
  SYS.begin();
  uiInit();
  STO.begin();
  AudioFX::init();
  SYS.startBootWifi();
  REGISTRY.begin();
  g_launcher = new Launcher();
  g_appEnterAnim.openDur = 0.16f;
  g_appEnterAnim.snapOpen();
  bootSplash();
  AudioFX::bootChime();
  toast("CardOS " CARDOS_VERSION "  G0=Menu", 1800);
}

void loop() {
  M5Cardputer.update();
  bool g0Clicked = M5Cardputer.BtnA.wasClicked();
  bool textMode = (!g_quick.active && g_app && g_app->wantsTextInput());
  pollInput(g_in, textMode, g0Clicked);

  bool anyUserActivity = g0Clicked || g_in.changed || g_in.anyNav() ||
                         g_in.pEnter || g_in.pEsc || g_in.pTab || g_in.pShiftTab ||
                         g_in.pBackspace || g_in.pDel || g_in.pSpace || g_in.pPaneSwitch;
  if (anyUserActivity) SYS.notifyActivity();

  SYS.updateDim();
  SYS.tickTimers();
  SYS.tickBootWifi();

  if (g0Clicked) {
    g_quick.toggle();
    g_in.consumeNav();
  }

  InputState in = g_in;
  if (SYS.s.kbdLock && !g_quick.active) {
    in.consumeNav();
    in.up = in.down = in.left = in.right = false;
    in.enter = in.esc = in.tab = in.backspace = in.del = in.space = false;
  }

  // --- Menu rapide G0 ---
  if (g_quick.active) {
    QuickAction qa = g_quick.update(in);
    switch (qa) {
      case QuickAction::Home:
        closeApp();
        break;
      case QuickAction::Screenshot:
        g_pendingShot = true;
        g_quick.snapClosed();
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
    in.consumeNav();
  } else {
    g_quick.tickAnim(in.dt);
  }

  // --- Lampe torche ---
  if (SYS.s.torch) {
    CANVAS->fillScreen(0xFFFFFF);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(0x555555);
    CANVAS->setTextDatum(bottom_center);
    CANVAS->drawString("TORCHE — G0 pour le menu", scrW() / 2, scrH() - 5);
    CANVAS->setTextDatum(top_left);
    CANVAS->pushSprite(0, 0);
    delay(24);
    return;
  }

  // --- Rendu propre de l'app ou du launcher ---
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
        if (REGISTRY.pendingLaunchId.length() > 0) {
          String req = REGISTRY.pendingLaunchId;
          REGISTRY.pendingLaunchId = "";
          const RegisteredApp* ra = REGISTRY.findById(req);
          if (ra) launchApp(*ra);
        }
        if (!g_app) {
          g_launcher->draw();
          drawStatusBar("CardOS ADV");
        } else if (!g_app->fullscreen()) {
          drawStatusBar(g_app->title());
        }
      } else if (g_app && !g_app->fullscreen()) {
        drawStatusBar(g_app->title());
      }
    }
  } else {
    int idx = g_launcher->update(in);
    g_launcher->draw();
    drawStatusBar("CardOS ADV");
    const auto& vis = REGISTRY.visibleApps();
    if (idx >= 0 && idx < (int)vis.size()) {
      launchApp(vis[(size_t)idx]);
    }
  }

  // Capture d'ecran AVANT tout overlay pour un BMP 100% propre
  if (g_pendingShot) {
    g_pendingShot = false;
    g_quick.snapClosed();
    if (SYS.screenshot(*CANVAS)) toast("Capture sauvee " DIR_SHOTS, 1800);
    else toast("Capture impossible (SD ?)", 2000);
  }
  if (g_quick.isVisible()) g_quick.draw();
  drawToast(in.dt);
  CANVAS->pushSprite(0, 0);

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
