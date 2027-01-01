#pragma once
#include <Arduino.h>
#include <vector>

// =============================================================================
// CardOS ADV v2.0.0 - Services legers du noyau :
//   - Presse-papiers circulaire global (5 entrees)
//   - Tableau des scores unifie (/cardos/system/scores.json)
//   - Journal de demarrage / crash (/cardos/system/boot.log)
//   - Sauvegarde / Restauration (/cardos/system/backup.json)
//   - Verrouillage PIN 4 chiffres (SHA-256 sale dans /cardos/system/pin.hash)
//   - Favoris epingles launcher (touches 1-4, /cardos/system/favs.txt)
// =============================================================================
namespace Clipboard {
  void push(const String& text);
  int count();
  String get(int idx); // 0 = plus recent
  String latest();
}

namespace ScoreMgr {
  struct Entry {
    String game;
    int best;
  };
  void submit(const char* gameId, int score);
  int getBest(const char* gameId);
  std::vector<Entry> loadAll();
}

namespace BootLog {
  void recordBoot();
  String readTail(size_t maxChars = 1024);
  void clear();
}

namespace BackupMgr {
  bool exportAll(String& outErr);
  bool importAll(String& outErr);
}

namespace PinLock {
  bool isSet();
  bool setPin(const char* pin4);
  void clearPin();
  bool verify(const char* pin4);
}

namespace FavMgr {
  static constexpr int MAX_FAVS = 4;
  void load(String out[MAX_FAVS]);
  void save(const String favs[MAX_FAVS]);
  bool toggle(const String& appId);
  bool isFav(const String& appId);
}
