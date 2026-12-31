#pragma once
#include <SD.h> // doit precéder M5GFX pour drawJpgFile/drawPngFile/drawBmpFile
#include <M5Cardputer.h>
#include "config.h"
#include "core/theme.h"
#include "core/input.h"
#include <vector>

// Canvas plein ecran 240x135 en double buffer (aucun scintillement).
extern M5Canvas* CANVAS;
bool uiInit();
inline int scrW() { return CANVAS ? CANVAS->width() : DISP_W; }
inline int scrH() { return CANVAS ? CANVAS->height() : DISP_H; }
const Theme& th();

// Nettoie le fond avec la couleur du theme (zone ecran complete)
void clearBg();
// Barre de statut permanente style Pixel (heure, wifi, BT, SD, batterie, muet)
void drawStatusBar(const String& title);
// Toast arrondi bas d'ecran, apparition en easeOutBack
void toast(const String& msg, uint32_t ms = 1800);
void drawToast();

// Widgets Material You
void card(int x, int y, int w, int h, uint32_t color, int r = 14);
void chip(int x, int y, int w, int h, const String& label, bool active);
bool progressBar(int x, int y, int w, int h, float frac, uint32_t color);
void togglePill(int x, int y, bool on);
void sliderRow(int x, int y, int w, float frac, const String& label, const String& value);

// Affiche une liste deroulante simple ; retourne l'index de depart du scroll
int drawMenuList(int x, int y, int w, int itemH, const std::vector<String>& items,
                 int sel, int scroll, uint32_t selColor);

// Invite de texte plein ecran non-bloquant (clavier physique)
struct TextPrompt {
  bool active = false;
  bool cancelled = false;
  String title;
  String value;
  bool password = false;
  int maxLen = 48;
  void open(const String& t, const String& initial, bool pw = false, int max = 48);
  // true quand termine (Entree = valide, Esc = annule)
  bool update(const InputState& in);
  void draw();
  void drawContent(); // deja appele par draw()
};
