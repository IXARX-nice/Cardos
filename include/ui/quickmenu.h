#pragma once
#include "core/input.h"
#include "core/anim.h"

// Overlay global Android Quick Settings declenche par appui court sur G0 (BtnA).
enum class QuickAction { None, Home, Sleep, Screenshot, Reboot };

class QuickMenu {
public:
  bool active = false;
  void toggle();
  void open();
  void close();
  void snapClosed(); // ferme instantanement (indispensable pour capture d'ecran propre)
  bool isVisible() const { return active || _slide.isVisible(); }
  void tickAnim(float dt);
  QuickAction update(const InputState& in);
  void draw();

private:
  // Index 0..1 : barres Luminosite / Volume
  // Index 2..11 : grille 5x2 de tuiles Android (Wi-Fi, BT, Son, Torche, Verrou,
  //               Capture, Accueil, Veille, Reboot, Dim)
  int _sel = 2;
  SlidePanel _slide;
};
