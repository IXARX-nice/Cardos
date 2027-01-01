#pragma once
#include <stdint.h>

// Dessine une icone vectorielle epuree Material You (16x16 px) centree en (cx, cy).
// Retourne true si une icone dediee existe pour appId, sinon false (fallback .capp).
bool drawAppIcon(const char* appId, int cx, int cy, uint32_t fg, uint32_t bg);
