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
#include "core/taskmgr.h"
#include "ui/launcher.h"
#include "ui/quickmenu.h"
#include "apps/apps.h"

// Augmente la pile de loopTask (16 Ko) pour SD/FATFS + DEFLATE + CardScript + HTTP
#ifdef SET_LOOP_TASK_STACK_SIZE
SET_LOOP_TASK_STACK_SIZE(16384);
#endif

static Launcher* g_launcher = nullptr;
static QuickMenu g_quick;
static InputState g_in;
static bool g_pendingShot = false;
static uint32_t g_lastLowBatBeep = 0;
static SlidePanel g_appEnterAnim;

static void closeActiveApp() {
  TASKS.closeCurrent();
  if (g_launcher) g_launcher->onFocus();
}

static void minimizeActiveApp() {
  TASKS.minimizeCurrent();
  if (g_launcher) g_launcher->onFocus();
}

static void launchApp(const RegisteredApp& ra) {
  if (TASKS.launchOrResume(ra, true)) {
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
  AppBase* curApp = TASKS.activeApp();
  bool textMode = (!g_quick.active && curApp && curApp->wantsTextInput());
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

  // --- Menu rapide G0 + Gestionnaire de taches integre ---
  if (g_quick.active) {
    QuickAction qa = g_quick.update(in);
    switch (qa) {
      case QuickAction::Home:
        minimizeActiveApp();
        break;
      case QuickAction::ResumeTask:
        if (g_quick.selectedTaskIdx >= 0) {
          TASKS.resumeTask((size_t)g_quick.selectedTaskIdx);
        }
        break;
      case QuickAction::ReorderApps:
        minimizeActiveApp();
        if (g_launcher) g_launcher->setReorderMode(true);
        break;
      case QuickAction::Screenshot:
        g_pendingShot = true;
        g_quick.snapClosed();
        break;
      case QuickAction::Sleep:
        TASKS.closeAll();
        SYS.deepSleep();
        break;
      case QuickAction::Reboot:
        TASKS.closeAll();
        SYS.reboot();
        break;
      default:
        break;
    }
    curApp = TASKS.activeApp();
    if (g_quick.active) {
      if (!curApp) {
        g_launcher->draw();
        drawStatusBar("CardOS ADV");
      } else {
        clearBg();
        if (!curApp->fullscreen()) drawStatusBar(curApp->title());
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
  curApp = TASKS.activeApp();
  if (curApp) {
    if (in.pEsc && curApp->wantsEsc()) {
      AudioFX::back();
      closeActiveApp();
      g_launcher->draw();
      drawStatusBar("CardOS ADV");
    } else {
      curApp->onUpdate(in);
      curApp = TASKS.activeApp();
      if (curApp && curApp->finished) {
        closeActiveApp();
        if (REGISTRY.pendingLaunchId.length() > 0) {
          String req = REGISTRY.pendingLaunchId;
          REGISTRY.pendingLaunchId = "";
          const RegisteredApp* ra = REGISTRY.findById(req);
          if (ra) {
            RegisteredApp copy = *ra;
            launchApp(copy);
          }
        }
        curApp = TASKS.activeApp();
        if (!curApp) {
          g_launcher->draw();
          drawStatusBar("CardOS ADV");
        } else if (!curApp->fullscreen()) {
          drawStatusBar(curApp->title());
        }
      } else if (curApp && !curApp->fullscreen()) {
        drawStatusBar(curApp->title());
      }
    }
  } else {
    int idx = g_launcher->update(in);
    g_launcher->draw();
    drawStatusBar("CardOS ADV");
    const auto& vis = REGISTRY.visibleApps();
    if (idx >= 0 && idx < (int)vis.size()) {
      RegisteredApp copy = vis[(size_t)idx];
      launchApp(copy);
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
