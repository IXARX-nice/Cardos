#pragma once
#include "core/input.h"

// Overlay global declenche par appui court sur G0 (BtnA), quelle que soit l'app.
enum class QuickAction { None, Home, Sleep, Screenshot, Reboot };

class QuickMenu {
public:
  bool active = false;
  void toggle();
  void close() { active = false; }
  QuickAction update(const InputState& in);
  void draw();
private:
  int _sel = 0;
  int _scroll = 0;
  int _rows() const { return 7; }
};
