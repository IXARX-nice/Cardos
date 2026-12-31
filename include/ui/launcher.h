#pragma once
#include "core/app.h"
#include "core/anim.h"
#include <vector>

// Launcher hybride Material You + Bruce : grille 4x2, pagination et focus animes.
class Launcher {
public:
  explicit Launcher(const std::vector<AppDef>& apps) : _apps(apps) {}
  // Retourne l'index a lancer (-1 = aucun)
  int update(const InputState& in);
  void draw();
  void reset();
  void onFocus(); // re-synchronise les animations au retour depuis une app

private:
  const std::vector<AppDef>& _apps;
  int _sel = 0;
  int _page = 0;
  bool _animInit = false;
  SpringFloat _pageSpring;
  SpringFloat _focusX;
  SpringFloat _focusY;
  static constexpr int COLS = 4, ROWS = 2, PER_PAGE = COLS * ROWS;
  void ensureAnimInit();
};

void buildAppRegistry(std::vector<AppDef>& out);
