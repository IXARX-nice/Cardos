#pragma once
#include <Arduino.h>
#include <vector>
#include "core/input.h"

// Command Palette fuzzy (Ctrl+K ou 'k' sur le launcher)
class CommandPalette {
public:
  bool isVisible() const { return _open; }
  void open();
  void close();
  // Retourne true si une action a ete declenchee (l'id d'app eventuel est dans outLaunchAppId)
  bool update(const InputState& in, String& outLaunchAppId, bool& outWantShot);
  void draw() const;

private:
  struct Entry {
    String label;
    String tag;
    String appId; // non vide = lancer app
    int actionId; // >= 0 = action OS
    int score;
  };
  bool _open = false;
  String _query;
  int _sel = 0;
  std::vector<Entry> _results;
  void rebuild();
};
