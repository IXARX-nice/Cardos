#include "apps/apps.h"
#include "core/ui.h"
#include "core/storage.h"
#include "core/audio.h"
#include <vector>

// Pixel Notes : liste des .txt/.md + editeur plein ecran avec sauvegarde SD.
class NotesApp : public AppBase {
public:
  const char* title() const override { return "Notes"; }
  bool wantsEsc() const override { return _mode == Mode::List && !_prompt.active; }
  bool wantsTextInput() const override { return _mode == Mode::Edit || _prompt.active; }

  void onEnter() override {
    _fs = STO.sdOk ? STO.fsByIndex(0) : STO.fsByIndex(1);
    reload();
  }
  void onExit() override {
    if (_mode == Mode::Edit) save();
  }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      bool done = _prompt.update(in);
      if (_mode == Mode::List) drawList(); else drawEdit();
      if (done) {
        if (!_prompt.cancelled) {
          String v = _prompt.value;
          v.trim();
          if (v.length()) {
            if (v.indexOf('.') < 0) v += ".txt";
            _curFile = String(DIR_NOTES) + "/" + v;
            _text = "";
            _cursor = 0;
            _mode = Mode::Edit;
            save();
            toast("Note creee");
          }
        }
      } else {
        _prompt.draw();
      }
      return;
    }
    if (_mode == Mode::List) updateList(in);
    else updateEdit(in);
    if (_mode == Mode::List) drawList();
    else drawEdit();
  }

private:
  enum class Mode { List, Edit };
  Mode _mode = Mode::List;
  fs::FS* _fs = nullptr;
  std::vector<FSEntry> _notes;
  int _sel = 0, _scroll = 0;
  TextPrompt _prompt;
  String _curFile;
  String _text;
  int _cursor = 0;      // index dans _text
  int _topLine = 0;
  bool _confirmDel = false;
  uint32_t _lastSaveHint = 0;

  void reload() {
    _notes.clear();
    auto all = STO.list(_fs, DIR_NOTES);
    for (auto& e : all)
      if (!e.isDir && (STO.hasExt(e.name, ".txt") || STO.hasExt(e.name, ".md"))) _notes.push_back(e);
    if (_sel >= (int)_notes.size()) _sel = max(0, (int)_notes.size() - 1);
    _scroll = 0;
  }

  void save() {
    if (_curFile.length() == 0) return;
    if (STO.writeFile(_fs, _curFile, _text)) {
      _lastSaveHint = millis();
    }
  }

  void openSelected() {
    if (_notes.empty()) return;
    _curFile = String(DIR_NOTES) + "/" + _notes[_sel].name;
    _text = STO.readFile(_fs, _curFile, 32768);
    _cursor = (int)_text.length();
    _topLine = 0;
    _mode = Mode::Edit;
    AudioFX::click();
  }

  void updateList(const InputState& in) {
    int n = (int)_notes.size();
    if (in.pDown && _sel < n - 1) { _sel++; _confirmDel = false; AudioFX::navTick(); }
    if (in.pUp && _sel > 0) { _sel--; _confirmDel = false; AudioFX::navTick(); }
    if (in.pEnter) openSelected();
    if (in.pressed('n')) _prompt.open("Nouvelle note (nom)", "");
    if (in.pDel && n > 0) {
      if (!_confirmDel) { _confirmDel = true; toast("Del = confirmer suppression"); }
      else {
        STO.removePath(_fs, String(DIR_NOTES) + "/" + _notes[_sel].name);
        toast("Note supprimee");
        reload();
      }
    }
  }

  // Conversion index <-> ligne/colonne (retour dur a 28 caracteres)
  void cursorToLineCol(int& line, int& col) const {
    line = 0; col = 0;
    for (int i = 0; i < _cursor && i < (int)_text.length(); i++) {
      if (_text[i] == '\n') { line++; col = 0; }
      else {
        col++;
        if (col >= 28) { line++; col = 0; }
      }
    }
  }
  int lineColToIndex(int line, int col) const {
    int l = 0, c = 0;
    for (int i = 0; i <= (int)_text.length(); i++) {
      if (l == line && c == col) return i;
      if (i >= (int)_text.length()) break;
      if (_text[i] == '\n') { l++; c = 0; }
      else { c++; if (c >= 28) { l++; c = 0; } }
    }
    return (int)_text.length();
  }

  void updateEdit(const InputState& in) {
    if (in.pEsc) {
      save();
      _mode = Mode::List;
      reload();
      AudioFX::back();
      return;
    }
    if (in.ctrl && in.pressed('s')) {
      save();
      toast("Enregistre");
      AudioFX::ok();
      return;
    }
    if (in.pBackspace && _cursor > 0) {
      _text.remove(_cursor - 1, 1);
      _cursor--;
      return;
    }
    if (in.pDel && _cursor < (int)_text.length()) {
      _text.remove(_cursor, 1);
      return;
    }
    if (in.pLeft && _cursor > 0) _cursor--;
    if (in.pRight && _cursor < (int)_text.length()) _cursor++;
    if (in.pUp || in.pDown) {
      int line, col;
      cursorToLineCol(line, col);
      line += in.pDown ? 1 : -1;
      if (line < 0) line = 0;
      _cursor = lineColToIndex(line, col);
    }
    if (in.pEnter) {
      _text = _text.substring(0, _cursor) + "\n" + _text.substring(_cursor);
      _cursor++;
    }
    for (size_t i = 0; i < in.chars.length(); i++) {
      char c = in.chars[i];
      if (c < 32 || c >= 127) continue;
      if ((int)_text.length() > 60000) break;
      _text = _text.substring(0, _cursor) + String(c) + _text.substring(_cursor);
      _cursor++;
    }
    // Autosave paresseux (1.5 s apres la derniere frappe)
    if (millis() - _lastSaveHint > 1500 && _text.length()) {
      // persiste seulement si modifie : comparaison rapide par taille+contenu cher, on sauve au hint
    }
  }

  void drawList() {
    const Theme& t = th();
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(top_left);
    CANVAS->drawString(String(DIR_NOTES) + "  (" + String(_notes.size()) + ")", 6, CONTENT_Y + 1);
    CANVAS->setTextDatum(top_left);
    std::vector<String> names;
    for (auto& e : _notes) names.push_back(e.name + "  " + STO.fmtSize(e.size));
    if (names.empty()) names.push_back("(aucune note — touche n)");
    _scroll = drawMenuList(4, CONTENT_Y + 13, scrW() - 8, 13, names, _sel, _scroll, t.primaryContainer, 14);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(bottom_left);
    CANVAS->drawString("Entree=Editer n=Nouvelle Del=Supprimer", 6, scrH() - 2);
    CANVAS->setTextDatum(top_left);
  }

  void drawEdit() {
    const Theme& t = th();
    // Barre de titre legere
    CANVAS->fillRoundRect(4, CONTENT_Y, scrW() - 8, 70, 10, t.surface);
    String fname = _curFile.substring(String(DIR_NOTES).length() + 1);
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.accent);
    CANVAS->setTextDatum(top_left);
    CANVAS->drawString(fname, 8, CONTENT_Y + 3);
    CANVAS->setTextColor(t.sub);
    bool savedRecently = (millis() - _lastSaveHint < 1500);
    CANVAS->drawString(savedRecently ? "Enregistre" : "Ctrl+S pour sauver", scrW() - 92, CONTENT_Y + 3);

    int line, col;
    cursorToLineCol(line, col);
    const int perPage = 5;
    if (line < _topLine) _topLine = line;
    if (line >= _topLine + perPage) _topLine = line - perPage + 1;

    CANVAS->setTextColor(t.text);
    int y = CONTENT_Y + 15;
    int curLine = 0;
    String cur;
    int idx = 0;
    for (int i = 0; i <= (int)_text.length(); i++) {
      char c = (i < (int)_text.length()) ? _text[i] : '\n';
      bool endLine = (c == '\n');
      if (!endLine) {
        cur += c;
        if ((int)cur.length() >= 28) endLine = true;
      }
      if (endLine) {
        if (curLine >= _topLine && curLine < _topLine + perPage) {
          CANVAS->drawString(cur.length() ? cur : " ", 8, y);
          if (curLine == line) {
            int cx = 8 + col * 8;
            CANVAS->fillRect(cx, y + 1, 6, 8, mixColor(t.accent, t.bg, 0.35f));
            CANVAS->setTextColor(t.text);
            CANVAS->drawString(cur, 8, y);
          }
          y += 11;
        }
        curLine++;
        cur = "";
        idx = i + 1;
        if (curLine >= _topLine + perPage && line < curLine) break;
      }
    }
    (void)idx;
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(bottom_left);
    CANVAS->drawString("Esc=Sauver+Retour  Ctrl+S  Fleches=Curseur", 6, scrH() - 2);
    CANVAS->setTextDatum(top_left);
  }
};

AppBase* createNotesApp() { return new NotesApp(); }
