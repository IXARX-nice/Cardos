#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/extras.h"
#include <stdio.h>

class ScoresApp : public AppBase {
public:
  const char* title() const override { return L3("Scores", "Scores", "Punteggi"); }
  bool wantsEsc() const override { return true; }

  void onEnter() override { _entries = ScoreMgr::loadAll(); }

  void onUpdate(const InputState& in) override {
    if (in.pressed('r')) _entries = ScoreMgr::loadAll();
    const Theme& t = th();
    clearBg();
    int y = CONTENT_Y + 4;
    for (size_t i = 0; i < _entries.size() && y < scrH() - 14; i++) {
      CANVAS->fillRoundRect(10, y, scrW() - 20, 12, 4, t.surfaceContainer);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(_entries[i].game.c_str(), 18, y + 2);
      CANVAS->setTextDatum(top_right);
      CANVAS->setTextColor(_entries[i].best > 0 ? t.primary : t.sub);
      char sb[16]; snprintf(sb, sizeof(sb), "%d", _entries[i].best);
      CANVAS->drawString(sb, scrW() - 18, y + 2);
      CANVAS->setTextDatum(top_left);
      y += 13;
    }
    drawFooterBar(L3("r:Actualiser  ESC:Retour", "r:Refresh  ESC:Back", "r:Aggiorna  ESC:Indietro"));
  }

private:
  std::vector<ScoreMgr::Entry> _entries;
};

AppBase* createScoresApp() { return new ScoresApp(); }
