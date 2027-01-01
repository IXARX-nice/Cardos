#include "core/taskmgr.h"
#include "core/i18n.h"
#include "core/system.h"
#include "core/wifi_mgr.h"
#include "core/audio.h"
#include "core/input.h"
#include "core/ui.h"
#include <stdio.h>
#include <string.h>

TaskManager TASKS;

bool TaskManager::allowBackground(const String& id, bool isScript) {
  if (isScript) return true;
  // Apps exclusives materiel (I2S, BLE, IR, GPIO, emulateur, worker HTTPS)
  if (id == "audio" || id == "ble" || id == "ir" ||
      id == "gpio" || id == "chip8" || id == "app-store") {
    return false;
  }
  return true;
}

void TaskManager::evictOldest() {
  if (_tasks.empty()) return;
  size_t oldest = 0;
  for (size_t i = 1; i < _tasks.size(); i++) {
    if (_tasks[i].lastActiveMs < _tasks[oldest].lastActiveMs) oldest = i;
  }
  if (_tasks[oldest].app) {
    _tasks[oldest].app->onExit();
    delete _tasks[oldest].app;
  }
  _tasks.erase(_tasks.begin() + (int)oldest);
}

void TaskManager::enforceHeapBudget() {
  while (_tasks.size() > MAX_BG_APPS) evictOldest();
  while (!_tasks.empty() && ESP.getFreeHeap() < MIN_FREE_HEAP) evictOldest();
}

void TaskManager::parkActive() {
  if (!_active) return;
  if (!allowBackground(_activeId, _activeIsScript) || ESP.getFreeHeap() < MIN_FREE_HEAP) {
    closeCurrent();
    return;
  }
  // Evite les doublons du meme id
  for (size_t i = 0; i < _tasks.size(); i++) {
    if (_tasks[i].id == _activeId) {
      if (_tasks[i].app) {
        _tasks[i].app->onExit();
        delete _tasks[i].app;
      }
      _tasks.erase(_tasks.begin() + (int)i);
      break;
    }
  }
  RunningTask rt;
  rt.id = _activeId;
  rt.name = _activeName;
  rt.glyph = _activeGlyph;
  rt.color = _activeColor;
  rt.app = _active;
  rt.approxRam = _activeRam;
  rt.lastActiveMs = millis();
  rt.isScript = _activeIsScript;
  _tasks.push_back(rt);
  _active = nullptr;
  _activeId = "";
  enforceHeapBudget();
}

void TaskManager::minimizeCurrent() {
  parkActive();
  resetInputEdges();
  resetListCursorAnim();
}

void TaskManager::closeCurrent() {
  if (_active) {
    _active->onExit();
    delete _active;
    _active = nullptr;
  }
  _activeId = "";
  _activeRam = 0;
  resetInputEdges();
  resetListCursorAnim();
}

bool TaskManager::launchOrResume(const RegisteredApp& ra, bool keepCurrentInBg) {
  String id = ra.manifest.id.c_str();
  // Deja active ?
  if (_active && _activeId == id) return true;

  if (_active) {
    if (keepCurrentInBg) parkActive();
    else closeCurrent();
  }

  // Deja en arriere-plan -> reprise instantanee !
  for (size_t i = 0; i < _tasks.size(); i++) {
    if (_tasks[i].id == id) {
      return resumeTask(i);
    }
  }

  // Garde-fou memoire avant creation
  enforceHeapBudget();
  uint32_t heapBefore = ESP.getFreeHeap();
  AppBase* inst = REGISTRY.createInstance(ra);
  if (!inst) return false;
  inst->onEnter();
  uint32_t heapAfter = ESP.getFreeHeap();
  _active = inst;
  _activeId = id;
  _activeName = appDisplayName(ra.manifest.id.c_str(), ra.manifest.name.c_str());
  _activeGlyph = ra.manifest.glyph.c_str();
  _activeColor = ra.manifest.color;
  _activeIsScript = !ra.isNative;
  _activeRam = (heapBefore > heapAfter) ? (heapBefore - heapAfter) : 0;
  resetInputEdges();
  resetListCursorAnim();
  return true;
}

bool TaskManager::resumeTask(size_t idx) {
  if (idx >= _tasks.size()) return false;
  RunningTask chosen = _tasks[idx];
  _tasks.erase(_tasks.begin() + (int)idx);
  if (_active) parkActive();
  _active = chosen.app;
  _activeId = chosen.id;
  _activeName = chosen.name;
  _activeGlyph = chosen.glyph;
  _activeColor = chosen.color;
  _activeRam = chosen.approxRam;
  _activeIsScript = chosen.isScript;
  resetInputEdges();
  resetListCursorAnim();
  return _active != nullptr;
}

bool TaskManager::killTask(size_t idx) {
  if (idx >= _tasks.size()) return false;
  if (_tasks[idx].app) {
    _tasks[idx].app->onExit();
    delete _tasks[idx].app;
  }
  _tasks.erase(_tasks.begin() + (int)idx);
  return true;
}

void TaskManager::closeAll() {
  closeCurrent();
  for (size_t i = 0; i < _tasks.size(); i++) {
    if (_tasks[i].app) {
      _tasks[i].app->onExit();
      delete _tasks[i].app;
    }
  }
  _tasks.clear();
}

void TaskManager::collectServices(std::vector<BgServiceInfo>& out) const {
  out.clear();
  uint32_t nowMs = millis();

  // Wi-Fi
  {
    BgServiceInfo sv;
    sv.id = "wifi";
    sv.name = "Wi-Fi";
    sv.active = WIFI_MGR.isEnabled();
    sv.color = WIFI_MGR.isConnected() ? 0x34D399 : (sv.active ? 0xFBBF24 : 0x64748B);
    String lbl = WIFI_MGR.statusLabel();
    snprintf(sv.detail, sizeof(sv.detail), "%s", lbl.c_str());
    out.push_back(sv);
  }

  // Minuteur
  if (SYS.timers.timerRun || SYS.timers.timerDone) {
    BgServiceInfo sv;
    sv.id = "timer";
    sv.name = L3("Minuteur", "Timer", "Timer");
    sv.active = true;
    sv.color = SYS.timers.timerDone ? 0xFF7B72 : 0x38BDF8;
    if (SYS.timers.timerDone) snprintf(sv.detail, sizeof(sv.detail), "%s", L3("Termine !", "Done!", "Finito!"));
    else {
      int32_t rem = SYS.timers.timerEndMs - (int32_t)nowMs;
      if (rem < 0) rem = 0;
      int s = (int)(rem / 1000);
      snprintf(sv.detail, sizeof(sv.detail), "%02d:%02d", s / 60, s % 60);
    }
    out.push_back(sv);
  }

  // Pomodoro
  if (SYS.timers.pomoRun) {
    BgServiceInfo sv;
    sv.id = "pomo";
    sv.name = "Pomodoro";
    sv.active = true;
    sv.color = 0xA78BFA;
    int32_t rem = SYS.timers.pomoEndMs - (int32_t)nowMs;
    if (rem < 0) rem = 0;
    int s = (int)(rem / 1000);
    snprintf(sv.detail, sizeof(sv.detail), "%s %02d:%02d",
             SYS.timers.pomoWork ? "W" : L3("P", "B", "P"), s / 60, s % 60);
    out.push_back(sv);
  }

  // Alarme
  if (SYS.timers.alarmH >= 0) {
    BgServiceInfo sv;
    sv.id = "alarm";
    sv.name = L3("Alarme", "Alarm", "Allarme");
    sv.active = true;
    sv.color = 0xFB7185;
    snprintf(sv.detail, sizeof(sv.detail), "%02d:%02d", (int)SYS.timers.alarmH, (int)SYS.timers.alarmM);
    out.push_back(sv);
  }

  // Auto-dim
  {
    BgServiceInfo sv;
    sv.id = "dim";
    sv.name = "Auto-dim";
    sv.active = (SYS.s.dimTimeoutSec > 0);
    sv.color = 0xCBD5E1;
    if (SYS.s.dimTimeoutSec == 0) snprintf(sv.detail, sizeof(sv.detail), "OFF");
    else snprintf(sv.detail, sizeof(sv.detail), "%us", (unsigned)SYS.s.dimTimeoutSec);
    out.push_back(sv);
  }
}

void TaskManager::toggleOrStopService(const char* id) {
  if (!id) return;
  if (strcmp(id, "wifi") == 0) {
    WIFI_MGR.setEnabled(!WIFI_MGR.isEnabled());
    toast(WIFI_MGR.isEnabled() ? "Wi-Fi ON" : "Wi-Fi OFF", 1100);
    AudioFX::ok();
  } else if (strcmp(id, "timer") == 0) {
    SYS.timers.timerRun = false;
    SYS.timers.timerDone = false;
    SYS.timers.timerEndMs = -1;
    toast(L3("Minuteur arrete", "Timer stopped", "Timer fermato"), 1100);
    AudioFX::back();
  } else if (strcmp(id, "pomo") == 0) {
    SYS.timers.pomoRun = false;
    SYS.timers.pomoEndMs = -1;
    toast(L3("Pomodoro arrete", "Pomodoro stopped", "Pomodoro fermato"), 1100);
    AudioFX::back();
  } else if (strcmp(id, "alarm") == 0) {
    SYS.timers.alarmH = -1;
    SYS.timers.alarmM = -1;
    SYS.timers.alarmFiredMin = -1;
    toast(L3("Alarme supprimee", "Alarm cleared", "Allarme rimosso"), 1100);
    AudioFX::back();
  } else if (strcmp(id, "dim") == 0) {
    static const uint8_t VALS[6] = {0, 10, 15, 20, 25, 30};
    int idx = 0;
    for (int i = 0; i < 6; i++) if (VALS[i] == SYS.s.dimTimeoutSec) idx = i;
    uint8_t nv = VALS[(idx + 1) % 6];
    SYS.setDimTimeout(nv);
    char b[24];
    if (nv == 0) snprintf(b, sizeof(b), "Auto-dim OFF");
    else snprintf(b, sizeof(b), "Auto-dim %us", (unsigned)nv);
    toast(b, 1100);
    AudioFX::ok();
  }
}
