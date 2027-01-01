#include "apps/apps.h"
#include "core/ui.h"
#include "core/storage.h"
#include "core/audio.h"
#include "core/system.h"
#include <Preferences.h>
#include <vector>
#include "core/i18n.h"

static uint32_t hashStr(const String& s) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < s.length(); i++) { h ^= (uint8_t)s[i]; h *= 16777619u; }
  return h;
}

// E-Book reader : pagination par lignes, memorisation de la page (NVS),
// 3 tailles de police, mode nuit inverse.
class EbookApp : public AppBase {
public:
  const char* title() const override { return "E-Book"; }
  bool wantsEsc() const override { return _mode == Mode::List; }

  void onEnter() override {
    _fs = STO.sdOk ? STO.fsByIndex(0) : STO.fsByIndex(1);
    reload();
    _font = SYS.s.ebookFont;
    if (_font < 0) _font = 0;
    if (_font > 2) _font = 2;
  }
  void onExit() override {
    if (_mode == Mode::Read) saveProgress();
    SYS.s.ebookFont = (int8_t)_font;
    SYS.save();
  }

  void onUpdate(const InputState& in) override {
    if (_mode == Mode::List) updateList(in);
    else updateRead(in);
    if (_mode == Mode::List) drawList();
    else drawRead();
  }

private:
  enum class Mode { List, Read };
  Mode _mode = Mode::List;
  fs::FS* _fs = nullptr;
  std::vector<FSEntry> _books;
  int _sel = 0, _scroll = 0;
  // lecture
  String _path;
  std::vector<String> _lines;
  int _page = 0;
  int _font = 1;
  bool _night = false;
  int _lineH = 12, _cols = 28;

  void reload() {
    _books.clear();
    for (const char* dir : {DIR_EBOOKS, DIR_NOTES}) {
      auto all = STO.list(_fs, dir);
      for (auto& e : all)
        if (!e.isDir && (STO.hasExt(e.name, ".txt") || STO.hasExt(e.name, ".md")))
          _books.push_back(e);
    }
    if (_books.empty() || _sel >= (int)_books.size()) _sel = 0;
    if (_sel < 0) _sel = 0;
    _scroll = 0;
  }

  String bookPath(const FSEntry& e) {
    // Cherche d'abord dans /ebooks puis /notes
    String p1 = String(DIR_EBOOKS) + "/" + e.name;
    if (_fs->exists(p1.c_str())) return p1;
    return String(DIR_NOTES) + "/" + e.name;
  }

  void applyFont() {
    switch (_font) {
      case 0: _lineH = 10; _cols = 29; break;
      case 1: _lineH = 13; _cols = 28; break;
      default: _lineH = 18; _cols = 14; break;
    }
  }

  void wrapText(const String& text) {
    _lines.clear();
    String cur;
    bool needFlush = false;
    for (size_t i = 0; i <= text.length(); i++) {
      char c = (i < text.length()) ? text[i] : '\n';
      if (c == '\r') continue;
      if (c == '\n') {
        _lines.push_back(cur);
        cur = "";
        needFlush = false;
      } else {
        cur += c;
        needFlush = true;
        if ((int)cur.length() >= _cols) { _lines.push_back(cur); cur = ""; needFlush = false; }
      }
    }
    if (needFlush || cur.length()) _lines.push_back(cur);
    if (_lines.empty()) _lines.push_back("");
  }

  int linesPerPage() {
    int area = scrH() - CONTENT_Y - 26;
    int n = area / _lineH;
    return n < 3 ? 3 : n;
  }
  int pageCount() {
    int lpp = linesPerPage();
    return max(1, ((int)_lines.size() + lpp - 1) / lpp);
  }

  String prefKey() {
    char buf[16];
    snprintf(buf, sizeof(buf), "bk%08x", hashStr(_path) & 0xFFFFFFF);
    return buf;
  }
  void saveProgress() {
    Preferences p;
    if (!p.begin("cardos", false)) return;
    p.putInt(prefKey().c_str(), _page);
    p.end();
  }
  int loadProgress() {
    Preferences p;
    int v = 0;
    if (p.begin("cardos", true)) {
      v = p.getInt(prefKey().c_str(), 0);
      p.end();
    }
    return v;
  }

  void openBook(const FSEntry& e) {
    _path = bookPath(e);
    applyFont();
    String text = STO.readFile(_fs, _path, 131072);
    wrapText(text);
    _page = loadProgress();
    if (_page >= pageCount()) _page = 0;
    _mode = Mode::Read;
    AudioFX::click();
    toast(_path);
  }

  void updateList(const InputState& in) {
    int n = (int)_books.size();
    if (in.pDown && _sel < n - 1) { _sel++; AudioFX::click(); }
    if (in.pUp && _sel > 0) { _sel--; AudioFX::click(); }
    if (in.pEnter && n > 0) openBook(_books[_sel]);
  }

  void updateRead(const InputState& in) {
    int pc = pageCount();
    if (in.pRight || in.pDown || in.pSpace) {
      if (_page < pc - 1) { _page++; AudioFX::click(); }
    }
    if (in.pLeft || in.pUp) {
      if (_page > 0) { _page--; AudioFX::click(); }
    }
    if (in.pressed('f')) {
      _font = (_font + 1) % 3;
      applyFont();
      // Re-wrap en conservant la progression approximative
      String text = STO.readFile(_fs, _path, 131072);
      int oldPage = _page;
      wrapText(text);
      int npc = pageCount();
      _page = min(oldPage, npc - 1);
      toast(String(L3("Police: ", "Font: ", "Carat: ")) + (_font == 0 ? L3("Petite", "Small", "Piccolo") : _font == 1 ? L3("Moyenne", "Medium", "Medio") : L3("Grande", "Large", "Grande")));
    }
    if (in.pressed('n')) { _night = !_night; AudioFX::click(); }
    if (in.pEsc) {
      saveProgress();
      _mode = Mode::List;
      AudioFX::back();
    }
  }

  void drawList() {
    std::vector<String> labels;
    for (auto& e : _books) labels.push_back(e.name + "  " + STO.fmtSize(e.size));
    if (labels.empty()) labels.push_back(L3("(aucun livre - /cardos/ebooks)", "(no books - /cardos/ebooks)", "(nessun libro - /cardos/ebooks)"));
    _scroll = drawMenuList(4, CONTENT_Y + 4, scrW() - 8, 13, labels, _sel, _scroll, th().primaryContainer, 14);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(th().sub);
    CANVAS->setTextDatum(bottom_left);
    drawFooterBar(L3("Livres .txt/.md dans /cardos/ebooks", "Books .txt/.md in /cardos/ebooks", "Libri .txt/.md in /cardos/ebooks"));
    CANVAS->setTextDatum(top_left);
  }

  void drawRead() {
    const Theme& t = th();
    uint32_t bg = _night ? 0x0A0A0A : t.text;
    uint32_t fg = _night ? t.text : 0x14181C;
    CANVAS->fillRoundRect(4, CONTENT_Y, scrW() - 8, scrH() - CONTENT_Y - 4, 10, bg);
    if (_font == 0) CANVAS->setFont(&fonts::Font2);
    else if (_font == 1) CANVAS->setFont(&fonts::FreeSans9pt7b);
    else CANVAS->setFont(&fonts::Font4);
    CANVAS->setTextColor(fg);
    CANVAS->setTextDatum(top_left);
    int lpp = linesPerPage();
    int start = _page * lpp;
    int y = CONTENT_Y + 5;
    for (int i = start; i < min((int)_lines.size(), start + lpp); i++) {
      CANVAS->drawString(_lines[i], 9, y);
      y += _lineH;
    }
    CANVAS->setTextDatum(top_left);
    // Barre de progression + page
    int pc = pageCount();
    float fr = pc > 1 ? (float)_page / (pc - 1) : 1.f;
    progressBar(10, scrH() - 14, scrW() - 70, 5, fr, t.accent);
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(bottom_right);
    char buf[24];
    snprintf(buf, sizeof(buf), L3("%d/%d  f=police n=nuit", "%d/%d  f=font n=night", "%d/%d  f=font n=notte"), _page + 1, pc);
    CANVAS->drawString(buf, scrW() - 8, scrH() - 9);
    CANVAS->setTextDatum(top_left);
  }
};

AppBase* createEbookApp() { return new EbookApp(); }
