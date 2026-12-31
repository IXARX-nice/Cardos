#pragma once
#include "core/appregistry.h"
#include "core/anim.h"

// Launcher hybride Material You + Bruce : grille 4x2, pagination et focus animes.
// Supporte le mode "Disposer" (m/Opt ou via G0) pour reordonner les tuiles
// et sauvegarder automatiquement l'ordre dans /cardos/system/app_order.txt.
class Launcher {
public:
  Launcher() = default;
  // Retourne l'index dans REGISTRY.visibleApps() a lancer (-1 = aucun)
  int update(const InputState& in);
  void draw();
  void reset();
  void onFocus();
  void setReorderMode(bool on);
  bool isReorderMode() const { return _reorder; }
private:
  int _sel = 0;
  int _page = 0;
  bool _reorder = false;
  bool _grabbed = false;
  bool _animInit = false;
  SpringFloat _pageSpring;
  SpringFloat _focusX;
  SpringFloat _focusY;
  static constexpr int COLS = 4, ROWS = 2, PER_PAGE = COLS * ROWS;
  void ensureAnimInit();
};
