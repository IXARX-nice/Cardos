#include "apps/apps.h"
#include "core/ui.h"
#include "core/storage.h"
#include "core/audio.h"
#include "core/system.h"
#include <SD.h>
#include <vector>

class FilesApp : public AppBase {
public:
  const char* title() const override { return "Fichiers"; }
  bool wantsEsc() const override { return _mode == Mode::Browse && !_prompt.active; }

  void onEnter() override {
    _fs = STO.defaultFs();
    _path = "/";
    reload();
  }
  void onExit() override { stopAudio(); }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      if (_prompt.update(in) && !_prompt.cancelled) applyPrompt();
      _prompt.draw();
      return;
    }
    switch (_mode) {
      case Mode::Browse: updateBrowse(in); break;
      case Mode::Text: updateText(in); break;
      case Mode::Image: updateImage(in); break;
      case Mode::Wav: updateWav(in); break;
      case Mode::Props: if (in.pEsc || in.pEnter) _mode = Mode::Browse; break;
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
  // presse-papiers
  String _clipPath, _clipName;
  bool _clipCut = false;
  bool _confirmDelete = false;
  // visionneuses
  String _text, _viewPath;
  int _textTop = 0;
  uint8_t* _wavBuf = nullptr;
  size_t _wavSize = 0;
  bool _wavPlaying = false;
  String _propsText;

  void reload() {
    _entries = STO.list(_fs, _path);
    if (_sel >= (int)_entries.size()) _sel = max(0, (int)_entries.size() - 1);
    _scroll = 0; _confirmDelete = false;
  }
  String fullPath(const String& name) {
    return (_path == "/") ? ("/" + name) : (_path + "/" + name);
  }
  String curPath() {
    if (_entries.empty()) return "";
    return fullPath(_entries[_sel].name);
  }

  void stopAudio() {
    if (_wavPlaying) { M5Cardputer.Speaker.stop(5); _wavPlaying = false; }
    if (_wavBuf) { free(_wavBuf); _wavBuf = nullptr; _wavSize = 0; }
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
      toast("MP3: bientot (decodeur absent)");
      AudioFX::err();
    } else {
      showProps(e, p);
    }
  }

  void playWavFile(const String& p) {
    stopAudio();
    File f = _fs->open(p.c_str());
    if (!f) { toast("Fichier illisible"); return; }
    size_t n = f.size();
    _wavBuf = (uint8_t*)malloc(n);
    if (!_wavBuf) { f.close(); toast("RAM insuffisante"); return; }
    f.readBytes((char*)_wavBuf, n);
    f.close();
    _wavSize = n;
    if (M5Cardputer.Speaker.playWav(_wavBuf, _wavSize, 1, 5, true)) {
      _wavPlaying = true;
      AudioFX::ok();
    } else {
      toast("WAV invalide");
      free(_wavBuf); _wavBuf = nullptr;
    }
  }

  void showProps(const FSEntry& e, const String& p) {
    File f = _fs->open(p.c_str());
    struct tm tmv;
    time_t mt = 0;
    if (f) { mt = f.getLastWrite(); f.close(); }
    char buf[256];
    snprintf(buf, sizeof(buf), "Nom: %s\nType: %s\nTaille: %s\nModifie: %s\nChemin: %s",
             e.name.c_str(), e.isDir ? "Dossier" : STO.extOf(e.name).c_str(),
             STO.fmtSize(e.size).c_str(),
             localtime_r(&mt, &tmv) ? asctime(&tmv) : "?", p.c_str());
    _propsText = buf;
    _mode = Mode::Props;
    (void)tmv;
  }

  void applyPrompt() {
    String v = _prompt.value;
    v.trim();
    if (v.length() == 0) return;
    switch (_promptKind) {
      case PromptKind::NewFile: {
        String p = fullPath(v.indexOf('.') < 0 ? v + ".txt" : v);
        if (STO.writeFile(_fs, p, "")) { toast("Fichier cree"); AudioFX::ok(); }
        else { toast("Erreur creation"); AudioFX::err(); }
        break;
      }
      case PromptKind::NewFolder:
        if (_fs->mkdir(fullPath(v).c_str())) { toast("Dossier cree"); AudioFX::ok(); }
        else { toast("Erreur creation"); AudioFX::err(); }
        break;
      case PromptKind::Rename: {
        String from = curPath();
        String to = fullPath(v);
        if (STO.renamePath(_fs, from, to)) { toast("Renomme"); AudioFX::ok(); }
        else { toast("Echec renommage"); AudioFX::err(); }
        break;
      }
      default: break;
    }
    _promptKind = PromptKind::None;
    reload();
  }

  void updateBrowse(const InputState& in) {
    int n = (int)_entries.size();
    if (in.pDown && _sel < n - 1) { _sel++; _confirmDelete = false; AudioFX::click(); }
    if (in.pUp && _sel > 0) { _sel--; _confirmDelete = false; AudioFX::click(); }
    if (in.pEnter) openSelected();
    if (in.pBackspace) {
      if (_path != "/") {
        int s = _path.lastIndexOf('/');
        _path = (s <= 0) ? "/" : _path.substring(0, s);
        _sel = 0; reload(); AudioFX::back();
      }
    }
    if (in.pTab) { // bascule SD <-> LittleFS
      if (STO.sdOk && STO.lfsOk) {
        _fs = (_fs == (fs::FS*)&SD) ? STO.fsByIndex(1) : STO.fsByIndex(0);
        _path = "/"; _sel = 0; reload();
        toast(String("Racine: ") + STO.fsName(_fs));
        AudioFX::click();
      }
    }
    if (in.pressed('n')) { _promptKind = PromptKind::NewFile; _prompt.open("Nouveau fichier (.txt)", ""); }
    else if (in.pressed('f') && in.ctrl) { _promptKind = PromptKind::NewFolder; _prompt.open("Nouveau dossier", ""); }
    else if (in.pressed('r') && n > 0) { _promptKind = PromptKind::Rename; _prompt.open("Renommer", _entries[_sel].name); }
    else if (in.pressed('c') && n > 0) {
      _clipPath = curPath(); _clipName = _entries[_sel].name; _clipCut = false;
      toast("Copie: " + _clipName);
    } else if (in.pressed('x') && n > 0) {
      _clipPath = curPath(); _clipName = _entries[_sel].name; _clipCut = true;
      toast("Coupe: " + _clipName);
    } else if (in.pressed('v') && _clipPath.length()) {
      String dest = fullPath(_clipName);
      bool ok = false;
      File chk = _fs->open(_clipPath.c_str());
      bool isDir = chk && chk.isDirectory();
      if (chk) chk.close();
      if (isDir) ok = _fs->mkdir(dest.c_str());
      else ok = STO.copyFile(_fs, _clipPath, dest);
      if (ok && _clipCut) STO.removePath(_fs, _clipPath);
      toast(ok ? "Colle" : "Echec collage");
      if (ok) AudioFX::ok(); else AudioFX::err();
      reload();
    } else if (in.pressed('p') && n > 0) {
      showProps(_entries[_sel], curPath());
    } else if (in.pDel && n > 0) {
      if (!_confirmDelete) {
        _confirmDelete = true;
        toast("Del confirme la suppression", 2500);
        AudioFX::err();
      } else {
        bool ok = STO.removePath(_fs, curPath());
        toast(ok ? "Supprime" : "Echec (dossier non vide ?)");
        if (ok) AudioFX::ok();
        reload();
      }
    }
  }

  void updateText(const InputState& in) {
    int lines = 1, total = (int)_text.length();
    for (int i = 0; i < total; i++) if (_text[i] == '\n') lines++;
    int perPage = 9;
    if (in.pDown && _textTop < lines - 1) _textTop++;
    if (in.pUp && _textTop > 0) _textTop--;
    if (in.pRight) _textTop = min(lines - 1, _textTop + perPage);
    if (in.pLeft) _textTop = max(0, _textTop - perPage);
    if (in.pEsc || in.pBackspace) _mode = Mode::Browse;
    (void)perPage;
  }
  void updateImage(const InputState& in) {
    if (in.pEsc || in.pBackspace) _mode = Mode::Browse;
  }
  void updateWav(const InputState& in) {
    if (in.pEnter) { stopAudio(); toast("Lecture arretee"); }
    if (in.pEsc || in.pBackspace) { stopAudio(); _mode = Mode::Browse; }
    if (_wavPlaying && !M5Cardputer.Speaker.isPlaying(5)) {
      // isPlaying(channel) peut retomber a 0 en fin de piste
      // (on conserve le buffer jusqu'a la sortie de la visionneuse)
    }
  }

  void drawHeaderPath() {
    const Theme& t = th();
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(top_left);
    String h = String(STO.fsName(_fs)) + ": " + _path;
    if (h.length() > 30) h = "..." + h.substring(h.length() - 27);
    CANVAS->drawString(h, 6, CONTENT_Y + 1);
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
        CANVAS->setTextFont(&fonts::FreeSans9pt7b);
        CANVAS->setTextColor(t.danger);
        CANVAS->setTextDatum(middle_center);
        CANVAS->drawString("Image illisible", scrW() / 2, scrH() / 2);
        CANVAS->setTextDatum(top_left);
      }
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.accent);
      CANVAS->setTextDatum(bottom_center);
      CANVAS->drawString(_viewPath + "  (Esc=retour)", scrW() / 2, scrH() - 3);
      CANVAS->setTextDatum(top_left);
      return;
    }
    if (_mode == Mode::Text) {
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(top_left);
      // Lignes logiques avec retour a la ligne dur a 29 caracteres
      int lineNo = 0, y = CONTENT_Y + 3;
      String cur;
      auto flush = [&](const String& s) {
        if (lineNo >= _textTop && y < scrH() - 12) {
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
          if ((int)cur.length() >= 29) { flush(cur); cur = ""; }
        }
        if (y >= scrH() - 12 && lineNo > _textTop + 12) break;
      }
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("Esc=retour  Haut/Bas/Gauche/Droite=scroll", 6, scrH() - 10);
      return;
    }
    if (_mode == Mode::Wav) {
      CANVAS->setTextFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString(_wavPlaying ? "Lecture WAV (I2S)" : "Arrete", scrW() / 2, 55);
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(_viewPath, scrW() / 2, 75);
      CANVAS->drawString("Entree=Stop  Esc=retour", scrW() / 2, 95);
      CANVAS->setTextDatum(top_left);
      return;
    }
    if (_mode == Mode::Props) {
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(top_left);
      int y = CONTENT_Y + 6;
      String s = _propsText;
      while (s.length()) {
        int nl = s.indexOf('\n');
        String line = (nl < 0) ? s : s.substring(0, nl);
        CANVAS->drawString(line, 8, y);
        y += 12;
        s = (nl < 0) ? "" : s.substring(nl + 1);
      }
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString("Esc/Entree=retour", 8, scrH() - 12);
      return;
    }
    // Browse
    drawHeaderPath();
    std::vector<String> names;
    for (auto& e : _entries) {
      String s = e.isDir ? ("[" + e.name + "]") : e.name;
      if (!e.isDir) s += "  " + STO.fmtSize(e.size);
      names.push_back(s);
    }
    if (names.empty()) names.push_back("(vide)");
    if (_confirmDelete) {
      CANVAS->setTextFont(&fonts::Font2);
      CANVAS->setTextColor(t.danger);
      CANVAS->setTextDatum(top_right);
      CANVAS->drawString("Del = confirmer", scrW() - 6, CONTENT_Y + 1);
      CANVAS->setTextDatum(top_left);
    }
    _scroll = drawMenuList(4, CONTENT_Y + 13, scrW() - 8, 13, names, _sel, _scroll, t.accentSoft);
    CANVAS->setTextFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(bottom_left);
    CANVAS->drawString("Entree=Ouvrir n=Nouv Ctrl+F=Doss. Tab=SD/LFS", 6, scrH() - 2);
    CANVAS->setTextDatum(top_left);
  }
};

AppBase* createFilesApp() { return new FilesApp(); }
