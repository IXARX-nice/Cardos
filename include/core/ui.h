#pragma once
#include <SD.h> // doit preceder M5GFX pour drawJpgFile/drawPngFile/drawBmpFile
#include <M5Cardputer.h>
#include "config.h"
#include "core/theme.h"
#include "core/input.h"
#include "core/anim.h"
#include <vector>

// Canvas plein ecran 240x135 en double buffer (aucun scintillement).
extern M5Canvas* CANVAS;
bool uiInit();
inline int scrW() { return CANVAS ? CANVAS->width() : DISP_W; }
inline int scrH() { return CANVAS ? CANVAS->height() : DISP_H; }
const Theme& th();

// Utilitaires texte zero-allocation
void truncateText(const char* src, int maxPx, char* out, size_t outCap);

// Nettoie le fond avec la couleur surfaceContainerLowest du theme
void clearBg();

// Barre de statut compacte hybride Material You + console Bruce (zero heap alloc)
void drawStatusBar(const char* title);
void drawStatusBar(const String& title);

// Toast pilule bas d'ecran avec entree easeOutBack et retraction easeOutCubic
void toast(const char* msg, uint32_t ms = 1800);
void toast(const String& msg, uint32_t ms = 1800);
void drawToast(float dt = 0.016f);

// Widgets Material You + Bruce (zero heap alloc)
void card(int x, int y, int w, int h, uint32_t color, int r = Shape::CARD);
void cardOutlined(int x, int y, int w, int h, uint32_t fill, uint32_t border, int r = Shape::CARD);
void chip(int x, int y, int w, int h, const char* label, bool active);
void chip(int x, int y, int w, int h, const String& label, bool active);
void drawBadge(int x, int y, const char* label, uint32_t bg, uint32_t fg);
void drawScrollbar(int x, int y, int h, int total, int visible, int offset, uint32_t col);
bool progressBar(int x, int y, int w, int h, float frac, uint32_t color);
void togglePill(int x, int y, bool on);
void sliderRow(int x, int y, int w, float frac, const char* label, const char* value);
void sliderRow(int x, int y, int w, float frac, const String& label, const String& value);

// Barre d'onglets pilule unifiee (indicateur Tab discret)
void drawTabBar(const char* const* labels, int count, int active, int y = CONTENT_Y + 1);

// Liste deroulante amelioree : clamp strict, scrollbar fine, pill glissante, troncature propre.
// bottomPad reserve de la place pour la barre d'aide (defaut 12 px).
int drawMenuList(int x, int y, int w, int itemH, const std::vector<String>& items,
                 int sel, int scroll, uint32_t selColor, int bottomPad = 12);
int drawMenuListRaw(int x, int y, int w, int itemH, const char* const* items, int count,
                    int sel, int scroll, uint32_t selColor, int bottomPad = 12);

// Reinitialise le curseur glissant des listes lors d'un changement d'ecran
void resetListCursorAnim();
// Barre d'aide bas d'ecran opaque 12 px (Font0 compact, zero chevauchement)
void drawFooterBar(const char* hint, uint32_t textColor = 0);


// Invite de texte non-bloquant (sheet Material You avec animation d'ouverture)
struct TextPrompt {
  bool active = false;
  bool cancelled = false;
  String title;
  String value;
  bool password = false;
  int maxLen = 48;
  SlidePanel anim;
  void open(const String& t, const String& initial, bool pw = false, int max = 48);
  // true quand termine (Entree = valide, Esc = annule)
  bool update(const InputState& in);
  void draw();
  void drawContent(); // deja appele par draw()
};
