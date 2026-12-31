#pragma once
#include <Arduino.h>
#include <vector>
#include "core/app.h"
#include "core/capp.h"

// =============================================================================
// CardOS ADV — Registre unifie des applications (natives Flash + .capp SD)
// -----------------------------------------------------------------------------
// - Les 23 applications systeme (19 historiques + Apps, Installer, Store, Studio)
//   sont enregistrees en Flash et exposent chacune un manifest.json sous
//   /cardos/application/<id>/ pour etre visibles et exportables comme des apps.
// - Toute application script (.capp) installee dans /cardos/application/<id>/
//   est decouverte dynamiquement via reload() sans redemarrage.
// =============================================================================

struct RegisteredApp {
  CardApp::AppManifest manifest;
  String appDir;
  bool isNative;
  bool hidden;
  AppBase* (*factory)();
};

class AppRegistry {
public:
  // Demande de lancement differe (ex. depuis App Manager / Installer / Studio)
  String pendingLaunchId;

  void begin();
  void reload();

  const std::vector<RegisteredApp>& allApps() const { return _all; }
  const std::vector<RegisteredApp>& visibleApps() const { return _visible; }

  const RegisteredApp* findById(const String& id) const;
  bool isInstalled(const String& id) const;
  String installedVersion(const String& id) const;
  bool isHidden(const String& id) const;
  void setHidden(const String& id, bool hidden);
  bool uninstall(const String& id, String& outErr);
  void requestLaunch(const String& id) { pendingLaunchId = id; }

  // Ordre personnalise du launcher (persiste dans /cardos/system/app_order.txt)
  bool moveVisibleApp(int fromIdx, int toIdx);
  void resetOrder();

  AppBase* createInstance(const RegisteredApp& app) const;

private:
  std::vector<RegisteredApp> _all;
  std::vector<RegisteredApp> _visible;
  std::vector<String> _hiddenIds;
  std::vector<String> _orderIds;

  void loadHidden();
  void saveHidden();
  void loadOrder();
  void saveOrder();
  void applyOrder();
  void registerNative(const char* id, const char* name, const char* glyph,
                      uint32_t color, const char* category, const char* summary,
                      AppBase* (*factory)());
  void syncNativeManifest(const RegisteredApp& app);
  void scanScriptApps();
  void rebuildVisible();
};

extern AppRegistry REGISTRY;
