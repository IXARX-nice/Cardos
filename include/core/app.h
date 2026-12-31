#pragma once
#include <Arduino.h>
#include "core/input.h"

// Interface commune a toutes les applications du launcher.
// onUpdate() dessine sur le canvas global (ui.h) dans la zone CONTENT_Y..DISP_H.
class AppBase {
public:
  virtual ~AppBase() = default;
  virtual void onEnter() {}
  virtual void onExit() {}
  virtual void onUpdate(const InputState& in) = 0;
  virtual const char* title() const = 0;
  virtual bool fullscreen() const { return false; }      // masque la barre de statut
  virtual bool wantsEsc() const { return true; }         // Esc = retour launcher (defaut)
  virtual bool wantsTextInput() const { return false; }  // true = desactive WASD/;/,/./` nav
  bool finished = false;                                 // demande la fermeture
};

struct AppDef {
  const char* name;
  const char* glyph;   // 1-2 caracteres dessines dans la tuile du launcher
  uint32_t color;      // couleur Material de la tuile
  AppBase* (*create)();
};
