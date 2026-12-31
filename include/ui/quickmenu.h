#pragma once
#include "core/input.h"
#include "core/anim.h"

// Overlay global declenche par appui court sur G0 (BtnA), quelle que soit l'app.
enum class QuickAction { None, Home, Sleep, Screenshot, Reboot };

class QuickMenu {
public:
  bool active = false;
  void toggle();
  void open();
  void close();
  bool isVisible() const { return active || _slide.isVisible(); }
  void tickAnim(float dt);
  QuickAction update(const InputState& in);
  void draw();

private:
  int _sel = 0;
  int _scroll = 0;
  SlidePanel _slide;
  SpringFloat _pillY;
  bool _animInit = false;
  void ensureAnimInit();
};
