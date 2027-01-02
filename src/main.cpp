#include <Arduino.h>
#include <math.h>
#include <SD.h>
#include <M5Cardputer.h>
#include "config.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/i18n.h"
#include "core/wifi_mgr.h"
#include "core/ota_mgr.h"
#include "core/cyberdeck.h"
#include "ui/cmdpalette.h"
#include "core/extras.h"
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
static CommandPalette g_palette;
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
  int w = scrW(), h = scrH();
  CANVAS->fillScreen(0x000000);

  // Barre d'accent fine en haut (Material You)
  CANVAS->fillRoundRect(w / 2 - 20, 10, 40, 3, 2, mixColor(0x000000, t.primary, 0.55f));

  // Grande horloge centrale
  CANVAS->setFont(&fonts::FreeSansBold24pt7b);
  CANVAS->setTextDatum(middle_center);
  CANVAS->setTextColor(mixColor(0x000000, t.primary, 0.88f));
  String ts = SYS.clockValid() ? SYS.timeStr() : String("--:--");
  CANVAS->drawString(ts.c_str(), w / 2, 52);

  // Date discrete
  CANVAS->setFont(&fonts::Font0);
  CANVAS->setTextColor(mixColor(0x000000, t.sub, 0.78f));
  String dt = SYS.clockValid() ? SYS.dateStr() : String("CardOS ADV");
  CANVAS->drawString(dt.c_str(), w / 2, 82);

  // Ligne inferieure BAT XX% + statut Wi-Fi entierement refaite (pilule centree nette)
  int lvl = SYS.batteryLevel();
  if (lvl < 0) lvl = 0;
  bool chg = SYS.charging();
  int pw = 156, ph = 18;
  int px = (w - pw) / 2;
  int py = h - 30;
  CANVAS->fillRoundRect(px, py, pw, ph, 9, 0x0E1218);
  CANVAS->drawRoundRect(px, py, pw, ph, 9, mixColor(0x0E1218, t.outlineVariant, 0.65f));

  // Mini icone batterie vectorielle
  int bx = px + 10, by = py + 5;
  uint32_t bc = chg ? t.ok : (lvl <= 15 ? t.danger : t.primary);
  CANVAS->drawRoundRect(bx, by, 13, 8, 2, bc);
  CANVAS->fillRect(bx + 13, by + 2, 2, 4, bc);
  int fw = (lvl * 9) / 100;
  if (fw < 1 && lvl > 0) fw = 1;
  if (fw > 0) CANVAS->fillRect(bx + 2, by + 2, fw, 4, bc);

  char batStr[16];
  snprintf(batStr, sizeof(batStr), chg ? "BAT %d%%+" : "BAT %d%%", lvl);
  CANVAS->setFont(&fonts::Font0);
  CANVAS->setTextDatum(middle_left);
  CANVAS->setTextColor(mixColor(0x000000, t.text, 0.88f));
  CANVAS->drawString(batStr, bx + 18, py + ph / 2);

  // Separateur vertical discret + statut reseau
  int sx = px + pw / 2 + 4;
  CANVAS->fillRect(sx, py + 5, 1, ph - 10, mixColor(0x0E1218, t.outlineVariant, 0.85f));
  bool wOk = WIFI_MGR.isConnected();
  CANVAS->fillCircle(sx + 8, py + ph / 2, 2, wOk ? t.ok : t.sub);
  CANVAS->setTextColor(wOk ? t.ok : mixColor(0x000000, t.sub, 0.82f));
  CANVAS->drawString(wOk ? tr(StrId::WIFI_OK) : tr(StrId::OFFLINE), sx + 14, py + ph / 2);

  CANVAS->setTextDatum(top_left);
}

static void drawLangFlag(int x, int y, int langIdx) {
  if (langIdx == 0) { // FR
    CANVAS->fillRect(x, y, 6, 12, 0x0055A4);
    CANVAS->fillRect(x + 6, y, 6, 12, 0xFFFFFF);
    CANVAS->fillRect(x + 12, y, 6, 12, 0xEF4135);
  } else if (langIdx == 1) { // EN
    CANVAS->fillRect(x, y, 18, 12, 0x012169);
    CANVAS->fillRect(x + 7, y, 4, 12, 0xFFFFFF);
    CANVAS->fillRect(x, y + 4, 18, 4, 0xFFFFFF);
    CANVAS->fillRect(x + 8, y, 2, 12, 0xC8102E);
    CANVAS->fillRect(x, y + 5, 18, 2, 0xC8102E);
  } else { // IT
    CANVAS->fillRect(x, y, 6, 12, 0x009246);
    CANVAS->fillRect(x + 6, y, 6, 12, 0xFFFFFF);
    CANVAS->fillRect(x + 12, y, 6, 12, 0xCE2B37);
  }
  CANVAS->drawRect(x, y, 18, 12, 0x475569);
}

static void waitForLanguageSelection() {
  int sel = (int)SYS.lang();
  InputState tmp;
  resetInputEdges();
  while (true) {
    M5Cardputer.update();
    bool g0 = M5Cardputer.BtnA.wasClicked();
    pollInput(tmp, false, g0);
    if (tmp.pUp || tmp.pLeft)    { sel = (sel + 2) % 3; AudioFX::navTick(); }
    if (tmp.pDown || tmp.pRight) { sel = (sel + 1) % 3; AudioFX::navTick(); }
    if (tmp.pEnter || tmp.pSpace || g0) {
      SYS.setLang((Lang)sel, true);
      AudioFX::ok();
      break;
    }

    const Theme& t = SYS.theme();
    int w = scrW(), h = scrH();
    CANVAS->fillScreen(t.surfaceContainerLowest);
    cardOutlined(14, 10, w - 28, h - 20, t.surfaceContainer, t.primary, Shape::CARD);

    CANVAS->setFont(&fonts::Font0);
    CANVAS->setTextColor(t.primary);
    CANVAS->setTextDatum(middle_center);
    CANVAS->drawString("Langue / Language / Lingua", w / 2, 22);

    static const char* const NAMES[3] = {"Francais", "English", "Italiano"};
    for (int i = 0; i < 3; i++) {
      int ry = 35 + i * 22;
      bool isSel = (i == sel);
      CANVAS->fillRoundRect(26, ry, w - 52, 18, 6, isSel ? t.primaryContainer : t.surfaceContainerHigh);
      CANVAS->drawRoundRect(26, ry, w - 52, 18, 6, isSel ? t.primary : t.outlineVariant);
      drawLangFlag(34, ry + 3, i);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(isSel ? t.onPrimaryContainer : t.text);
      CANVAS->setTextDatum(middle_left);
      CANVAS->drawString(NAMES[i], 60, ry + 9);
      if (isSel) {
        CANVAS->setFont(&fonts::Font0);
        CANVAS->setTextColor(t.primary);
        CANVAS->setTextDatum(middle_right);
        CANVAS->drawString("OK", w - 34, ry + 9);
      }
    }

    CANVAS->setFont(&fonts::Font0);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(middle_center);
    CANVAS->drawString(trFor((Lang)sel, StrId::LANG_PICK_HINT), w / 2, h - 18);
    CANVAS->setTextDatum(top_left);
    CANVAS->pushSprite(0, 0);
    delay(20);
  }
  resetInputEdges();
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
  CANVAS->drawString(tr(StrId::NO_SD_TITLE), w / 2, 57);

  CANVAS->setFont(&fonts::Font0);
  CANVAS->setTextColor(t.sub);
  CANVAS->drawString(tr(StrId::NO_SD_LINE1), w / 2, 74);
  CANVAS->drawString(tr(StrId::NO_SD_LINE2), w / 2, 85);

  CANVAS->fillRoundRect(w / 2 - 74, 96, 148, 16, 8, checking ? t.surfaceContainerHighest : t.primary);
  CANVAS->setTextColor(checking ? t.sub : t.onPrimary);
  CANVAS->drawString(checking ? tr(StrId::NO_SD_CHECKING) : tr(StrId::NO_SD_RETRY), w / 2, 104);

  CANVAS->setTextColor(t.sub);
  CANVAS->drawString(tr(StrId::NO_SD_REBOOT), w / 2, 118);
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
  if (!SYS.s.langChosen) {
    waitForLanguageSelection();
  }
  SYS.applyPowerProfile();
  SYS.applyTimezone();
  BootLog::recordBoot();
  if (PinLock::isSet()) {
    String entered;
    while (true) {
      M5Cardputer.update();
      InputState tmp;
      pollInput(tmp, true, false);
      for (size_t i = 0; i < tmp.chars.length(); i++) {
        char c = tmp.chars[i];
        if (c >= '0' && c <= '9' && entered.length() < 4) entered += c;
      }
      if (tmp.pBackspace && entered.length() > 0) entered.remove(entered.length() - 1);
      if (entered.length() == 4 || tmp.pEnter) {
        if (PinLock::verify(entered.c_str())) { AudioFX::ok(); break; }
        AudioFX::err();
        entered = "";
      }
      const Theme& pt = th();
      CANVAS->fillScreen(pt.surfaceContainerLowest);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(pt.primary);
      CANVAS->drawString(L3("Code PIN", "PIN Code", "Codice PIN"), scrW() / 2, 42);
      String dots;
      for (int i = 0; i < 4; i++) dots += (i < (int)entered.length()) ? "* " : "_ ";
      CANVAS->setFont(&fonts::Font4);
      CANVAS->setTextColor(pt.text);
      CANVAS->drawString(dots.c_str(), scrW() / 2, 74);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(pt.sub);
      CANVAS->drawString(L3("4 chiffres (0-9)", "4 digits (0-9)", "4 cifre (0-9)"), scrW() / 2, 108);
      CANVAS->setTextDatum(top_left);
      CANVAS->pushSprite(0, 0);
      delay(20);
    }
    resetInputEdges();
  }
  SYS.rebuildTheme();
  SYS.startBootWifi();
  REGISTRY.begin();
  g_launcher = new Launcher();
  g_appEnterAnim.openDur = 0.16f;
  g_appEnterAnim.snapOpen();
  AudioFX::bootChime();
  toast(String("CardOS " CARDOS_VERSION "  ") + L3("G0=Menu", "G0=Menu", "G0=Menu"), 1800);
}

void loop() {
  M5Cardputer.update();
  bool g0Clicked = M5Cardputer.BtnA.wasClicked();
  AppBase* curApp = TASKS.activeApp();
  bool textMode = (g_palette.isVisible() || (!g_quick.active && ((curApp && curApp->wantsTextInput()) || (!curApp && g_launcher && g_launcher->isSearching()))));
  pollInput(g_in, textMode, g0Clicked);

  bool anyUserActivity = g0Clicked || g_in.changed || g_in.anyNav() ||
                         g_in.pEnter || g_in.pEsc || g_in.pTab || g_in.pShiftTab ||
                         g_in.pBackspace || g_in.pDel || g_in.pSpace || g_in.pPaneSwitch ||
                         g_in.chars.length() > 0;
  // Reveil uniquement sans action parasite depuis Dim HUD ou Ecran Eteint
  if (SYS.isDimmed() || SYS.isSleeping()) {
    SYS.tickTimers();
    SYS.tickBootWifi();
    if (anyUserActivity) {
      SYS.wakeScreen();
      g_in.consumeNav();
      resetInputEdges();
      delay(20);
      return;
    }
    SYS.updateDim();
    if (SYS.isDimmed() && SYS.s.hudScreensaver && !SYS.s.torch) {
      drawHudScreensaver();
      CANVAS->pushSprite(0, 0);
      delay(45);
    } else {
      delay(35);
    }
    return;
  }
  if (anyUserActivity) SYS.notifyActivity();
  SYS.updateDim();
  SYS.tickTimers();
  SYS.tickBootWifi();
  OTA_MGR.tick();
  BgTasks::tickAll();
  if (!g_quick.active && ((g_in.ctrl && g_in.pressed('k')) || (!TASKS.hasActive() && !textMode && g_in.pressed('k')))) {
    if (!g_palette.isVisible()) g_palette.open();
    else g_palette.close();
    g_in.consumeNav();
  }
  if (g_palette.isVisible()) {
    String launchId;
    bool wantShot = false;
    if (g_palette.update(g_in, launchId, wantShot)) {
      if (wantShot) g_pendingShot = true;
      if (launchId.length() > 0) {
        const RegisteredApp* ra = REGISTRY.findById(launchId);
        if (ra) { RegisteredApp cp = *ra; launchApp(cp); }
      }
    }
    g_palette.draw();
    drawToast(g_in.dt);
    CANVAS->pushSprite(0, 0);
    delay(8);
    return;
  }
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
        g_quick.snapClosed();
        SYS.enterStandby();
        resetInputEdges();
        return;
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
        if (!curApp->fullscreen()) drawStatusBar(TASKS.activeId().length() ? appDisplayName(TASKS.activeId().c_str(), curApp->title()) : curApp->title());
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
    CANVAS->drawString(tr(StrId::FTR_TORCH), scrW() / 2, scrH() - 5);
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
          drawStatusBar(TASKS.activeId().length() ? appDisplayName(TASKS.activeId().c_str(), curApp->title()) : curApp->title());
        }
      } else if (curApp && !curApp->fullscreen()) {
        drawStatusBar(TASKS.activeId().length() ? appDisplayName(TASKS.activeId().c_str(), curApp->title()) : curApp->title());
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
    if (SYS.screenshot(*CANVAS)) toast(String(L3("Capture sauvee ", "Screenshot saved ", "Screenshot salvato ")) + DIR_SHOTS, 1800);
    else toast(L3("Capture impossible (SD ?)", "Screenshot failed (SD?)", "Screenshot fallito (SD?)"), 2000);
  }
  if (g_quick.isVisible()) g_quick.draw();
  drawToast(in.dt);
  CANVAS->pushSprite(0, 0);

  if (millis() - g_lastLowBatBeep > 60000) {
    int lvl = SYS.batteryLevel();
    if (lvl >= 0 && lvl <= 12 && !SYS.charging()) {
      g_lastLowBatBeep = millis();
      AudioFX::lowBattery();
      toast(String(L3("Batterie faible ", "Low battery ", "Batteria scarica ")) + String(lvl) + "%", 2400);
    }
  }
  delay(8);
}
