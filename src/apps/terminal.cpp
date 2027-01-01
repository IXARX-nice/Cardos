#include "apps/apps.h"
#include "core/ui.h"
#include "core/system.h"
#include "core/wifi_mgr.h"
#include "core/storage.h"
#include "core/appregistry.h"
#include "core/audio.h"
#include "config.h"
#include <WiFi.h>
#include <stdio.h>
#include <vector>
#include "core/i18n.h"

// Terminal systeme inspire NucleoOS / Linux (commandes locales non-bloquantes)
class TerminalApp : public AppBase {
public:
  const char* title() const override { return "Terminal"; }
  bool wantsEsc() const override { return true; }
  bool wantsTextInput() const override { return true; }

  void onEnter() override {
    _lines.clear();
    _input = "";
    _scroll = 0;
    pushLine(String("card.Os " CARDOS_VERSION " - ") + L3("tapez 'help'", "type 'help'", "digita 'help'"));
  }

  void onUpdate(const InputState& in) override {
    if (in.pBackspace && _input.length() > 0) {
      _input.remove(_input.length() - 1);
    }
    if (in.pEnter) {
      String cmd = _input;
      cmd.trim();
      _input = "";
      pushLine("> " + cmd);
      if (cmd.length() > 0) runCmd(cmd);
    }
    if (in.chars.length() > 0 && !in.ctrl && !in.alt) {
      for (size_t i = 0; i < in.chars.length(); i++) {
        char c = in.chars[i];
        if (c >= 32 && c < 127 && _input.length() < 36) _input += c;
      }
    }
    draw();
  }

private:
  std::vector<String> _lines;
  String _input;
  int _scroll = 0;

  void pushLine(const String& s) {
    _lines.push_back(s);
    if (_lines.size() > 80) _lines.erase(_lines.begin());
  }

  void runCmd(const String& full) {
    int sp = full.indexOf(' ');
    String cmd = (sp < 0) ? full : full.substring(0, sp);
    String arg = (sp < 0) ? String("") : full.substring(sp + 1);
    cmd.toLowerCase();
    arg.trim();

    if (cmd == "help") {
      pushLine("help  ls [dir]  cat <f>  clear");
      pushLine("info  ram  sd  wifi  date  apps");
      pushLine("uptime  reboot");
    } else if (cmd == "clear") {
      _lines.clear();
    } else if (cmd == "info") {
      pushLine(CARDOS_NAME " v" CARDOS_VERSION " (API " + String(CARDOS_API_VERSION) + ")");
      pushLine(String(ESP.getChipModel()) + " @" + String((int)ESP.getCpuFreqMHz()) + "MHz");
    } else if (cmd == "ram") {
      pushLine(String(L3("Heap libre: ", "Free heap: ", "Heap libero: ")) + STO.fmtSize(ESP.getFreeHeap()));
    } else if (cmd == "sd") {
      fs::FS* fs = STO.defaultFs();
      if (STO.sdOk && fs) {
        pushLine(String(L3("SD libre: ", "SD free: ", "SD libero: ")) + STO.fmtSize(STO.freeBytes(fs)) + "/" + STO.fmtSize(STO.totalBytes(fs)));
      } else {
        pushLine(L3("SD absente (LittleFS actif)", "SD missing (LittleFS active)", "SD assente (LittleFS attivo)"));
      }
    } else if (cmd == "wifi") {
      if (WIFI_MGR.isConnected()) {
        pushLine("OK: " + WiFi.SSID() + " " + WiFi.localIP().toString());
        pushLine("RSSI: " + String(WiFi.RSSI()) + " dBm");
      } else {
        pushLine("Wi-Fi: " + WIFI_MGR.statusLabel());
      }
    } else if (cmd == "date") {
      pushLine(SYS.dateStr() + "  " + SYS.timeStr());
    } else if (cmd == "uptime") {
      uint32_t s = millis() / 1000u;
      char b[32];
      snprintf(b, sizeof(b), "Up %uh %um %us", (unsigned)(s / 3600), (unsigned)((s % 3600) / 60), (unsigned)(s % 60));
      pushLine(b);
    } else if (cmd == "apps") {
      const auto& all = REGISTRY.allApps();
      pushLine(String(all.size()) + L3(" apps installees:", " apps installed:", " app installate:"));
      String row;
      for (size_t i = 0; i < all.size(); i++) {
        String id = all[i].manifest.id.c_str();
        if (row.length() + id.length() + 1 > 34) { pushLine(row); row = ""; }
        if (row.length()) row += " ";
        row += id;
      }
      if (row.length()) pushLine(row);
    } else if (cmd == "ls") {
      fs::FS* fs = STO.defaultFs();
      String dir = arg.length() ? arg : String(DIR_ROOT);
      if (!fs) { pushLine(L3("FS indispo", "FS unavailable", "FS non disp.")); return; }
      auto items = STO.list(fs, dir);
      if (items.empty()) { pushLine(L3("(vide)", "(empty)", "(vuoto)")); return; }
      for (size_t i = 0; i < items.size() && i < 16; i++) {
        pushLine((items[i].isDir ? "[D] " : "    ") + items[i].name);
      }
    } else if (cmd == "cat") {
      if (arg.length() == 0) { pushLine(L3("Usage: cat <chemin>", "Usage: cat <path>", "Uso: cat <percorso>")); return; }
      fs::FS* fs = STO.defaultFs();
      if (!fs) { pushLine(L3("FS indispo", "FS unavailable", "FS non disp.")); return; }
      String raw = STO.readFile(fs, arg, 1024);
      if (raw.length() == 0) { pushLine(L3("Fichier introuvable/vide", "File missing/empty", "File assente/vuoto")); return; }
      int st = 0;
      while (st < (int)raw.length()) {
        int nl = raw.indexOf('\n', st);
        if (nl < 0) nl = (int)raw.length();
        String ln = raw.substring(st, nl);
        if (ln.length() > 36) ln = ln.substring(0, 36);
        pushLine(ln);
        st = nl + 1;
      }
    } else if (cmd == "reboot") {
      SYS.reboot();
    } else {
      pushLine(String(L3("Inconnu: ", "Unknown: ", "Sconosciuto: ")) + cmd);
      AudioFX::err();
    }
  }

  void draw() {
    const Theme& t = th();
    clearBg();
    CANVAS->setFont(&fonts::Font2);
    int y0 = CONTENT_Y + 2;
    const int lineH = 11;
    int vis = (scrH() - y0 - 18) / lineH;
    if (vis < 1) vis = 1;
    int start = (int)_lines.size() > vis ? (int)_lines.size() - vis : 0;
    for (int i = 0; i < vis && start + i < (int)_lines.size(); i++) {
      const String& ln = _lines[(size_t)(start + i)];
      CANVAS->setTextColor(ln.startsWith(">") ? t.primary : t.text);
      CANVAS->drawString(ln.c_str(), 5, y0 + i * lineH);
    }
    int py = scrH() - 15;
    CANVAS->fillRoundRect(3, py, scrW() - 6, 13, 6, t.surfaceContainer);
    CANVAS->setTextColor(t.primary);
    CANVAS->drawString(">", 8, py + 1);
    CANVAS->setTextColor(t.text);
    CANVAS->drawString(_input.c_str(), 18, py + 1);
    if ((millis() / 420) % 2 == 0) {
      int cx = 18 + CANVAS->textWidth(_input.c_str());
      CANVAS->fillRect(cx, py + 2, 2, 9, t.primary);
    }
  }
};

AppBase* createTerminalApp() { return new TerminalApp(); }
