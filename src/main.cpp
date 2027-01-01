#include <Arduino.h>
#include <math.h>
#include <SD.h>
#include <M5Cardputer.h>
#include "config.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/wifi_mgr.h"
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
  uint32_t t0 = millis();
  constexpr uint32_t DUR = 1650;
  int cx = scrW() / 2;
  int cy = scrH() / 2;
  while (millis() - t0 < DUR) {
    M5Cardputer.update();
    uint32_t el = millis() - t0;
    float p = (float)el / (float)DUR;
    float fadeIn = animClamp01(p / 0.28f);
    float fadeOut = (p > 0.86f) ? animClamp01((1.f - p) / 0.14f) : 1.f;
    float alpha = easeOutCubic(fadeIn) * fadeOut;

    CANVAS->fillScreen(0x02040A);

    // Halo bleu doux derriere l'anneau (HyperOS 2 mood)
    CANVAS->fillCircle(cx, cy, 46, mixColor(0x02040A, 0x0B2D6B, 0.35f * alpha));
    CANVAS->fillCircle(cx, cy, 34, mixColor(0x02040A, 0x1046A8, 0.22f * alpha));

    // Anneau orbital tournant lumineux (trainee comete multi-couches)
    float head = fmodf(el * 0.34f + easeOutCubic(p) * 180.f, 360.f);
    CANVAS->drawArc(cx, cy, 41, 38, 0.f, 360.f, mixColor(0x02040A, 0x10213A, alpha));
    for (int sIdx = 0; sIdx < 7; sIdx++) {
      float tail = (float)(6 - sIdx) / 6.f;
      float segStart = head - (7 - sIdx) * 20.f;
      float segEnd = segStart + 22.f;
      uint32_t c = mixColor(0x081E47, sIdx >= 5 ? 0x99E6FF : 0x2F8CFF, tail);
      CANVAS->drawArc(cx, cy, 42, 37, segStart, segEnd, mixColor(0x02040A, c, alpha));
    }
    // Contre-arc fin discret
    CANVAS->drawArc(cx, cy, 33, 32, -head * 0.7f, -head * 0.7f + 70.f,
                    mixColor(0x02040A, 0x4FC3FF, 0.65f * alpha));

    // Texte central "card.Os" net et epure
    CANVAS->setFont(&fonts::FreeSansBold12pt7b);
    CANVAS->setTextDatum(middle_center);
    uint32_t txtCol = mixColor(0x02040A, 0xF4F8FF, alpha);
    uint32_t dotCol = mixColor(0x02040A, 0x4DA3FF, alpha);
    int wLeft = CANVAS->textWidth("card");
    int wDot = CANVAS->textWidth(".");
    int wRight = CANVAS->textWidth("Os");
    int xStart = cx - (wLeft + wDot + wRight) / 2;
    CANVAS->setTextDatum(middle_left);
    CANVAS->setTextColor(txtCol);
    CANVAS->drawString("card", xStart, cy);
    CANVAS->setTextColor(dotCol);
    CANVAS->drawString(".", xStart + wLeft, cy);
    CANVAS->setTextColor(txtCol);
    CANVAS->drawString("Os", xStart + wLeft + wDot, cy);
    CANVAS->setTextDatum(top_left);

    CANVAS->pushSprite(0, 0);
    delay(16);
  }
}

static void drawHudScreensaver() {
  const Theme& t = SYS.theme();
  CANVAS->fillScreen(0x000000);
  // Subtle accent bar top
  CANVAS->fillRoundRect(scrW() / 2 - 22, 10, 44, 3, 2, mixColor(0x000000, t.primary, 0.55f));
  CANVAS->setFont(&fonts::FreeSansBold24pt7b);
  CANVAS->setTextDatum(middle_center);
  CANVAS->setTextColor(mixColor(0x000000, t.primary, 0.85f));
  String ts = SYS.clockValid() ? SYS.timeStr() : String("--:--");
  CANVAS->drawString(ts.c_str(), scrW() / 2, 54);
  CANVAS->setFont(&fonts::Font2);
  CANVAS->setTextColor(mixColor(0x000000, t.sub, 0.80f));
  String info = SYS.clockValid() ? SYS.dateStr() : String("CardOS ADV");
  CANVAS->drawString(info.c_str(), scrW() / 2, 86);
  int lvl = SYS.batteryLevel();
  char bat[24];
  snprintf(bat, sizeof(bat), "BAT %d%%  %s", lvl < 0 ? 0 : lvl,
           WIFI_MGR.isConnected() ? "Wi-Fi OK" : "Hors ligne");
  CANVAS->fillRoundRect(scrW() / 2 - 58, 102, 116, 16, 8, 0x10141A);
  CANVAS->setTextColor(t.sub);
  CANVAS->drawString(bat, scrW() / 2, 110);
  CANVAS->setTextDatum(top_left);
}

static void drawNoSdScreen(bool checking) {
  const Theme& t = SYS.theme();
  int w = scrW(), h = scrH();
  CANVAS->fillScreen(t.surfaceContainerLowest);
  cardOutlined(12, 10, w - 24, h - 20, t.surfaceContainer, t.danger, Shape::CARD);

  // Icone microSD minimaliste
  int ix = w / 2 - 11, iy = 20;
  CANVAS->fillRoundRect(ix, iy, 22, 24, 3, t.danger);
  CANVAS->fillTriangle(ix + 16, iy, ix + 22, iy, ix + 22, iy + 6, t.surfaceContainer);
  CANVAS->fillRect(ix + 5, iy + 15, 2, 5, t.surfaceContainerLowest);
  CANVAS->fillRect(ix + 9, iy + 15, 2, 5, t.surfaceContainerLowest);
  CANVAS->fillRect(ix + 13, iy + 15, 2, 5, t.surfaceContainerLowest);

  CANVAS->setFont(&fonts::FreeSansBold9pt7b);
  CANVAS->setTextColor(t.danger);
  CANVAS->setTextDatum(middle_center);
  CANVAS->drawString("Carte SD non detectee", w / 2, 57);

  CANVAS->setFont(&fonts::Font0);
  CANVAS->setTextColor(t.sub);
  CANVAS->drawString("Inserez une microSD (FAT32) pour", w / 2, 74);
  CANVAS->drawString("charger /cardos/ et vos reglages.", w / 2, 85);

  CANVAS->fillRoundRect(w / 2 - 74, 96, 148, 16, 8, checking ? t.surfaceContainerHighest : t.primary);
  CANVAS->setTextColor(checking ? t.sub : t.onPrimary);
  CANVAS->drawString(checking ? "Detection SD..." : "ENT / G0 : Reessayer", w / 2, 104);

  CANVAS->setTextColor(t.sub);
  CANVAS->drawString("r : Redemarrer", w / 2, 118);
  CANVAS->setTextDatum(top_left);
  CANVAS->pushSprite(0, 0);
}

static void waitForSdCard() {
  if (STO.sdOk) return;
  InputState tmp;
  resetInputEdges();
  drawNoSdScreen(false);
  uint32_t lastAutoTry = millis();
  while (!STO.sdOk) {
    M5Cardputer.update();
    bool g0 = M5Cardputer.BtnA.wasClicked();
    pollInput(tmp, false, g0);
    if (tmp.pressed('r')) {
      SYS.reboot();
    }
    bool manualTry = g0 || tmp.pEnter || tmp.pSpace;
    bool autoTry = (millis() - lastAutoTry >= 2500);
    if (manualTry || autoTry) {
      drawNoSdScreen(true);
      if (STO.mountSdRetry()) {
        AudioFX::ok();
        break;
      }
      if (manualTry) AudioFX::err();
      lastAutoTry = millis();
      drawNoSdScreen(false);
    }
    delay(25);
  }
  resetInputEdges();
}

void setup() {
  Serial.begin(115200);
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  SYS.begin();
  uiInit();
  AudioFX::init();
  bootSplash();
  STO.begin();
  // Bloque au demarrage tant qu'aucune carte SD n'est detectee
  if (!STO.sdOk) {
    waitForSdCard();
  }
  SYS.rebuildTheme();
  SYS.startBootWifi();
  REGISTRY.begin();
  g_launcher = new Launcher();
  g_appEnterAnim.openDur = 0.16f;
  g_appEnterAnim.snapOpen();
  AudioFX::bootChime();
  toast("CardOS " CARDOS_VERSION "  G0=Menu", 1800);
}

void loop() {
  M5Cardputer.update();
  bool g0Clicked = M5Cardputer.BtnA.wasClicked();
  AppBase* curApp = TASKS.activeApp();
  bool textMode = (!g_quick.active && ((curApp && curApp->wantsTextInput()) || (!curApp && g_launcher && g_launcher->isSearching())));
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

  // --- Ecran de veille HUD (style NucleoOS) ---
  if (SYS.isDimmed() && SYS.s.hudScreensaver && !g_quick.active && !SYS.s.torch) {
    drawHudScreensaver();
    CANVAS->pushSprite(0, 0);
    delay(40);
    return;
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
