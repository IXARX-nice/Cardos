#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/storage.h"
#include "core/audio.h"
#include "core/system.h"
#include "core/wavplayer.h"
#include "ui/submenu.h"
#include <SD.h>
#include <vector>
#include <stdio.h>

class FilesApp : public AppBase {
public:
  const char* title() const override { return L3("Fichiers", "Files", "File"); }
  bool wantsEsc() const override {
    return _mode == Mode::Browse && _path == "/" && !_prompt.active && !_ctxMenu.active();
  }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    _fs = STO.defaultFs();
    _path = "/";
    _sel = 0;
    _scroll = 0;
    _mode = Mode::Browse;
    _confirmDelete = false;
    _ctxMenu.configure(L3("Fichiers", "Files", "File"), L3("Actions", "Actions", "Azioni"), _ctxItems, 0, _ctxActions, CTX_ACT_COUNT);
    reload();
  }

  void onExit() override {
    stopAudio();
    _text = "";
    _propsText = "";
    _entries.clear();
  }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      bool done = _prompt.update(in);
      draw(); // dessine la vue dessous avant le prompt !
      if (done) {
        if (!_prompt.cancelled) applyPrompt();
      } else {
        _prompt.draw();
      }
      return;
    }

    if (_ctxMenu.isOpen()) {
      SubMenuResult r = _ctxMenu.update(in);
      draw();
      _ctxMenu.draw();
      if (r.event == SubMenuEvent::ActionActivated || r.event == SubMenuEvent::ItemActivated) {
        int act = (r.event == SubMenuEvent::ActionActivated) ? r.actionIdx : r.itemIdx;
        _ctxMenu.close();
        runContextAction(act);
      }
      return;
    }

    switch (_mode) {
      case Mode::Browse: updateBrowse(in); break;
      case Mode::Text: updateText(in); break;
      case Mode::Image: updateImage(in); break;
      case Mode::Wav: updateWav(in); break;
      case Mode::Props:
        if (in.pEsc || in.pEnter) {
          _mode = Mode::Browse;
          AudioFX::back();
        }
        break;
    }
    draw();
  }

private:
  enum class Mode { Browse, Text, Image, Wav, Props };
  enum class PromptKind { None, NewFile, NewFolder, Rename };
  Mode _mode = Mode::Browse;
  fs::FS* _fs = nullptr;
  String _path = "/";
  std::vector<FSEntry> _entries;
  int _sel = 0, _scroll = 0;
  TextPrompt _prompt;
  PromptKind _promptKind = PromptKind::None;
  String _clipPath, _clipName;
  bool _clipCut = false;
  bool _confirmDelete = false;
  String _text, _viewPath;
  int _textTop = 0;
  WavStreamer _wav;
  String _propsText;

  // Sous-menu contextuel split-pane reutilisable (touche m / Opt)
  SubMenu _ctxMenu;
  static constexpr int CTX_ACT_COUNT = 11;
  SubMenuItem _ctxItems[1] = {{"", "", nullptr, nullptr, 3, false, 0.f, 0}};
  SubMenuItem _ctxActions[CTX_ACT_COUNT];
  char _ctxTitleBuf[40] = "Actions";

  void openContextMenu() {
    _ctxActions[0]  = {L3("Ouvrir", "Open", "Apri"), L3("Ouvrir element", "Open item", "Apri elemento"), "ENT", nullptr, 0, false, 0.f, 0};
    _ctxActions[1]  = {L3("Nouv. fichier", "New file", "Nuovo file"), L3("Creer un .txt", "Create a .txt", "Crea un .txt"), "n", nullptr, 0, false, 0.f, 0};
    _ctxActions[2]  = {L3("Nouv. dossier", "New folder", "Nuova cart."), L3("Creer un dossier", "Create a folder", "Crea cartella"), "^F", nullptr, 0, false, 0.f, 0};
    _ctxActions[3]  = {L3("Renommer", "Rename", "Rinomina"), L3("Renommer", "Rename item", "Rinomina"), "r", nullptr, 0, false, 0.f, 0};
    _ctxActions[4]  = {L3("Copier", "Copy", "Copia"), L3("Vers presse-papiers", "To clipboard", "Negli appunti"), "c", nullptr, 0, false, 0.f, 0};
    _ctxActions[5]  = {L3("Couper", "Cut", "Taglia"), L3("Deplacer au collage", "Move on paste", "Sposta incolla"), "x", nullptr, 0, false, 0.f, 0};
    _ctxActions[6]  = {L3("Coller", "Paste", "Incolla"), L3("Coller ici", "Paste here", "Incolla qui"), "v", nullptr, 0, false, 0.f, 0};
    _ctxActions[7]  = {L3("Proprietes", "Properties", "Proprieta"), L3("Details du fichier", "File details", "Dettagli file"), "p", nullptr, 0, false, 0.f, 0};
    _ctxActions[8]  = {L3("Supprimer", "Delete", "Elimina"), L3("Supprimer element", "Delete item", "Elimina elem."), "DEL", nullptr, 0, false, 0.f, 0xFF7B72};
    _ctxActions[9]  = {L3("Fond d'ecran", "Wallpaper", "Sfondo"), L3("Appliquer ce .bmp", "Apply this .bmp", "Applica .bmp"), "f", nullptr, 0, false, 0.f, 0x5CE0A8};
    _ctxActions[10] = {L3("Retirer fond", "Clear wall.", "Togli sfondo"), L3("Revenir au theme", "Back to theme", "Torna al tema"), nullptr, nullptr, 0, false, 0.f, 0};
    if (_entries.empty()) {
      _ctxItems[0] = {L3("(dossier vide)", "(empty folder)", "(cartella vuota)"), L3("Utilisez Nouv. fichier", "Use New file", "Usa Nuovo file"), nullptr, STO.fsName(_fs), 3, false, 0.f, 0};
      snprintf(_ctxTitleBuf, sizeof(_ctxTitleBuf), "%s", L3("Dossier", "Folder", "Cartella"));
    } else {
      const FSEntry& e = _entries[_sel];
      strncpy(_ctxTitleBuf, e.name.c_str(), sizeof(_ctxTitleBuf) - 1);
      _ctxTitleBuf[sizeof(_ctxTitleBuf) - 1] = '\0';
      _ctxItems[0] = {e.isDir ? L3("Dossier", "Folder", "Cartella") : L3("Fichier", "File", "File"),
                      _clipPath.length() ? L3("Presse-papiers pret", "Clipboard ready", "Appunti pronti") : L3("Choisir une action", "Pick an action", "Scegli azione"),
                      "m", STO.fsName(_fs), 3, false, 0.f, 0};
    }
    _ctxMenu.configure(L3("Fichiers", "Files", "File"), _ctxTitleBuf, _ctxItems, 1, _ctxActions, CTX_ACT_COUNT);
    _ctxMenu.setSplitWidth(96);
    _ctxMenu.open(0);
    _ctxMenu.setPane(1); // focus immediat sur le volet d'actions
  }

  void runContextAction(int act) {
    int n = (int)_entries.size();
    switch (act) {
      case 0: if (n > 0) openSelected(); break;
      case 1: _promptKind = PromptKind::NewFile; _prompt.open(L3("Nouveau fichier (.txt)", "New file (.txt)", "Nuovo file (.txt)"), ""); break;
      case 2: _promptKind = PromptKind::NewFolder; _prompt.open(L3("Nouveau dossier", "New folder", "Nuova cartella"), ""); break;
      case 3: if (n > 0) { _promptKind = PromptKind::Rename; _prompt.open(L3("Renommer", "Rename", "Rinomina"), _entries[_sel].name); } break;
      case 4:
        if (n > 0) {
          _clipPath = curPath(); _clipName = _entries[_sel].name; _clipCut = false;
          toast(String(L3("Copie: ", "Copied: ", "Copiato: ")) + _clipName);
        }
        break;
      case 5:
        if (n > 0) {
          _clipPath = curPath(); _clipName = _entries[_sel].name; _clipCut = true;
          toast(String(L3("Coupe: ", "Cut: ", "Tagliato: ")) + _clipName);
        }
        break;
      case 6: pasteClipboard(); break;
      case 7: if (n > 0) showProps(_entries[_sel], curPath()); break;
      case 8:
        if (n > 0) {
          bool ok = STO.removePath(_fs, curPath());
          toast(ok ? L3("Supprime", "Deleted", "Eliminato") : L3("Echec (non vide ?)", "Failed (not empty?)", "Fallito (non vuota?)"));
          if (ok) AudioFX::ok(); else AudioFX::err();
          reload();
        }
        break;
      case 9:
        if (n > 0 && !_entries[_sel].isDir && STO.extOf(_entries[_sel].name) == ".bmp") {
          SYS.setWallpaper(curPath());
          toast(L3("Fond d'ecran applique !", "Wallpaper applied!", "Sfondo applicato!"));
          AudioFX::ok();
        } else {
          toast(L3("Selectionnez un .bmp", "Select a .bmp", "Seleziona un .bmp"));
          AudioFX::err();
        }
        break;
      case 10:
        SYS.setWallpaper("");
        toast(L3("Fond d'ecran retire", "Wallpaper cleared", "Sfondo rimosso"));
        AudioFX::back();
        break;
      default: break;
    }
  }

  void pasteClipboard() {
    if (!_clipPath.length()) { toast(L3("Presse-papiers vide", "Clipboard empty", "Appunti vuoti")); AudioFX::err(); return; }
    String dest = fullPath(_clipName);
    bool ok = false;
    File chk = _fs->open(_clipPath.c_str());
    bool isDir = chk && chk.isDirectory();
    if (chk) chk.close();
    if (isDir) ok = _fs->mkdir(dest.c_str());
    else ok = STO.copyFile(_fs, _clipPath, dest);
    if (ok && _clipCut) { STO.removePath(_fs, _clipPath); _clipPath = ""; _clipName = ""; }
    toast(ok ? L3("Colle", "Pasted", "Incollato") : L3("Echec collage", "Paste failed", "Incolla fallito"));
    if (ok) AudioFX::ok(); else AudioFX::err();
    reload();
  }

  void reload() {
    _entries = STO.list(_fs, _path);
    if (_entries.empty()) _sel = 0;
    else if (_sel >= (int)_entries.size()) _sel = (int)_entries.size() - 1;
    if (_sel < 0) _sel = 0;
    _scroll = 0;
    _confirmDelete = false;
  }

  String fullPath(const String& name) {
    return (_path == "/") ? ("/" + name) : (_path + "/" + name);
  }
  String curPath() {
    if (_entries.empty() || _sel < 0 || _sel >= (int)_entries.size()) return "";
    return fullPath(_entries[_sel].name);
  }

  void stopAudio() {
    _wav.stop();
  }

  void openSelected() {
    if (_entries.empty()) return;
    const FSEntry& e = _entries[_sel];
    String p = curPath();
    if (e.isDir) {
      _path = p;
      _sel = 0;
      reload();
      AudioFX::click();
      return;
    }
    String ext = STO.extOf(e.name);
    _viewPath = p;
    if (ext == ".txt" || ext == ".md" || ext == ".log" || ext == ".cpp" || ext == ".h" ||
        ext == ".py" || ext == ".ini" || ext == ".cfg" || ext == ".json" || ext == ".csv" ||
        ext == ".ir" || ext == ".html" || ext == ".ino") {
      _text = STO.readFile(_fs, p, 49152);
      _textTop = 0;
      _mode = Mode::Text;
    } else if (ext == ".bmp" || ext == ".jpg" || ext == ".jpeg" || ext == ".png") {
      _mode = Mode::Image;
    } else if (ext == ".wav") {
      playWavFile(p);
      _mode = Mode::Wav;
    } else if (ext == ".mp3") {
      toast(L3("MP3 non supporte (WAV ok)", "MP3 unsupported (WAV ok)", "MP3 non supp. (WAV ok)"));
      AudioFX::err();
    } else {
      showProps(e, p);
    }
  }

  void playWavFile(const String& p) {
    if (_wav.open(_fs, p, 5)) {
      AudioFX::ok();
    } else {
      toast(_wav.lastError());
      AudioFX::err();
    }
  }

  void showProps(const FSEntry& e, const String& p) {
    File f = _fs->open(p.c_str());
    struct tm tmv;
    time_t mt = 0;
    if (f) { mt = f.getLastWrite(); f.close(); }
    char buf[256];
    snprintf(buf, sizeof(buf), L3("Nom: %s\nType: %s\nTaille: %s\nModifie: %s\nChemin: %s", "Name: %s\nType: %s\nSize: %s\nModified: %s\nPath: %s", "Nome: %s\nTipo: %s\nDim: %s\nModif: %s\nPerc: %s"),
             e.name.c_str(), e.isDir ? L3("Dossier", "Folder", "Cartella") : STO.extOf(e.name).c_str(),
             STO.fmtSize(e.size).c_str(),
             localtime_r(&mt, &tmv) ? asctime(&tmv) : "?", p.c_str());
    _propsText = buf;
    _mode = Mode::Props;
  }

  void applyPrompt() {
    String v = _prompt.value;
    v.trim();
    if (v.length() == 0) return;
    switch (_promptKind) {
      case PromptKind::NewFile: {
        String p = fullPath(v.indexOf('.') < 0 ? v + ".txt" : v);
        if (STO.writeFile(_fs, p, "")) { toast(L3("Fichier cree", "File created", "File creato")); AudioFX::ok(); }
        else { toast(L3("Erreur creation", "Create error", "Errore creazione")); AudioFX::err(); }
        break;
      }
      case PromptKind::NewFolder:
        if (_fs->mkdir(fullPath(v).c_str())) { toast(L3("Dossier cree", "Folder created", "Cartella creata")); AudioFX::ok(); }
        else { toast(L3("Erreur creation", "Create error", "Errore creazione")); AudioFX::err(); }
        break;
      case PromptKind::Rename: {
        String from = curPath();
        String to = fullPath(v);
        if (STO.renamePath(_fs, from, to)) { toast(L3("Renomme", "Renamed", "Rinominato")); AudioFX::ok(); }
        else { toast(L3("Echec renommage", "Rename failed", "Rinomina fallita")); AudioFX::err(); }
        break;
      }
      default: break;
    }
    _promptKind = PromptKind::None;
    reload();
  }

  void updateBrowse(const InputState& in) {
    int n = (int)_entries.size();
    if (in.pDown && _sel < n - 1) { _sel++; _confirmDelete = false; AudioFX::navTick(); }
    if (in.pUp && _sel > 0) { _sel--; _confirmDelete = false; AudioFX::navTick(); }
    if (in.pEnter) openSelected();
    if (in.pPaneSwitch) { openContextMenu(); return; }
    if (in.pBackspace || (in.pEsc && _path != "/")) {
      if (_path != "/") {
        int s = _path.lastIndexOf('/');
        _path = (s <= 0) ? "/" : _path.substring(0, s);
        _sel = 0;
        reload();
        AudioFX::back();
      }
    }
    // Regle unifiee Tab / Shift+Tab : cycle la racine de stockage active (SD <-> LittleFS)
    if (in.pTab || in.pShiftTab) {
      if (STO.sdOk && STO.lfsOk) {
        _fs = (_fs == (fs::FS*)&SD) ? STO.fsByIndex(1) : STO.fsByIndex(0);
        _path = "/"; _sel = 0; reload();
        toast(String(L3("Stockage: ", "Storage: ", "Archivio: ")) + STO.fsName(_fs));
        AudioFX::tabSwitch();
      } else {
        toast(L3("Un seul stockage disponible", "Only one storage available", "Solo un archivio disp."));
      }
      return;
    }
    if (in.pressed('n')) { _promptKind = PromptKind::NewFile; _prompt.open(L3("Nouveau fichier (.txt)", "New file (.txt)", "Nuovo file (.txt)"), ""); }
    else if (in.pressed('f') && in.ctrl) { _promptKind = PromptKind::NewFolder; _prompt.open(L3("Nouveau dossier", "New folder", "Nuova cartella"), ""); }
    else if (in.pressed('r') && n > 0) { _promptKind = PromptKind::Rename; _prompt.open(L3("Renommer", "Rename", "Rinomina"), _entries[_sel].name); }
    else if (in.pressed('c') && n > 0) {
      _clipPath = curPath(); _clipName = _entries[_sel].name; _clipCut = false;
      toast(String(L3("Copie: ", "Copied: ", "Copiato: ")) + _clipName);
    } else if (in.pressed('x') && n > 0) {
      _clipPath = curPath(); _clipName = _entries[_sel].name; _clipCut = true;
      toast(String(L3("Coupe: ", "Cut: ", "Tagliato: ")) + _clipName);
    } else if (in.pressed('v')) {
      pasteClipboard();
    } else if (in.pressed('p') && n > 0) {
      showProps(_entries[_sel], curPath());
    } else if (in.pDel && n > 0) {
      if (!_confirmDelete) {
        _confirmDelete = true;
        toast(L3("Del confirme la suppression", "Del confirms delete", "Del conferma eliminaz."), 2200);
        AudioFX::err();
      } else {
        bool ok = STO.removePath(_fs, curPath());
        toast(ok ? L3("Supprime", "Deleted", "Eliminato") : L3("Echec (non vide ?)", "Failed (not empty?)", "Fallito (non vuota?)"));
        if (ok) AudioFX::ok();
        reload();
      }
    }
  }

  void updateText(const InputState& in) {
    int lines = 1;
    for (size_t i = 0; i < _text.length(); i++) if (_text[i] == '\n') lines++;
    constexpr int perPage = 8;
    if (in.pDown && _textTop < lines - 1) _textTop++;
    if (in.pUp && _textTop > 0) _textTop--;
    if (in.pRight) _textTop = min(lines - 1, _textTop + perPage);
    if (in.pLeft) _textTop = max(0, _textTop - perPage);
    if (in.pEsc || in.pBackspace) {
      _text = "";
      _mode = Mode::Browse;
      AudioFX::back();
    }
  }
  void updateImage(const InputState& in) {
    if (in.pressed('f') && STO.extOf(_viewPath) == ".bmp") {
      SYS.setWallpaper(_viewPath);
      toast(L3("Fond d'ecran applique !", "Wallpaper applied!", "Sfondo applicato!"));
      AudioFX::ok();
    }
    if (in.pEsc || in.pBackspace) { _mode = Mode::Browse; AudioFX::back(); }
  }
  void updateWav(const InputState& in) {
    _wav.update();
    if (in.pEnter) {
      if (_wav.isPlaying()) { stopAudio(); toast(L3("Lecture arretee", "Playback stopped", "Riproduzione fermata")); }
      else { playWavFile(_viewPath); }
    }
    if (in.pEsc || in.pBackspace) { stopAudio(); _mode = Mode::Browse; AudioFX::back(); }
  }

  void drawHeaderPath() {
    const Theme& t = th();
    CANVAS->fillRect(0, CONTENT_Y, scrW(), 14, t.surfaceContainerLow);
    CANVAS->drawFastHLine(0, CONTENT_Y + 13, scrW(), t.outlineVariant);
    drawBadge(5, CONTENT_Y + 1, STO.fsName(_fs), t.primaryContainer, t.onPrimaryContainer);
    CANVAS->setFont(&fonts::Font2);
    char pbuf[40];
    truncateText(_path.c_str(), scrW() - 78, pbuf, sizeof(pbuf));
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(middle_left);
    CANVAS->drawString(pbuf, 34, CONTENT_Y + 7);

    char cnt[16];
    if (_entries.empty()) snprintf(cnt, sizeof(cnt), "0/0");
    else snprintf(cnt, sizeof(cnt), "%d/%d", _sel + 1, (int)_entries.size());
    CANVAS->setTextColor(_confirmDelete ? t.danger : t.primary);
    CANVAS->setTextDatum(middle_right);
    CANVAS->drawString(_confirmDelete ? "DEL?" : cnt, scrW() - 6, CONTENT_Y + 7);
    CANVAS->setTextDatum(top_left);
  }

  void draw() {
    const Theme& t = th();
    if (_mode == Mode::Image) {
      String ext = STO.extOf(_viewPath);
      bool ok = false;
      if (ext == ".jpg" || ext == ".jpeg")
        ok = CANVAS->drawJpgFile(*_fs, _viewPath.c_str(), 0, CONTENT_Y, scrW(), CONTENT_H, 0, 0, 1.0f, 1.0f);
      else if (ext == ".png")
        ok = CANVAS->drawPngFile(*_fs, _viewPath.c_str(), 0, CONTENT_Y, scrW(), CONTENT_H, 0, 0, 1.0f, 1.0f);
      else
        ok = CANVAS->drawBmpFile(*_fs, _viewPath.c_str(), 0, CONTENT_Y, scrW(), CONTENT_H, 0, 0, 1.0f, 1.0f);
      if (!ok) {
        CANVAS->setFont(&fonts::FreeSans9pt7b);
        CANVAS->setTextColor(t.danger);
        CANVAS->setTextDatum(middle_center);
        CANVAS->drawString(L3("Image illisible", "Unreadable image", "Immagine illeggibile"), scrW() / 2, scrH() / 2);
      }
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.primary);
      CANVAS->setTextDatum(bottom_center);
      drawFooterBar(STO.extOf(_viewPath) == ".bmp" ? L3("f:Fond ecran  ESC:Retour", "f:Wallpaper  ESC:Back", "f:Sfondo  ESC:Indietro") : L3("ESC:Retour", "ESC:Back", "ESC:Indietro"));
      CANVAS->setTextDatum(top_left);
      return;
    }
    if (_mode == Mode::Text) {
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(top_left);
      int lineNo = 0, y = CONTENT_Y + 3;
      String cur;
      auto flush = [&](const String& s) {
        if (lineNo >= _textTop && y < scrH() - 14) {
          CANVAS->drawString(s.length() ? s : " ", 6, y);
          y += 11;
        }
        lineNo++;
      };
      for (size_t i = 0; i <= _text.length(); i++) {
        char c = (i < _text.length()) ? _text[i] : '\n';
        if (c == '\n') { flush(cur); cur = ""; }
        else if (c != '\r') {
          cur += c;
          if ((int)cur.length() >= 30) { flush(cur); cur = ""; }
        }
        if (y >= scrH() - 14 && lineNo > _textTop + 12) break;
      }
      CANVAS->setTextColor(t.sub);
      drawFooterBar(L3("ESC:Retour  Haut/Bas:Scroll", "ESC:Back  Up/Dn:Scroll", "ESC:Indietro  Su/Giu:Scroll"));
      return;
    }
    if (_mode == Mode::Wav) {
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(_wav.isPlaying() ? t.primary : t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString(_wav.isPlaying() ? L3("Lecture WAV", "Playing WAV", "Riproduz. WAV") : L3("Arrete", "Stopped", "Fermo"), scrW() / 2, 46);
      CANVAS->setFont(&fonts::Font2);
      char pbuf[40];
      truncateText(_viewPath.c_str(), scrW() - 20, pbuf, sizeof(pbuf));
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(pbuf, scrW() / 2, 64);
      progressBar(24, 78, scrW() - 48, 6, _wav.progress(), t.primary);
      char tbuf[40];
      uint32_t el = _wav.elapsedSec(), dur = _wav.durationSec();
      snprintf(tbuf, sizeof(tbuf), "%02u:%02u / %02u:%02u  %uHz %ub",
               (unsigned)(el / 60), (unsigned)(el % 60),
               (unsigned)(dur / 60), (unsigned)(dur % 60),
               (unsigned)_wav.sampleRate(), (unsigned)_wav.bitsPerSample());
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(tbuf, scrW() / 2, 94);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(L3("ENT:Play/Stop  ESC:retour", "ENT:Play/Stop  ESC:back", "ENT:Play/Stop  ESC:ind."), scrW() / 2, 112);
      CANVAS->setTextDatum(top_left);
      return;
    }
    if (_mode == Mode::Props) {
      cardOutlined(6, CONTENT_Y + 4, scrW() - 12, scrH() - CONTENT_Y - 20,
                   t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(top_left);
      int y = CONTENT_Y + 10;
      String s = _propsText;
      while (s.length() && y < scrH() - 22) {
        int nl = s.indexOf('\n');
        String line = (nl < 0) ? s : s.substring(0, nl);
        char lbuf[40];
        truncateText(line.c_str(), scrW() - 26, lbuf, sizeof(lbuf));
        CANVAS->drawString(lbuf, 12, y);
        y += 12;
        s = (nl < 0) ? "" : s.substring(nl + 1);
      }
      CANVAS->setTextColor(t.sub);
      drawFooterBar(tr(StrId::FTR_ESC_ENT_BACK));
      return;
    }

    drawHeaderPath();
    std::vector<String> names;
    names.reserve(_entries.size() + 1);
    for (auto& e : _entries) {
      String s = e.isDir ? ("/" + e.name) : (e.name + "  " + STO.fmtSize(e.size));
      names.push_back(s);
    }
    if (names.empty()) names.push_back(L3("(dossier vide - touche m)", "(empty folder - press m)", "(vuota - tasto m)"));
    _scroll = drawMenuList(4, CONTENT_Y + 16, scrW() - 8, 13, names, _sel, _scroll,
                           t.primaryContainer, 14);
    drawFooterBar(tr(StrId::FTR_FILES_BROWSE));
  }
};



AppBase* createFilesApp() { return new FilesApp(); }
