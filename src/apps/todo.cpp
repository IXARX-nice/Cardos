#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/storage.h"
#include "core/audio.h"
#include "config.h"
#include <vector>

// Liste de taches / Memo persistant (/cardos/system/todos.txt)
class TodoApp : public AppBase {
public:
  const char* title() const override { return L3("Taches", "Tasks", "Attivita"); }
  bool wantsEsc() const override { return !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    _sel = 0;
    _scroll = 0;
    load();
  }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      bool done = _prompt.update(in);
      draw();
      if (done) {
        if (!_prompt.cancelled && _prompt.value.length() > 0) {
          Item it; it.done = false; it.text = _prompt.value;
          _items.push_back(it);
          save();
          AudioFX::ok();
        }
      } else {
        _prompt.draw();
      }
      return;
    }

    int n = (int)_items.size();
    if (in.pressed('n') || in.pressed('+')) {
      _prompt.open(L3("Nouvelle tache", "New task", "Nuova attivita"), "", false, 36);
      draw();
      return;
    }
    if (n > 0) {
      if (in.pDown) { _sel = (_sel + 1) % n; AudioFX::navTick(); }
      if (in.pUp)   { _sel = (_sel - 1 + n) % n; AudioFX::navTick(); }
      if (in.pEnter || in.pSpace) {
        _items[(size_t)_sel].done = !_items[(size_t)_sel].done;
        save();
        AudioFX::click();
      }
      if (in.pDel || in.pressed('x')) {
        _items.erase(_items.begin() + _sel);
        if (_sel >= (int)_items.size() && _sel > 0) _sel--;
        save();
        AudioFX::back();
      }
    }
    draw();
  }

private:
  struct Item { bool done; String text; };
  std::vector<Item> _items;
  int _sel = 0, _scroll = 0;
  TextPrompt _prompt;

  void load() {
    _items.clear();
    fs::FS* fs = STO.defaultFs();
    if (!fs) return;
    String raw = STO.readFile(fs, String(DIR_SYSTEM) + "/todos.txt", 4096);
    int st = 0;
    while (st < (int)raw.length()) {
      int nl = raw.indexOf('\n', st);
      if (nl < 0) nl = (int)raw.length();
      String ln = raw.substring(st, nl);
      ln.trim();
      if (ln.length() >= 3 && (ln[0] == '0' || ln[0] == '1') && ln[1] == '|') {
        Item it; it.done = (ln[0] == '1'); it.text = ln.substring(2);
        _items.push_back(it);
      }
      st = nl + 1;
    }
  }

  void save() {
    fs::FS* fs = STO.defaultFs();
    if (!fs) return;
    String out;
    for (size_t i = 0; i < _items.size(); i++) {
      out += (_items[i].done ? "1|" : "0|") + _items[i].text + "\n";
    }
    STO.writeFile(fs, String(DIR_SYSTEM) + "/todos.txt", out);
  }

  void draw() {
    const Theme& t = th();
    clearBg();
    int n = (int)_items.size();
    int doneCnt = 0;
    for (int i = 0; i < n; i++) if (_items[(size_t)i].done) doneCnt++;
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.primary);
    char hdr[32];
    snprintf(hdr, sizeof(hdr), L3("Taches  %d/%d", "Tasks  %d/%d", "Lista  %d/%d"), doneCnt, n);
    CANVAS->drawString(hdr, 8, CONTENT_Y + 2);
    int y0 = CONTENT_Y + 18;
    if (n == 0) {
      cardOutlined(10, y0 + 12, scrW() - 20, 48, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(L3("Appuyez sur n pour ajouter", "Press n to add a task", "Premi n per aggiungere"), scrW() / 2, y0 + 36);
      CANVAS->setTextDatum(top_left);
    } else {
      const int rowH = 16;
      int vis = (scrH() - y0 - 14) / rowH;
      if (vis < 1) vis = 1;
      if (_sel < _scroll) _scroll = _sel;
      if (_sel >= _scroll + vis) _scroll = _sel - vis + 1;
      char buf[34];
      for (int i = 0; i < vis; i++) {
        int idx = _scroll + i;
        if (idx >= n) break;
        const Item& it = _items[(size_t)idx];
        int y = y0 + i * rowH;
        bool sel = (idx == _sel);
        CANVAS->fillRoundRect(6, y, scrW() - 12, rowH - 2, 5,
                              sel ? t.surfaceContainerHigh : t.surfaceContainerLow);
        if (sel) CANVAS->drawRoundRect(6, y, scrW() - 12, rowH - 2, 5, t.primary);
        CANVAS->fillRoundRect(10, y + 3, 9, 9, 3, it.done ? t.ok : t.outlineVariant);
        if (it.done) CANVAS->fillRect(12, y + 6, 5, 2, t.onPrimary);
        CANVAS->setTextColor(it.done ? t.sub : t.text);
        truncateText(it.text.c_str(), scrW() - 36, buf, sizeof(buf));
        CANVAS->drawString(buf, 24, y + 1);
      }
    }
    CANVAS->setTextColor(t.sub);
    drawFooterBar(tr(StrId::FTR_TODO));
  }
};

AppBase* createTodoApp() { return new TodoApp(); }
