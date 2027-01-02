#include "ui/appicons.h"
#include "core/ui.h"
#include <string.h>

// Toutes les icones sont centrees sur (cx, cy) dans une boite 14x14 px
// avec des primitives geometriques propres facon Material Design 3.
bool drawAppIcon(const char* id, int cx, int cy, uint32_t fg, uint32_t bg) {
  if (!id || !CANVAS) return false;
  auto* c = CANVAS;

  if (strcmp(id, "files") == 0) {
    // Dossier arrondi Material
    c->fillRoundRect(cx - 6, cy - 3, 12, 8, 2, fg);
    c->fillRoundRect(cx - 6, cy - 5, 5, 3, 1, fg);
    c->drawFastHLine(cx - 4, cy - 1, 8, bg);
    return true;
  }
  if (strcmp(id, "notes") == 0) {
    // Bloc-notes avec lignes
    c->drawRoundRect(cx - 5, cy - 6, 10, 12, 2, fg);
    c->drawFastHLine(cx - 3, cy - 3, 6, fg);
    c->drawFastHLine(cx - 3, cy,     6, fg);
    c->drawFastHLine(cx - 3, cy + 3, 4, fg);
    return true;
  }
  if (strcmp(id, "calc") == 0) {
    // Calculatrice 2x2 boutons
    c->drawRoundRect(cx - 5, cy - 6, 10, 12, 2, fg);
    c->fillRect(cx - 3, cy - 4, 6, 2, fg);
    c->fillRect(cx - 3, cy,     2, 2, fg);
    c->fillRect(cx + 1, cy,     2, 2, fg);
    c->fillRect(cx - 3, cy + 3, 2, 2, fg);
    c->fillRect(cx + 1, cy + 3, 2, 2, fg);
    return true;
  }
  if (strcmp(id, "clock") == 0) {
    // Horloge ronde avec aiguilles
    c->drawCircle(cx, cy, 6, fg);
    c->drawLine(cx, cy, cx, cy - 4, fg);
    c->drawLine(cx, cy, cx + 3, cy + 1, fg);
    c->fillCircle(cx, cy, 1, fg);
    return true;
  }
  if (strcmp(id, "nettools") == 0) {
    // Globe / noeuds reseau
    c->drawCircle(cx, cy, 6, fg);
    c->drawEllipse(cx, cy, 3, 6, fg);
    c->drawFastHLine(cx - 5, cy, 11, fg);
    return true;
  }
  if (strcmp(id, "ble") == 0) {
    // Rune Bluetooth nette
    c->drawLine(cx, cy - 6, cx, cy + 6, fg);
    c->drawLine(cx, cy - 6, cx + 4, cy - 3, fg);
    c->drawLine(cx + 4, cy - 3, cx - 4, cy + 3, fg);
    c->drawLine(cx, cy + 6, cx + 4, cy + 3, fg);
    c->drawLine(cx + 4, cy + 3, cx - 4, cy - 3, fg);
    return true;
  }
  if (strcmp(id, "security") == 0) {
    // Bouclier defensif
    c->fillRoundRect(cx - 5, cy - 6, 10, 7, 2, fg);
    c->fillTriangle(cx - 5, cy, cx + 5, cy, cx, cy + 6, fg);
    c->drawLine(cx - 2, cy - 1, cx - 1, cy + 1, bg);
    c->drawLine(cx - 1, cy + 1, cx + 3, cy - 3, bg);
    return true;
  }
  if (strcmp(id, "ir") == 0) {
    // Telecommande + ondes IR
    c->fillRoundRect(cx - 3, cy - 1, 6, 7, 2, fg);
    c->fillCircle(cx, cy - 3, 1, fg);
    c->drawArc(cx, cy - 2, 4, 5, 220.f, 320.f, fg);
    c->drawArc(cx, cy - 2, 6, 7, 225.f, 315.f, fg);
    return true;
  }
  if (strcmp(id, "audio") == 0) {
    // Double croche musicale
    c->fillCircle(cx - 3, cy + 4, 2, fg);
    c->fillCircle(cx + 3, cy + 2, 2, fg);
    c->drawFastVLine(cx - 1, cy - 5, 9, fg);
    c->drawFastVLine(cx + 5, cy - 6, 8, fg);
    c->drawLine(cx - 1, cy - 5, cx + 5, cy - 6, fg);
    c->drawLine(cx - 1, cy - 4, cx + 5, cy - 5, fg);
    return true;
  }
  if (strcmp(id, "gpio") == 0) {
    // Puce electronique / I2C
    c->drawRoundRect(cx - 4, cy - 4, 8, 8, 1, fg);
    c->fillRect(cx - 2, cy - 2, 4, 4, fg);
    for (int d = -2; d <= 2; d += 2) {
      c->drawFastVLine(cx + d, cy - 6, 2, fg);
      c->drawFastVLine(cx + d, cy + 5, 2, fg);
      c->drawFastHLine(cx - 6, cy + d, 2, fg);
      c->drawFastHLine(cx + 5, cy + d, 2, fg);
    }
    return true;
  }
  if (strcmp(id, "ebook") == 0) {
    // Livre ouvert
    c->drawRoundRect(cx - 6, cy - 4, 6, 9, 1, fg);
    c->drawRoundRect(cx, cy - 4, 6, 9, 1, fg);
    c->drawFastVLine(cx, cy - 4, 9, fg);
    c->drawFastHLine(cx - 4, cy - 1, 2, fg);
    c->drawFastHLine(cx + 2, cy - 1, 2, fg);
    return true;
  }
  if (strcmp(id, "snake") == 0) {
    // Serpent S arrondi
    c->fillRoundRect(cx - 5, cy - 5, 8, 3, 1, fg);
    c->fillRoundRect(cx + 1, cy - 5, 3, 6, 1, fg);
    c->fillRoundRect(cx - 4, cy - 1, 8, 3, 1, fg);
    c->fillRoundRect(cx - 4, cy - 1, 3, 6, 1, fg);
    c->fillRoundRect(cx - 4, cy + 3, 8, 3, 1, fg);
    c->fillCircle(cx + 4, cy + 4, 1, bg);
    return true;
  }
  if (strcmp(id, "tetris") == 0) {
    // Tetromino T
    c->fillRect(cx - 5, cy - 3, 11, 3, fg);
    c->fillRect(cx - 1, cy,     3, 4, fg);
    c->drawFastVLine(cx - 2, cy - 3, 3, bg);
    c->drawFastVLine(cx + 2, cy - 3, 3, bg);
    c->drawFastHLine(cx - 1, cy,     3, bg);
    return true;
  }
  if (strcmp(id, "flappy") == 0) {
    // Oiseau minimaliste
    c->fillEllipse(cx - 1, cy, 5, 4, fg);
    c->fillTriangle(cx + 3, cy - 1, cx + 7, cy, cx + 3, cy + 2, fg);
    c->fillCircle(cx + 1, cy - 1, 1, bg);
    c->drawLine(cx - 4, cy + 1, cx - 1, cy + 2, bg);
    return true;
  }
  if (strcmp(id, "geodash") == 0) {
    // Cube geometrique avec oeil
    c->fillRoundRect(cx - 5, cy - 5, 10, 10, 2, fg);
    c->fillRect(cx - 3, cy - 2, 2, 2, bg);
    c->fillRect(cx + 1, cy - 2, 2, 2, bg);
    c->fillRect(cx - 3, cy + 2, 6, 2, bg);
    return true;
  }
  if (strcmp(id, "game2048") == 0) {
    // Grille 2x2 tuiles
    c->fillRoundRect(cx - 5, cy - 5, 4, 4, 1, fg);
    c->drawRoundRect(cx + 1, cy - 5, 4, 4, 1, fg);
    c->drawRoundRect(cx - 5, cy + 1, 4, 4, 1, fg);
    c->fillRoundRect(cx + 1, cy + 1, 4, 4, 1, fg);
    return true;
  }
  if (strcmp(id, "chip8") == 0) {
    // Manette retro
    c->fillRoundRect(cx - 6, cy - 3, 12, 7, 3, fg);
    c->drawFastHLine(cx - 4, cy, 3, bg);
    c->drawFastVLine(cx - 3, cy - 1, 3, bg);
    c->fillCircle(cx + 2, cy - 1, 1, bg);
    c->fillCircle(cx + 4, cy + 1, 1, bg);
    return true;
  }
  if (strcmp(id, "app-manager") == 0) {
    // Grille d'applications 2x2 + losange
    c->fillRoundRect(cx - 5, cy - 5, 4, 4, 1, fg);
    c->fillRoundRect(cx + 1, cy - 5, 4, 4, 1, fg);
    c->fillRoundRect(cx - 5, cy + 1, 4, 4, 1, fg);
    c->fillCircle(cx + 3, cy + 3, 2, fg);
    return true;
  }
  if (strcmp(id, "app-installer") == 0) {
    // Fleche telechargement dans bac
    c->drawFastVLine(cx, cy - 6, 7, fg);
    c->drawLine(cx - 3, cy - 1, cx, cy + 2, fg);
    c->drawLine(cx + 3, cy - 1, cx, cy + 2, fg);
    c->drawLine(cx - 5, cy + 2, cx - 5, cy + 5, fg);
    c->drawLine(cx + 5, cy + 2, cx + 5, cy + 5, fg);
    c->drawFastHLine(cx - 5, cy + 5, 11, fg);
    return true;
  }
  if (strcmp(id, "app-store") == 0) {
    // Sac boutique
    c->fillRoundRect(cx - 5, cy - 2, 10, 8, 2, fg);
    c->drawArc(cx, cy - 2, 3, 4, 180.f, 360.f, fg);
    c->fillCircle(cx, cy + 2, 1, bg);
    return true;
  }
  if (strcmp(id, "app-studio") == 0) {
    // Balises code < />
    c->drawLine(cx - 3, cy - 3, cx - 6, cy, fg);
    c->drawLine(cx - 6, cy, cx - 3, cy + 3, fg);
    c->drawLine(cx + 3, cy - 3, cx + 6, cy, fg);
    c->drawLine(cx + 6, cy, cx + 3, cy + 3, fg);
    c->drawLine(cx + 1, cy - 4, cx - 1, cy + 4, fg);
    return true;
  }
  if (strcmp(id, "terminal") == 0) {
    // Invite console >_
    c->drawRoundRect(cx - 6, cy - 5, 12, 10, 2, fg);
    c->drawLine(cx - 4, cy - 2, cx - 1, cy, fg);
    c->drawLine(cx - 1, cy, cx - 4, cy + 2, fg);
    c->drawFastHLine(cx + 1, cy + 2, 3, fg);
    return true;
  }
  if (strcmp(id, "converter") == 0) {
    // Double fleche d'echange
    c->drawFastHLine(cx - 5, cy - 2, 10, fg);
    c->drawLine(cx + 2, cy - 5, cx + 5, cy - 2, fg);
    c->drawLine(cx + 2, cy + 1, cx + 5, cy - 2, fg);
    c->drawFastHLine(cx - 5, cy + 3, 10, fg);
    c->drawLine(cx - 2, cy,     cx - 5, cy + 3, fg);
    c->drawLine(cx - 2, cy + 6, cx - 5, cy + 3, fg);
    return true;
  }
  if (strcmp(id, "todo") == 0) {
    // Checklist cochee
    c->drawLine(cx - 6, cy - 3, cx - 4, cy - 1, fg);
    c->drawLine(cx - 4, cy - 1, cx - 1, cy - 4, fg);
    c->drawFastHLine(cx + 1, cy - 2, 5, fg);
    c->drawLine(cx - 6, cy + 3, cx - 4, cy + 5, fg);
    c->drawLine(cx - 4, cy + 5, cx - 1, cy + 2, fg);
    c->drawFastHLine(cx + 1, cy + 3, 5, fg);
    return true;
  }
  if (strcmp(id, "settings") == 0) {
    // Engrenage Material You
    c->fillCircle(cx, cy, 4, fg);
    for (int i = 0; i < 4; i++) {
      if (i == 0) c->fillRect(cx - 1, cy - 6, 3, 13, fg);
      if (i == 1) c->fillRect(cx - 6, cy - 1, 13, 3, fg);
    }
    c->drawLine(cx - 4, cy - 4, cx + 4, cy + 4, fg);
    c->drawLine(cx + 4, cy - 4, cx - 4, cy + 4, fg);
    c->fillCircle(cx, cy, 2, bg);
    return true;
  }
  if (strcmp(id, "secvault") == 0) {
    c->drawRoundRect(cx - 5, cy - 1, 10, 7, 2, fg);
    c->drawCircle(cx, cy - 2, 3, fg);
    c->fillCircle(cx, cy + 2, 1, fg);
    return true;
  }
  if (strcmp(id, "audiolab") == 0) {
    c->fillRect(cx - 6, cy, 2, 5, fg);
    c->fillRect(cx - 3, cy - 4, 2, 9, fg);
    c->fillRect(cx, cy - 6, 2, 11, fg);
    c->fillRect(cx + 3, cy - 2, 2, 7, fg);
    return true;
  }
  if (strcmp(id, "toolkit") == 0) {
    c->drawRect(cx - 6, cy - 6, 5, 5, fg);
    c->drawRect(cx + 1, cy - 6, 5, 5, fg);
    c->drawRect(cx - 6, cy + 1, 5, 5, fg);
    c->fillRect(cx + 2, cy + 2, 3, 3, fg);
    return true;
  }
  if (strcmp(id, "netpro") == 0) {
    c->drawCircle(cx, cy, 6, fg);
    c->drawLine(cx - 6, cy, cx + 6, cy, fg);
    c->drawEllipse(cx, cy, 3, 6, fg);
    return true;
  }
  if (strcmp(id, "mines") == 0) {
    c->fillCircle(cx, cy, 4, fg);
    c->drawLine(cx - 6, cy, cx + 6, cy, fg);
    c->drawLine(cx, cy - 6, cx, cy + 6, fg);
    c->fillCircle(cx - 1, cy - 1, 1, bg);
    return true;
  }
  if (strcmp(id, "breakout") == 0) {
    c->fillRect(cx - 6, cy - 5, 5, 2, fg);
    c->fillRect(cx + 1, cy - 5, 5, 2, fg);
    c->fillCircle(cx, cy, 2, fg);
    c->fillRoundRect(cx - 5, cy + 4, 10, 2, 1, fg);
    return true;
  }
  if (strcmp(id, "scores") == 0) {
    c->fillRect(cx - 6, cy + 1, 3, 5, fg);
    c->fillRect(cx - 2, cy - 4, 4, 10, fg);
    c->fillRect(cx + 3, cy - 1, 3, 7, fg);
    return true;
  }
  if (strcmp(id, "cybernet") == 0) {
    c->drawCircle(cx, cy, 6, fg);
    c->drawCircle(cx, cy, 3, fg);
    c->fillCircle(cx, cy, 1, fg);
    c->drawLine(cx, cy, cx + 5, cy - 4, fg);
    return true;
  }
  if (strcmp(id, "hwdeck") == 0) {
    c->drawLine(cx - 6, cy + 3, cx - 3, cy + 3, fg);
    c->drawLine(cx - 3, cy + 3, cx - 3, cy - 3, fg);
    c->drawLine(cx - 3, cy - 3, cx + 1, cy - 3, fg);
    c->drawLine(cx + 1, cy - 3, cx + 1, cy + 3, fg);
    c->drawLine(cx + 1, cy + 3, cx + 6, cy + 3, fg);
    return true;
  }
  if (strcmp(id, "cybersec") == 0) {
    c->fillRoundRect(cx - 6, cy - 4, 12, 9, 2, fg);
    c->drawFastHLine(cx - 4, cy - 1, 3, bg);
    c->drawFastHLine(cx + 1, cy - 1, 3, bg);
    c->drawFastHLine(cx - 4, cy + 2, 8, bg);
    return true;
  }
  if (strcmp(id, "codepad") == 0) {
    c->drawLine(cx - 2, cy - 4, cx - 6, cy, fg);
    c->drawLine(cx - 6, cy, cx - 2, cy + 4, fg);
    c->drawLine(cx + 2, cy - 4, cx + 6, cy, fg);
    c->drawLine(cx + 6, cy, cx + 2, cy + 4, fg);
    return true;
  }
  if (strcmp(id, "deckinfo") == 0) {
    c->drawRoundRect(cx - 5, cy - 5, 10, 10, 2, fg);
    c->fillRect(cx - 2, cy - 2, 4, 4, fg);
    c->drawFastVLine(cx - 2, cy - 7, 2, fg);
    c->drawFastVLine(cx + 2, cy - 7, 2, fg);
    c->drawFastVLine(cx - 2, cy + 5, 2, fg);
    c->drawFastVLine(cx + 2, cy + 5, 2, fg);
    return true;
  }
  // Icone modulaire par defaut pour apps .capp
  c->drawRoundRect(cx - 5, cy - 5, 10, 10, 2, fg);
  c->fillCircle(cx, cy, 2, fg);
  return true;
}
