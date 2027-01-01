#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/storage.h"
#include "core/audio.h"
#include <vector>

// Pixel Notes : liste .txt/.md + editeur avec curseur exact mesure par textWidth().
class NotesApp : public AppBase {
public:
  const char* title() const override { return L3("Notes", "Notes", "Note"); }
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
            _topLine = 0;
            _mode = Mode::Edit;
            save();
            toast(L3("Note creee", "Note created", "Nota creata"));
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
  int _cursor = 0;
  int _topLine = 0;
  bool _confirmDel = false;
  uint32_t _lastSaveHint = 0;

  // Decoupage visuel exact en lignes selon la largeur reelle en pixels (Font2)
  struct VLine { int start; int len; };
  std::vector<VLine> _vlines;

  void buildWrappedLines(int maxW) {
    _vlines.clear();
    CANVAS->setFont(&fonts::Font2);
    int len = (int)_text.length();
    int lineStart = 0;
    int i = 0;
    while (i <= len) {
      if (i == len || _text[i] == '\n') {
        _vlines.push_back({lineStart, i - lineStart});
        lineStart = i + 1;
        i++;
        continue;
      }
      String sub = _text.substring(lineStart, i + 1);
      if (CANVAS->textWidth(sub) > maxW && i > lineStart) {
        _vlines.push_back({lineStart, i - lineStart});
        lineStart = i;
        continue;
      }
      i++;
    }
    if (_vlines.empty()) _vlines.push_back({0, 0});
  }

  void cursorLineCol(int& outLine, int& outCol) const {
    outLine = 0;
    outCol = 0;
    for (int l = 0; l < (int)_vlines.size(); l++) {
      int st = _vlines[l].start;
      int en = st + _vlines[l].len;
      if (_cursor >= st && _cursor <= en) {
        // Si on est exactement au debut de la ligne suivante wrappee, reste proprement
        outLine = l;
        outCol = _cursor - st;
        if (_cursor == en && l + 1 < (int)_vlines.size() && _vlines[l + 1].start == en) {
          outLine = l + 1;
          outCol = 0;
        }
        return;
      }
    }
    if (!_vlines.empty()) {
      outLine = (int)_vlines.size() - 1;
      outCol = _vlines.back().len;
    }
  }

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
    if (in.pressed('n')) _prompt.open(L3("Nouvelle note (nom)", "New note (name)", "Nuova nota (nome)"), "");
    if ((in.pDel || in.pBackspace) && n > 0) {
      if (!_confirmDel) { _confirmDel = true; toast(L3("DEL x2 = confirmer", "DEL x2 = confirm", "DEL x2 = conferma")); }
      else {
        STO.removePath(_fs, String(DIR_NOTES) + "/" + _notes[_sel].name);
        toast(L3("Note supprimee", "Note deleted", "Nota eliminata"));
        _confirmDel = false;
        reload();
      }
    }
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
      toast(L3("Enregistre", "Saved", "Salvato"));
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
      buildWrappedLines(scrW() - 22);
      int line, col;
      cursorLineCol(line, col);
      int nl = line + (in.pDown ? 1 : -1);
      if (nl < 0) nl = 0;
      if (nl >= (int)_vlines.size()) nl = (int)_vlines.size() - 1;
      int nc = min(col, _vlines[nl].len);
      _cursor = _vlines[nl].start + nc;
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
  }

  void drawList() {
    const Theme& t = th();
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(top_left);
    CANVAS->drawString(String(DIR_NOTES) + "  (" + String(_notes.size()) + ")", 6, CONTENT_Y + 1);
    std::vector<String> names;
    for (auto& e : _notes) names.push_back(e.name + "  " + STO.fmtSize(e.size));
    if (names.empty()) names.push_back(L3("(aucune note - touche n)", "(no notes - press n)", "(nessuna nota - tasto n)"));
    _scroll = drawMenuList(4, CONTENT_Y + 13, scrW() - 8, 13, names, _sel, _scroll, t.primaryContainer, 14);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(bottom_left);
    drawFooterBar(tr(StrId::FTR_NOTES_LIST));
    CANVAS->setTextDatum(top_left);
  }

  void drawEdit() {
    const Theme& t = th();
    int boxX = 4, boxY = CONTENT_Y + 1, boxW = scrW() - 8, boxH = scrH() - CONTENT_Y - 15;
    cardOutlined(boxX, boxY, boxW, boxH, t.surfaceContainer, t.outlineVariant, Shape::CARD);

    // En-tete editeur
    String fname = _curFile.substring(String(DIR_NOTES).length() + 1);
    char fbuf[32];
    CANVAS->setFont(&fonts::Font2);
    truncateText(fname.c_str(), 120, fbuf, sizeof(fbuf));
    CANVAS->setTextColor(t.primary);
    CANVAS->setTextDatum(top_left);
    CANVAS->drawString(fbuf, boxX + 6, boxY + 2);
    bool savedRecently = (millis() - _lastSaveHint < 1600);
    CANVAS->setTextColor(savedRecently ? t.ok : t.sub);
    CANVAS->setTextDatum(top_right);
    CANVAS->drawString(savedRecently ? L3("Sauve !", "Saved!", "Salvato!") : "Ctrl+S", boxX + boxW - 6, boxY + 2);
    CANVAS->setTextDatum(top_left);
    CANVAS->drawFastHLine(boxX + 4, boxY + 13, boxW - 8, t.outlineVariant);

    // Lignes wrappees avec curseur mesure EXACTEMENT via textWidth()
    int textX = boxX + 6;
    int textW = boxW - 14;
    buildWrappedLines(textW);
    int curLine, curCol;
    cursorLineCol(curLine, curCol);

    const int lineH = 12;
    const int textTopY = boxY + 16;
    const int perPage = max(1, (boxH - 18) / lineH);
    if (curLine < _topLine) _topLine = curLine;
    if (curLine >= _topLine + perPage) _topLine = curLine - perPage + 1;
    if (_topLine < 0) _topLine = 0;

    CANVAS->setClipRect(boxX + 2, textTopY - 1, boxW - 4, perPage * lineH + 2);
    CANVAS->setFont(&fonts::Font2);
    bool blinkOn = ((millis() / 480) % 2) == 0;

    for (int i = 0; i < perPage && (_topLine + i) < (int)_vlines.size(); i++) {
      int li = _topLine + i;
      int yy = textTopY + i * lineH;
      String ls = _text.substring(_vlines[li].start, _vlines[li].start + _vlines[li].len);

      // Ligne active legerement soulignee
      if (li == curLine) {
        CANVAS->fillRoundRect(textX - 2, yy, textW + 4, lineH - 1, 2, t.surfaceContainerHigh);
      }
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(ls.c_str(), textX, yy + 1);

      if (li == curLine && blinkOn) {
        String before = _text.substring(_vlines[li].start, _vlines[li].start + curCol);
        int cx = textX + CANVAS->textWidth(before);
        CANVAS->fillRect(cx, yy + 1, 2, lineH - 3, t.primary);
      }
    }
    CANVAS->clearClipRect();

    if ((int)_vlines.size() > perPage) {
      drawScrollbar(boxX + boxW - 4, textTopY, perPage * lineH, (int)_vlines.size(), perPage, _topLine, t.primary);
    }

    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(bottom_left);
    drawFooterBar(tr(StrId::FTR_NOTES_EDIT));
    CANVAS->setTextDatum(top_left);
  }
};

AppBase* createNotesApp() { return new NotesApp(); }
