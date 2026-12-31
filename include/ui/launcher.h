#pragma once
#include "core/app.h"
#include <vector>

// Pixel Launcher : grille 4x2 d'icones Material avec pagination animee.
class Launcher {
public:
  explicit Launcher(const std::vector<AppDef>& apps) : _apps(apps) {}
  // Retourne l'index a lancer (-1 = aucun)
  int update(const InputState& in);
  void draw();
  void reset() { _sel = 0; _page = 0; _pageOff = 0; }

private:
  const std::vector<AppDef>& _apps;
  int _sel = 0;
  int _page = 0;
  float _pageOff = 0; // decalage d'animation entre pages
  static constexpr int COLS = 4, ROWS = 2, PER_PAGE = COLS * ROWS;
};

void buildAppRegistry(std::vector<AppDef>& out);
