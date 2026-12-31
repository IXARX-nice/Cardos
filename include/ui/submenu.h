#pragma once
#include <Arduino.h>
#include <stdint.h>
#include "core/input.h"
#include "core/anim.h"

// =============================================================================
// CardOS ADV — Composant SubMenu reutilisable (split-pane / drawer 240x135)
// -----------------------------------------------------------------------------
// - Layout adaptatif 240x135 :
//     * Volet gauche (rail / liste principale) avec pill de selection animee,
//       compteur d'items ("3/12") et scrollbar fine animee.
//     * Volet droit (panneau contextuel : description tronquee, valeur/toggle/
//       slider, badge de raccourci, OU liste d'actions rapides).
// - Mode overlay drawer (`open()`) : glissement fluide (SlidePanel + clipRect),
//   breadcrumb ("Parent > Titre"), indicateur de volet actif net.
// - Mode integre (`setEmbedded(true)`) : remplit la zone CONTENT_Y..DISP_H.
// - ZERO allocation heap dans draw().
// - Gestion clavier irreprochable :
//     * UP/DOWN (w/s, ;/., Fn+arrows) : deplacement dans le volet actif
//     * RIGHT / LEFT (d/a, /, ,)      : navigation volet gauche <-> droit
//                                       (ou ajustement valeur si item reglable)
//     * PANE_SWITCH (m / Opt)         : bascule explicite de volet
//     * TAB / SHIFT+TAB               : bascule volet (en overlay) sans conflit
//     * CONFIRM (Entree/Espace)       : valide sans double declenchement
//     * BACK (Esc / `)                : retour volet gauche ou fermeture propre
// =============================================================================

struct SubMenuItem {
  const char* label;     // libelle principal
  const char* desc;      // description contextuelle (tronquee proprement)
  const char* shortcut;  // badge compact (ex. "ENT", "m", "f", nullptr)
  const char* value;     // valeur a droite ou dans le panneau droit (optionnel)
  int8_t kind = 0;       // 0=action, 1=toggle, 2=slider, 3=submenu/info
  bool flag = false;     // etat toggle si kind == 1
  float frac = 0.f;      // progression 0..1 si kind == 2
  uint32_t accent = 0;   // 0 = primary du theme
};

enum class SubMenuEvent : uint8_t {
  None = 0,
  Closed,
  ItemActivated,
  ActionActivated,
  AdjustedLeft,
  AdjustedRight,
  SelectionChanged
};

struct SubMenuResult {
  SubMenuEvent event = SubMenuEvent::None;
  int itemIdx = -1;
  int actionIdx = -1;
};

class SubMenu {
public:
  // Configuration (pointeurs statiques / persistants : zero copie heap)
  void configure(const char* breadcrumb, const char* title,
                 const SubMenuItem* items, int itemCount,
                 const SubMenuItem* actions = nullptr, int actionCount = 0);

  void setItems(const SubMenuItem* items, int itemCount);
  void setActions(const SubMenuItem* actions, int actionCount);
  void setEmbedded(bool emb) { _embedded = emb; if (emb) { _open = true; _slide.snapOpen(); } }
  void setSplitWidth(int leftW) { _leftW = leftW; }

  void open(int initialSel = 0);
  void close();
  bool isOpen() const { return _open || _slide.isVisible(); }
  bool active() const { return _open; }

  int sel() const { return _sel; }
  int actionSel() const { return _actSel; }
  int activePane() const { return _pane; } // 0 = gauche (liste), 1 = droit (actions)
  void setSel(int i);
  void setPane(int p);

  SubMenuResult update(const InputState& in);
  void draw();

private:
  const char* _breadcrumb = nullptr;
  const char* _title = "";
  const SubMenuItem* _items = nullptr;
  int _itemCount = 0;
  const SubMenuItem* _actions = nullptr;
  int _actionCount = 0;

  bool _embedded = false;
  bool _open = false;
  int _leftW = 122; // largeur du volet gauche sur 240px

  int _sel = 0, _scroll = 0;
  int _actSel = 0, _actScroll = 0;
  int _pane = 0; // 0 = liste principale, 1 = volet contextuel

  SlidePanel _slide;
  SpringFloat _pillLeft;
  SpringFloat _pillRight;
  bool _animInit = false;

  void ensureAnimInit();
  void clampIndices();
  int visibleRows(int listH, int rowH) const;
};
