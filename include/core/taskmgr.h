#pragma once
#include <Arduino.h>
#include <vector>
#include "core/app.h"
#include "core/appregistry.h"

// =============================================================================
// CardOS ADV — Gestionnaire de taches & apps en arriere-plan (sans PSRAM)
// -----------------------------------------------------------------------------
// - Conserve jusqu'a 3 apps legeres vivantes en arriere-plan quand on appuie
//   sur G0 -> Reduire / Accueil (ou bascule depuis le gestionnaire G0).
// - Garde-fou memoire strict : si FreeHeap < 55 Ko, libere automatiquement
//   la tache la plus ancienne pour eviter tout OOM.
// - Les apps exclusives materiel (Audio, BLE, IR, GPIO, CHIP-8, Store) sont
//   fermees proprement au lieu d'etre suspendues.
// =============================================================================

struct RunningTask {
  String id;
  String name;
  String glyph;
  uint32_t color;
  AppBase* app;
  uint32_t approxRam;
  uint32_t lastActiveMs;
  bool isScript;
};

struct BgServiceInfo {
  const char* id;
  const char* name;
  char detail[28];
  bool active;
  uint32_t color;
};

class TaskManager {
public:
  static constexpr size_t MAX_BG_APPS = 3;
  static constexpr uint32_t MIN_FREE_HEAP = 55000;

  AppBase* activeApp() const { return _active; }
  const String& activeId() const { return _activeId; }
  bool hasActive() const { return _active != nullptr; }

  // Lance une app (reprend la tache existante si deja en arriere-plan !)
  bool launchOrResume(const RegisteredApp& ra, bool keepCurrentInBg = true);

  // Suspend l'app courante en arriere-plan (ou la ferme si non compatible)
  void minimizeCurrent();

  // Ferme et libere definitivement l'app courante
  void closeCurrent();

  // Reprend une tache precise par son index dans tasks()
  bool resumeTask(size_t idx);

  // Ferme et libere une tache precise par son index dans tasks()
  bool killTask(size_t idx);

  // Ferme toutes les taches (courante + arriere-plan)
  void closeAll();

  const std::vector<RunningTask>& tasks() const { return _tasks; }
  size_t totalCount() const { return _tasks.size() + (_active ? 1 : 0); }

  // Services systeme actifs en arriere-plan (Wi-Fi, Minuteur, Pomodoro, Alarme, Audio, Dim)
  void collectServices(std::vector<BgServiceInfo>& out) const;
  void toggleOrStopService(const char* id);

  static bool allowBackground(const String& id, bool isScript);

private:
  AppBase* _active = nullptr;
  String _activeId;
  String _activeName;
  String _activeGlyph;
  uint32_t _activeColor = 0x7AB7FF;
  uint32_t _activeRam = 0;
  bool _activeIsScript = false;

  std::vector<RunningTask> _tasks;

  void enforceHeapBudget();
  void evictOldest();
  void parkActive();
};

extern TaskManager TASKS;
