#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/storage.h"
#include "core/audio.h"
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <vector>
#include <stdlib.h>

// Telecommande IR universelle (TX seul sur GPIO44 - l'ADV n'a pas de recepteur :
// l'apprentissage est impossible, on importe les fichiers .ir format Flipper Zero).
// TV-B-Gone : sous-ensemble educatif de codes POWER courants (NEC/Sony).
class IrApp : public AppBase {
public:
  const char* title() const override { return L3("InfraRouge", "Infrared", "Infrarossi"); }
  bool wantsEsc() const override { return _mode != Mode::Blasting; }

  void onEnter() override {
    if (!_ir) { _ir = new IRsend(PIN_IR); _ir->begin(); }
    _sel = 0; _scroll = 0;
    reload();
  }
  void onExit() override {
    if (_ir) { delete _ir; _ir = nullptr; }
    _files.clear();
  }
  void onUpdate(const InputState& in) override {
    if (in.pTab || in.pShiftTab) {
      if (_mode != Mode::Blasting) {
        _mode = (_mode == Mode::Brands) ? Mode::Files : Mode::Brands;
        _sel = 0; _scroll = 0;
        if (_mode == Mode::Files) reload();
        AudioFX::tabSwitch();
      }
    }
    if (_mode == Mode::Brands) updateBrands(in);
    else if (_mode == Mode::Files) updateFiles(in);
    else updateBlast(in);
    draw();
  }

private:
  enum class Mode { Brands, Files, Blasting };
  Mode _mode = Mode::Brands;
  static IRsend* _ir;
  int _sel = 0, _scroll = 0;
  std::vector<FSEntry> _files;
  // blast TV-B-Gone
  int _blastIdx = 0;
  uint32_t _blastNext = 0;

  struct BrandCode { const char* name; uint64_t code; int bits; int proto; }; // 0=NEC 1=SONY
  static const BrandCode BRANDS[8];
  static const uint64_t GONE_CODES[12];
  static const int GONE_BITS[12];
  static const int GONE_PROTO[12]; // 0 NEC 1 SONY

  void reload() {
    _files.clear();
    auto all = STO.list(STO.defaultFs(), DIR_IR);
    for (auto& e : all) if (!e.isDir && STO.hasExt(e.name, ".ir")) _files.push_back(e);
    if (_sel >= (int)_files.size()) _sel = 0;
    _scroll = 0;
  }

  void updateBrands(const InputState& in) {
    int n = 9; // 8 marques + 1 ligne TV-B-Gone selectionnable
    if (in.pDown && _sel < n - 1) { _sel++; AudioFX::navTick(); }
    if (in.pUp && _sel > 0) { _sel--; AudioFX::navTick(); }
    if (in.pEnter) {
      if (_sel == 8) {
        _mode = Mode::Blasting;
        _blastIdx = 0;
        _blastNext = millis();
        toast(L3("TV-B-Gone en cours...", "TV-B-Gone running...", "TV-B-Gone in corso..."));
      } else {
        const BrandCode& b = BRANDS[_sel];
        sendCode(b.code, b.bits, b.proto);
        toast(String(L3("Envoye: ", "Sent: ", "Inviato: ")) + String(b.name));
        AudioFX::ok();
      }
    }
    if (in.pressed('g')) { // TV-B-Gone
      _mode = Mode::Blasting;
      _blastIdx = 0;
      _blastNext = millis();
      toast(L3("TV-B-Gone en cours...", "TV-B-Gone running...", "TV-B-Gone in corso..."));
    }
  }

  void updateFiles(const InputState& in) {
    int n = (int)_files.size();
    if (in.pDown && _sel < n - 1) { _sel++; AudioFX::click(); }
    if (in.pUp && _sel > 0) { _sel--; AudioFX::click(); }
    if (in.pEnter && n > 0) {
      String p = String(DIR_IR) + "/" + _files[_sel].name;
      if (playIrFile(p)) { toast(String(L3("Envoye: ", "Sent: ", "Inviato: ")) + _files[_sel].name); AudioFX::ok(); }
      else { toast(L3("Fichier .ir illisible", "Unreadable .ir file", "File .ir illeggibile")); AudioFX::err(); }
    }
  }

  void sendCode(uint64_t code, int bits, int proto) {
    if (!_ir) return;
    if (proto == 1) _ir->sendSony(code, bits);
    else _ir->sendNEC(code, bits);
  }

  void updateBlast(const InputState& in) {
    if (in.pEsc) { _mode = Mode::Brands; return; }
    if (millis() >= _blastNext && _blastIdx < 12) {
      sendCode(GONE_CODES[_blastIdx], GONE_BITS[_blastIdx], GONE_PROTO[_blastIdx]);
      _blastIdx++;
      _blastNext = millis() + 450;
      AudioFX::click();
      if (_blastIdx >= 12) {
        _mode = Mode::Brands;
        toast(L3("TV-B-Gone termine", "TV-B-Gone done", "TV-B-Gone finito"));
        AudioFX::notify();
      }
    }
  }

  // Parse un fichier Flipper .ir : champs protocol/address/command ou raw_data.
  bool playIrFile(const String& path) {
    String content = STO.readFile(STO.defaultFs(), path, 32768);
    String proto = "RAW";
    uint64_t address = 0, command = 0;
    std::vector<uint16_t> raw;
    int i = 0;
    while (i < (int)content.length()) {
      int nl = content.indexOf('\n', i);
      String line = (nl < 0) ? content.substring(i) : content.substring(i, nl);
      line.trim();
      if (line.startsWith("protocol:")) proto = line.substring(9);
      else if (line.startsWith("address:")) address = strtoull(line.substring(8).c_str(), nullptr, 16);
      else if (line.startsWith("command:")) command = strtoull(line.substring(8).c_str(), nullptr, 16);
      else if (line.startsWith("raw_data:")) {
        String rest = line.substring(9);
        int j = 0;
        while (j < (int)rest.length()) {
          int comma = rest.indexOf(',', j);
          String tok = (comma < 0) ? rest.substring(j) : rest.substring(j, comma);
          tok.trim();
          if (tok.length() && tok[0] >= '0' && tok[0] <= '9')
            raw.push_back((uint16_t)strtoul(tok.c_str(), nullptr, 10));
          if (comma < 0) break;
          j = comma + 1;
        }
      }
      if (nl < 0) break;
      i = nl + 1;
    }
    proto.trim();
    proto.toUpperCase();
    if (proto.indexOf("NEC") >= 0) {
      uint64_t code = (address < 0x10000) ? ((address << 8) | (command & 0xFF)) : address;
      if (address > 0xFFFF) code = address;
      _ir->sendNEC(code, 32);
      return true;
    }
    if (proto.indexOf("SONY") >= 0) {
      _ir->sendSony(command, 12);
      return true;
    }
    if (!raw.empty()) {
      _ir->sendRaw(raw.data(), (uint16_t)raw.size(), 38);
      return true;
    }
    return false;
  }

  void drawTabs() {
    const char* TABS[2] = {L3("Marques", "Brands", "Marche"), L3("Fichiers .ir", ".ir Files", "File .ir")};
    drawTabBar(TABS, 2, _mode == Mode::Files ? 1 : 0);
  }

  void draw() {
    const Theme& t = th();
    drawTabs();
    CANVAS->setFont(&fonts::Font2);
    CANVAS->setTextColor(t.sub);
    CANVAS->setTextDatum(top_left);
    int y0 = CONTENT_Y + 21;
    if (_mode == Mode::Brands) {
      std::vector<String> labels;
      for (auto& b : BRANDS) labels.push_back(b.name);
      labels.push_back(L3("[TV-B-Gone] extinction univ. (g)", "[TV-B-Gone] power blast (g)", "[TV-B-Gone] spegni TV (g)"));
      _scroll = drawMenuList(4, y0, scrW() - 8, 12, labels, _sel, _scroll, t.primaryContainer, 14);
      drawFooterBar(tr(StrId::FTR_IR_TX));
    } else if (_mode == Mode::Files) {
      std::vector<String> labels;
      for (auto& f : _files) labels.push_back(f.name);
      if (labels.empty()) labels.push_back(L3("(aucun .ir dans " DIR_IR ")", "(no .ir in " DIR_IR ")", "(nessun .ir in " DIR_IR ")"));
      _scroll = drawMenuList(4, y0, scrW() - 8, 12, labels, _sel, _scroll, t.primaryContainer, 14);
      drawFooterBar(L3("Fichiers .ir dans /cardos/ir", ".ir files in /cardos/ir", "File .ir in /cardos/ir"));
    } else {
      CANVAS->setFont(&fonts::FreeSans9pt7b);
      CANVAS->setTextColor(t.text);
      CANVAS->setTextDatum(middle_center);
      CANVAS->drawString("TV-B-Gone...", scrW() / 2, 55);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextColor(t.sub);
      CANVAS->drawString(String(_blastIdx) + L3(" / 12 codes POWER", " / 12 POWER codes", " / 12 codici POWER"), scrW() / 2, 72);
      CANVAS->drawString(L3("Esc = interrompre", "Esc = cancel", "Esc = annulla"), scrW() / 2, 86);
      CANVAS->setTextDatum(top_left);
      progressBar(30, 96, scrW() - 60, 8, _blastIdx / 12.f, t.accent);
    }
    CANVAS->setTextDatum(top_left);
  }
};

IRsend* IrApp::_ir = nullptr;

const IrApp::BrandCode IrApp::BRANDS[8] = {
  {"Samsung - Power",        0xE0E0E040ULL, 32, 0},
  {"LG - Power",             0x20DF10EFULL, 32, 0},
  {"Sony - Power (SIRC)",    0xA90ULL,      12, 1},
  {"NEC generic - Power",  0xFF00FF00ULL, 32, 0},
  {"TCL - Power (NEC)",      0xFBF12DB2ULL, 32, 0},
  {"Hisense - Power (NEC)",  0xC35420DFULL, 32, 0},
  {"Sharp - Power (NEC)",    0x7D8C1FEALL, 32, 0},
  {"Mitsubishi - Power",     0xC4C358A7ULL, 32, 0},
};

// Sous-ensemble TV-B-Gone (verification rapide des marques les plus courantes)
const uint64_t IrApp::GONE_CODES[12] = {
  0xE0E0E040ULL, 0x20DF10EFULL, 0xA90ULL, 0xFF00FF00ULL,
  0xFBF12DB2ULL, 0xC35420DFULL, 0x7D8C1FEALL, 0xC4C358A7ULL,
  0xE0E0906FULL, 0x10EF8102ULL, 0x5FA1F807ULL, 0xA65D7F68ULL,
};
const int IrApp::GONE_BITS[12] = {32, 32, 12, 32, 32, 32, 32, 32, 32, 32, 32, 32};
const int IrApp::GONE_PROTO[12] = {0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0};

AppBase* createIrApp() { return new IrApp(); }
