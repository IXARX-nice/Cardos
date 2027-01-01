#include "apps/apps.h"
#include "core/appregistry.h"
#include "core/capp.h"
#include "core/capp_fs.h"
#include "core/storage.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/audio.h"
#include "ui/submenu.h"
#include "config.h"
#include <ctype.h>
#include <stdio.h>
#include <vector>

// =============================================================================
// App Studio — Creation d'applications CardScript directement sur Cardputer ADV
// - Etape 1 : choix d'un modele (Compteur, Note, Esquive, Tableau bord, Vierge)
// - Etape 2 : editeur de code compact avec curseur exact textWidth() + scroll
// - Etape 3 : menu contextuel (m) -> Tester live, Installer, Exporter .capp
// =============================================================================

struct StudioTemplate {
  const char* name;
  const char* desc;
  const char* id;
  const char* glyph;
  uint32_t color;
  const char* code;
};

static const StudioTemplate TEMPLATES[5] = {
  {
    "Compteur", "Compteur + sauvegarde", "mon-compteur", "+", 0x34D399,
    "n = num(read(\"n.txt\"))\n"
    "function on_update()\n"
    "  if up() or ok() then\n"
    "    n = n + 1\n"
    "    click()\n"
    "    write(\"n.txt\", str(n))\n"
    "  end\n"
    "  if down() then\n"
    "    n = max(0, n - 1)\n"
    "    write(\"n.txt\", str(n))\n"
    "  end\n"
    "end\n"
    "function on_draw()\n"
    "  clear(\"bg\")\n"
    "  card(20, 34, 200, 68, \"surface\")\n"
    "  text(120, 50, str(n), \"primary\", \"center\", 3)\n"
    "  text(120, 110, \"UP/ENT +1  DOWN -1\", \"sub\", \"center\", 1)\n"
    "end\n"
  },
  {
    "Tableau bord", "Heure, batterie, date", "mon-bord", "TB", 0x60A5FA,
    "function on_draw()\n"
    "  clear(\"bg\")\n"
    "  card(10, 30, 105, 52, \"surface\")\n"
    "  text(62, 42, time_str(), \"primary\", \"center\", 2)\n"
    "  text(62, 65, date_str(), \"sub\", \"center\", 1)\n"
    "  card(125, 30, 105, 52, \"surface\")\n"
    "  b = battery()\n"
    "  text(177, 42, str(b) + \"%\", \"ok\", \"center\", 2)\n"
    "  bar(137, 68, 81, 6, b / 100, \"ok\")\n"
    "  text(120, 102, \"CardOS Studio Live\", \"sub\", \"center\", 1)\n"
    "end\n"
  },
  {
    "Esquive", "Mini-jeu arcade", "mini-esquive", "E", 0xFB7185,
    "px = 114\n"
    "ox = rand(16, 210)\n"
    "oy = 26\n"
    "sc = 0\n"
    "spd = 58\n"
    "dead = false\n"
    "function on_update()\n"
    "  if dead then\n"
    "    if ok() or space() then\n"
    "      dead = false\n"
    "      sc = 0\n"
    "      oy = 26\n"
    "      spd = 58\n"
    "      px = 114\n"
    "    end\n"
    "    return\n"
    "  end\n"
    "  if held(\"a\") or held(\",\") then\n"
    "    px = max(8, px - 120 * dt())\n"
    "  end\n"
    "  if held(\"d\") or held(\"/\") then\n"
    "    px = min(220, px + 120 * dt())\n"
    "  end\n"
    "  oy = oy + spd * dt()\n"
    "  if oy > 135 then\n"
    "    oy = 24\n"
    "    ox = rand(12, 212)\n"
    "    sc = sc + 1\n"
    "    spd = min(145, spd + 4)\n"
    "  end\n"
    "  if oy + 12 > 112 and ox + 12 > px and ox < px + 14 then\n"
    "    dead = true\n"
    "    err()\n"
    "  end\n"
    "end\n"
    "function on_draw()\n"
    "  clear(\"bg\")\n"
    "  fill_rect(px, 112, 14, 12, \"primary\")\n"
    "  fill_rect(ox, oy, 12, 12, \"danger\")\n"
    "  text(10, 26, \"Score: \" + str(sc), \"text\", \"left\", 1)\n"
    "  if dead then\n"
    "    text(120, 62, \"PERDU - ENT\", \"amber\", \"center\", 2)\n"
    "  end\n"
    "end\n"
  },
  {
    "Note rapide", "Bloc-notes persistant", "ma-note", "N", 0xFBBF24,
    "txt = read(\"note.txt\")\n"
    "function on_update()\n"
    "  c = chars()\n"
    "  if len(c) > 0 then\n"
    "    txt = txt + c\n"
    "    write(\"note.txt\", txt)\n"
    "  end\n"
    "  if del() and len(txt) > 0 then\n"
    "    txt = sub(txt, 0, len(txt) - 1)\n"
    "    write(\"note.txt\", txt)\n"
    "  end\n"
    "end\n"
    "function on_draw()\n"
    "  clear(\"bg\")\n"
    "  card(8, 28, 224, 92, \"surface\")\n"
    "  text(16, 38, txt, \"text\", \"left\", 1)\n"
    "  text(120, 122, \"Ecrivez librement\", \"sub\", \"center\", 1)\n"
    "end\n"
  },
  {
    "Vierge", "Partir de zero", "mon-app", "*", 0xCBD5E1,
    "function on_start()\n"
    "  toast(\"Pret !\")\n"
    "end\n"
    "function on_update()\n"
    "end\n"
    "function on_draw()\n"
    "  clear(\"bg\")\n"
    "  text(120, 62, \"Bonjour CardOS\", \"primary\", \"center\", 2)\n"
    "end\n"
  }
};

static String slugifyId(const String& name) {
  String out;
  for (size_t i = 0; i < name.length() && out.length() < 28; i++) {
    char c = (char)tolower((unsigned char)name[i]);
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
    else if (c == ' ' || c == '-' || c == '_') {
      if (out.length() > 0 && out[out.length() - 1] != '-') out += '-';
    }
  }
  while (out.length() > 0 && out[out.length() - 1] == '-') out.remove(out.length() - 1);
  if (out.length() == 0) out = "mon-app";
  return out;
}

class AppStudioApp : public AppBase {
public:
  const char* title() const override { return "Studio"; }
  bool wantsEsc() const override { return _mode == 0; }
  bool wantsTextInput() const override { return _mode == 1 && !_actionsOpen && !_prompt.active; }

  void onEnter() override {
    _mode = 0;
    _tplSel = 0;
    _actionsOpen = false;
    _runner = nullptr;
    _menu.setEmbedded(false);
    _actItems[0] = {L3("Tester", "Run", "Esegui"), L3("Execute en direct", "Run live", "Esegui live"), "ENT", nullptr, 0, false, 0.f, th().ok};
    _actItems[1] = {L3("Installer", "Install", "Installa"), L3("Sauve dans /app/", "Save to /app/", "Salva in /app/"), nullptr, "SD", 0, false, 0.f, th().primary};
    _actItems[2] = {L3("Exporter", "Export", "Esporta"), L3("Paquet .capp download", ".capp to download", ".capp in download"), nullptr, ".capp", 0, false, 0.f, th().amber};
    _actItems[3] = {L3("Nouveau", "New", "Nuova"), L3("Choisir un modele", "Pick a template", "Scegli modello"), nullptr, nullptr, 0, false, 0.f, th().sub};
    _menu.configure("Studio", L3("Actions", "Actions", "Azioni"), _actItems, 4);
  }

  void onExit() override {
    closeRunner();
  }

  void onUpdate(const InputState& in) override {
    // Execution live sandbox
    if (_mode == 2 && _runner) {
      if (in.pEsc) {
        closeRunner();
        _mode = 1;
        AudioFX::back();
      } else {
        _runner->onUpdate(in);
        if (_runner && _runner->finished) {
          closeRunner();
          _mode = 1;
        }
      }
      return;
    }

    // Prompt nom app
    if (_prompt.active) {
      bool done = _prompt.update(in);
      drawPicker();
      if (done) {
        if (!_prompt.cancelled && _prompt.value.length() > 0) {
          _appName = _prompt.value;
          _appId = slugifyId(_appName);
          loadTemplate(_tplSel);
          _mode = 1;
          AudioFX::ok();
        }
      } else {
        _prompt.draw();
      }
      return;
    }

    // Etape 0 : choix modele
    if (_mode == 0) {
      if (in.pDown) { _tplSel = (_tplSel + 1) % 5; AudioFX::navTick(); }
      if (in.pUp)   { _tplSel = (_tplSel - 1 + 5) % 5; AudioFX::navTick(); }
      if (in.pEnter || in.pSpace) {
        _prompt.open(L3("Nom de l'application", "App name", "Nome dell'app"), tplName(_tplSel), false, 22);
      }
      drawPicker();
      return;
    }

    // Menu actions (overlay)
    if (_actionsOpen) {
      SubMenuResult r = _menu.update(in);
      if (r.event == SubMenuEvent::Closed) {
        _actionsOpen = false;
      } else if (r.event == SubMenuEvent::ItemActivated) {
        _actionsOpen = false;
        runStudioAction(r.itemIdx);
      }
      drawEditor();
      _menu.draw();
      return;
    }

    // Etape 1 : editeur CardScript
    if (in.pEsc || (in.ctrl && in.pressed('m'))) {
      _actionsOpen = true;
      _menu.open(0);
      AudioFX::paneSwitch();
      drawEditor();
      _menu.draw();
      return;
    }
    if (in.ctrl && in.pressed('s')) {
      saveAndInstall(false);
    } else if (in.ctrl && in.pressed('r')) {
      launchLiveTest();
      return;
    } else {
      handleEditorInput(in);
    }
    drawEditor();
  }

private:
  int _mode = 0; // 0=picker, 1=editor, 2=live test
  int _tplSel = 0;
  bool _actionsOpen = false;
  TextPrompt _prompt;
  SubMenu _menu;
  SubMenuItem _actItems[4];
  AppBase* _runner = nullptr;

  String _appName = "Mon App";
  String _appId = "mon-app";
  std::vector<String> _lines;
  int _curLine = 0;
  int _curCol = 0;
  int _scrollLine = 0;
  int _scrollX = 0;

  void closeRunner() {
    if (_runner) {
      _runner->onExit();
      delete _runner;
      _runner = nullptr;
    }
  }

  void loadTemplate(int idx) {
    _lines.clear();
    String raw = TEMPLATES[idx].code;
    int start = 0;
    while (start < (int)raw.length()) {
      int nl = raw.indexOf('\n', start);
      if (nl < 0) nl = (int)raw.length();
      _lines.push_back(raw.substring(start, nl));
      start = nl + 1;
    }
    if (_lines.empty()) _lines.push_back("");
    _curLine = 0;
    _curCol = 0;
    _scrollLine = 0;
    _scrollX = 0;
  }

  String joinedSource() const {
    String out;
    for (size_t i = 0; i < _lines.size(); i++) {
      out += _lines[i];
      out += '\n';
    }
    return out;
  }

  void launchLiveTest() {
    closeRunner();
    _runner = createScriptAppFromSource(_appName, joinedSource());
    if (_runner) {
      _runner->onEnter();
      _mode = 2;
      AudioFX::ok();
    }
  }

  bool saveAndInstall(bool exportZip) {
    fs::FS* fs = STO.defaultFs();
    if (!fs) { toast(L3("Stockage indisponible", "Storage unavailable", "Archivio non disp."), 1600); AudioFX::err(); return false; }
    CardApp::AppManifest m;
    CardApp::initManifest(m);
    m.id = _appId.c_str();
    m.name = _appName.c_str();
    m.glyph = TEMPLATES[_tplSel].glyph;
    m.color = TEMPLATES[_tplSel].color;
    m.version = "1.0.0";
    m.author = "Studio";
    m.category = (_tplSel == 2) ? "jeu" : "outil";
    m.type = "script";
    m.entry = "main.card";
    m.summary = "Cree avec App Studio";
    m.apiVersion = CARDOS_API_VERSION;
    m.permissions = CardApp::PERM_STORAGE | CardApp::PERM_AUDIO;

    String appDir = String(DIR_APPS) + "/" + _appId;
    STO.ensureParentDirs(fs, appDir + "/manifest.json");
    fs->mkdir(appDir.c_str());
    fs->mkdir((appDir + "/data").c_str());
    std::string mj = CardApp::serializeManifestJson(m);
    bool ok1 = STO.writeFile(fs, appDir + "/manifest.json", String(mj.c_str()));
    bool ok2 = STO.writeFile(fs, appDir + "/main.card", joinedSource());
    if (!ok1 || !ok2) {
      toast(L3("Ecriture echouee", "Write failed", "Scrittura fallita"), 1600);
      AudioFX::err();
      return false;
    }
    REGISTRY.reload();
    if (exportZip) {
      String outPath, err;
      if (CappFS::exportApp(fs, _appId, outPath, err)) {
        toast(L3("Exporte dans download/", "Exported to download/", "Esportata in download/"), 1800);
        AudioFX::notify();
        return true;
      } else {
        toast(err, 1800);
        AudioFX::err();
        return false;
      }
    }
    toast(L3("Installee dans launcher !", "Installed to launcher!", "Installata nel launcher!"), 1600);
    AudioFX::notify();
    return true;
  }

  void runStudioAction(int idx) {
    switch (idx) {
      case 0: launchLiveTest(); break;
      case 1: saveAndInstall(false); break;
      case 2: saveAndInstall(true); break;
      case 3: _mode = 0; break;
      default: break;
    }
  }

  void clampCursor() {
    if (_lines.empty()) _lines.push_back("");
    if (_curLine < 0) _curLine = 0;
    if (_curLine >= (int)_lines.size()) _curLine = (int)_lines.size() - 1;
    int len = (int)_lines[(size_t)_curLine].length();
    if (_curCol < 0) _curCol = 0;
    if (_curCol > len) _curCol = len;
  }

  void handleEditorInput(const InputState& in) {
    if (in.pUp)   { _curLine--; clampCursor(); }
    if (in.pDown) { _curLine++; clampCursor(); }
    if (in.pLeft) {
      if (_curCol > 0) _curCol--;
      else if (_curLine > 0) { _curLine--; _curCol = (int)_lines[(size_t)_curLine].length(); }
    }
    if (in.pRight) {
      int len = (int)_lines[(size_t)_curLine].length();
      if (_curCol < len) _curCol++;
      else if (_curLine + 1 < (int)_lines.size()) { _curLine++; _curCol = 0; }
    }
    if (in.pEnter) {
      String cur = _lines[(size_t)_curLine];
      String right = cur.substring((size_t)_curCol);
      _lines[(size_t)_curLine] = cur.substring(0, (size_t)_curCol);
      _lines.insert(_lines.begin() + _curLine + 1, right);
      _curLine++;
      _curCol = 0;
    }
    if (in.pBackspace) {
      if (_curCol > 0) {
        _lines[(size_t)_curLine].remove((size_t)_curCol - 1, 1);
        _curCol--;
      } else if (_curLine > 0) {
        int prevLen = (int)_lines[(size_t)_curLine - 1].length();
        _lines[(size_t)_curLine - 1] += _lines[(size_t)_curLine];
        _lines.erase(_lines.begin() + _curLine);
        _curLine--;
        _curCol = prevLen;
      }
    }
    if (in.chars.length() > 0 && !in.ctrl && !in.alt) {
      for (size_t i = 0; i < in.chars.length(); i++) {
        char c = in.chars[i];
        if (c >= 32 && c < 127) {
          String& ln = _lines[(size_t)_curLine];
          ln = ln.substring(0, (size_t)_curCol) + c + ln.substring((size_t)_curCol);
          _curCol++;
        }
      }
    }
    clampCursor();
  }

  static const char* tplName(int i) {
    switch (i) {
      case 0: return L3("Compteur", "Counter", "Contatore");
      case 1: return L3("Tableau bord", "Dashboard", "Dashboard");
      case 2: return L3("Esquive", "Dodge", "Schiva");
      case 3: return L3("Note rapide", "Quick note", "Nota rapida");
      default: return L3("Vierge", "Blank", "Vuota");
    }
  }
  static const char* tplDesc(int i) {
    switch (i) {
      case 0: return L3("Compteur + sauvegarde", "Counter + save", "Contatore + salva");
      case 1: return L3("Heure, batterie, date", "Time, battery, date", "Ora, batteria, data");
      case 2: return L3("Mini-jeu arcade", "Arcade mini-game", "Mini-gioco arcade");
      case 3: return L3("Bloc-notes persistant", "Persistent notepad", "Blocco note salvato");
      default: return L3("Partir de zero", "Start from scratch", "Parti da zero");
    }
  }

  void drawPicker() {
    const Theme& t = th();
    clearBg();
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->drawString(L3("Choisir un modele d'app", "Choose an app template", "Scegli un modello app"), 8, CONTENT_Y + 2);
    int y0 = CONTENT_Y + 18;
    for (int i = 0; i < 5; i++) {
      int y = y0 + i * 18;
      bool sel = (i == _tplSel);
      if (sel) {
        CANVAS->fillRoundRect(6, y, scrW() - 12, 16, Shape::INNER, t.surfaceContainerHigh);
        CANVAS->drawRoundRect(6, y, scrW() - 12, 16, Shape::INNER, TEMPLATES[i].color);
      }
      CANVAS->fillRoundRect(10, y + 3, 10, 10, 3, TEMPLATES[i].color);
      CANVAS->setTextColor(sel ? t.onPrimaryContainer : t.text);
      CANVAS->drawString(tplName(i), 25, y + 1);
      CANVAS->setTextDatum(top_right);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(tplDesc(i), scrW() - 10, y + 1);
      CANVAS->setTextDatum(top_left);
    }
    CANVAS->setTextColor(t.sub);
    drawFooterBar(tr(StrId::FTR_STUDIO_LIST));
  }

  void drawEditor() {
    const Theme& t = th();
    clearBg();
    CANVAS->setFont(&fonts::Font2);
    const int lineH = 12;
    const int gutterW = 20;
    const int y0 = CONTENT_Y + 1;
    const int edH = scrH() - y0 - 13;
    int vis = edH / lineH;
    if (vis < 1) vis = 1;
    if (_curLine < _scrollLine) _scrollLine = _curLine;
    if (_curLine >= _scrollLine + vis) _scrollLine = _curLine - vis + 1;

    // Curseur exact via textWidth()
    String prefix = _lines[(size_t)_curLine].substring(0, (size_t)_curCol);
    int caretPx = CANVAS->textWidth(prefix.c_str());
    int areaW = scrW() - gutterW - 8;
    if (caretPx - _scrollX > areaW - 6) _scrollX = caretPx - areaW + 10;
    if (caretPx - _scrollX < 0) _scrollX = caretPx;

    CANVAS->fillRect(0, y0, gutterW, edH, t.surfaceContainerLow);
    CANVAS->setClipRect(gutterW, y0, scrW() - gutterW, edH);
    for (int i = 0; i < vis; i++) {
      int li = _scrollLine + i;
      if (li >= (int)_lines.size()) break;
      int y = y0 + i * lineH;
      if (li == _curLine) {
        CANVAS->fillRect(gutterW, y, scrW() - gutterW, lineH, t.surfaceContainer);
      }
      CANVAS->setTextColor(li == _curLine ? t.primary : t.text);
      CANVAS->drawString(_lines[(size_t)li].c_str(), gutterW + 3 - _scrollX, y);
      if (li == _curLine && ((millis() / 420) % 2 == 0)) {
        int cx = gutterW + 3 + caretPx - _scrollX;
        CANVAS->fillRect(cx, y + 1, 2, lineH - 2, t.primary);
      }
    }
    CANVAS->clearClipRect();
    // Numeros de ligne
    for (int i = 0; i < vis; i++) {
      int li = _scrollLine + i;
      if (li >= (int)_lines.size()) break;
      char nb[8];
      snprintf(nb, sizeof(nb), "%2d", li + 1);
      CANVAS->setTextColor(li == _curLine ? t.primary : t.sub);
      CANVAS->drawString(nb, 2, y0 + i * lineH);
    }
    CANVAS->setTextColor(t.sub);
    drawFooterBar(tr(StrId::FTR_STUDIO_EDIT));
  }
};

AppBase* createAppStudioApp() { return new AppStudioApp(); }
