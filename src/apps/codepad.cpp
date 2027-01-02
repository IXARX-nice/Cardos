#include "apps/apps.h"
#include "config.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/storage.h"
#include "core/audio.h"
#include <SD.h>
#include <stdio.h>

class CodePadApp : public AppBase {
public:
  const char* title() const override { return "CodePad"; }
  bool wantsEsc() const override { return !_prompt.active && _runningScript == nullptr; }
  bool wantsTextInput() const override { return _runningScript == nullptr; }

  void onEnter() override {
    _tab = 0;
    for (int i = 0; i < 3; i++) { _scroll[i] = 0; _dirty[i] = false; }
    _names[0] = "script.card";
    _names[1] = "notes.md";
    _names[2] = "scratch.card";
    _bufs[0] = "# CardScript\ncls(0x101824)\ntext(10,20,\"Cyberdeck v2.1\",0x4DA3FF)\n";
    _bufs[1] = "# Cyberdeck Log\n- Status: OK\n";
    _bufs[2] = "";
    loadIfExists(0);
    loadIfExists(1);
    draw();
  }

  void onUpdate(const InputState& in) override {
    if (_runningScript) {
      _runningScript->onUpdate(in);
      if (_runningScript->finished) {
        _runningScript->onExit();
        delete _runningScript;
        _runningScript = nullptr;
        draw();
      }
      return;
    }
    if (_prompt.active) {
      if (_prompt.update(in)) {
        if (!_prompt.cancelled && _prompt.value.length() > 0) {
          _findQ = _prompt.value;
          int pos = _bufs[_tab].indexOf(_findQ);
          if (pos >= 0) {
            int line = 0;
            for (int i = 0; i < pos; i++) if (_bufs[_tab][i] == '\n') line++;
            _scroll[_tab] = line;
            toast(String(L3("Ligne ", "Line ", "Riga ")) + String(line + 1), 1200);
          } else toast(L3("Introuvable", "Not found", "Non trovato"), 1200);
        }
      }
      draw();
      return;
    }

    if (in.pTab) { _tab = (_tab + 1) % 3; AudioFX::tabSwitch(); }
    if (in.pShiftTab) { _tab = (_tab + 2) % 3; AudioFX::tabSwitch(); }
    if (in.ctrl && in.pressed('r')) {
      _runningScript = createScriptAppFromSource(_names[_tab], _bufs[_tab]);
      if (_runningScript) _runningScript->onEnter();
      return;
    }
    if (in.ctrl && in.pressed('s')) { saveTab(_tab); return; }
    if (in.ctrl && in.pressed('f')) {
      _prompt.open(L3("Rechercher", "Find", "Cerca"), _findQ, false, 24);
      return;
    }
    if (in.pUp && _scroll[_tab] > 0) _scroll[_tab]--;
    if (in.pDown) _scroll[_tab]++;

    if (in.pEnter) { _bufs[_tab] += "\n"; _dirty[_tab] = true; }
    else if (in.pBackspace && _bufs[_tab].length() > 0) { _bufs[_tab].remove(_bufs[_tab].length() - 1); _dirty[_tab] = true; }
    else {
      for (size_t i = 0; i < in.chars.length(); i++) {
        char c = in.chars[i];
        if (c >= 32 && c < 127 && _bufs[_tab].length() < 4096) { _bufs[_tab] += c; _dirty[_tab] = true; }
      }
    }
    draw();
  }

  void onExit() override {
    if (_runningScript) { _runningScript->onExit(); delete _runningScript; _runningScript = nullptr; }
  }

private:
  int _tab = 0;
  TextPrompt _prompt;
  String _names[3], _bufs[3];
  int _scroll[3];
  bool _dirty[3];
  String _findQ;
  AppBase* _runningScript = nullptr;

  void loadIfExists(int idx) {
    if (!STO.sdOk) return;
    String t = STO.readFile(&SD, String(DIR_NOTES) + "/" + _names[idx], 4096);
    if (t.length() > 0) _bufs[idx] = t;
  }

  void saveTab(int idx) {
    if (!STO.sdOk) { toast(L3("SD absente", "SD missing", "SD assente"), 1400); return; }
    if (STO.writeFile(&SD, String(DIR_NOTES) + "/" + _names[idx], _bufs[idx])) {
      _dirty[idx] = false;
      toast(L3("Sauvegarde ", "Saved ", "Salvato ") + _names[idx], 1300);
      AudioFX::ok();
    }
  }

  void draw() {
    const Theme& t = th();
    clearBg();
    const char* tlbl[3] = {
      _dirty[0] ? "scr*" : "scr.c",
      _dirty[1] ? "md*" : "note.md",
      _dirty[2] ? "tmp*" : "tmp.c"
    };
    drawTabBar(tlbl, 3, _tab);
    int y = CONTENT_Y + 19;
    CANVAS->setFont(&fonts::Font0);
    const String& b = _bufs[_tab];
    int curLine = 0, p = 0, drawn = 0;
    while (p <= (int)b.length() && drawn < 7) {
      int nl = b.indexOf('\n', p);
      String ln = (nl < 0) ? b.substring(p) : b.substring(p, nl);
      if (curLine >= _scroll[_tab]) {
        uint32_t col = t.text;
        if (ln.startsWith("#")) col = t.primary;
        else if (ln.startsWith("if ") || ln.startsWith("for ") || ln.startsWith("fn ") || ln.startsWith("let ")) col = t.amber;
        else if (ln.startsWith("//") || ln.startsWith("- ")) col = t.ok;
        CANVAS->setTextColor(t.sub);
        char lno[6];
        snprintf(lno, sizeof(lno), "%2d ", curLine + 1);
        CANVAS->drawString(lno, 3, y + drawn * 10);
        CANVAS->setTextColor(col);
        CANVAS->drawString(ln.substring(0, 34), 20, y + drawn * 10);
        drawn++;
      }
      if (nl < 0) break;
      p = nl + 1;
      curLine++;
    }
    drawFooterBar("Ctrl+S:Save Ctrl+R:Run Ctrl+F:Find");
    if (_prompt.active) _prompt.draw();
  }
};

AppBase* createCodePadApp() { return new CodePadApp(); }
