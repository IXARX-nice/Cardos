#pragma once
#include "core/input.h"
#include "core/anim.h"
#include "core/taskmgr.h"
#include <vector>

// Overlay global Android Quick Settings + Gestionnaire de taches integre (G0).
// Defiler vers le bas (ou Tab) affiche les apps actives/en arriere-plan,
// les services systeme, la RAM libre et le mode "Disposer" du launcher.
enum class QuickAction {
  None,
  Home,         // Reduire l'app courante en arriere-plan (ou retour launcher)
  ResumeTask,   // Reprendre une tache depuis G0 (taskIdx)
  ReorderApps,  // Activer le mode re-organisation du launcher
  Sleep,
  Screenshot,
  Reboot
};

class QuickMenu {
public:
  bool active = false;
  int selectedTaskIdx = -1;

  void toggle();
  void open();
  void close();
  void snapClosed();
  bool isVisible() const { return active || _slide.isVisible(); }
  void tickAnim(float dt);
  QuickAction update(const InputState& in);
  void draw();

private:
  // Section 0 : Rapide (0..1 = sliders, 2..11 = grille 5x2 Android)
  // Section 1 : Taches & Services integre (scroll down / Tab)
  int _section = 0;      // 0 = Rapide, 1 = Taches
  int _sel = 2;          // selection section 0
  int _taskSel = 0;      // selection section 1
  int _taskScroll = 0;
  SpringFloat _secSpring;
  bool _animInit = false;
  SlidePanel _slide;
  std::vector<BgServiceInfo> _services;

  void ensureAnimInit();
  int section1Count() const;
  void drawSection0(int x, int y, int w);
  void drawSection1(int x, int y, int w);
};
