#include "core/appregistry.h"
#include "core/storage.h"
#include "apps/apps.h"
#include "config.h"
#include <SD.h>
#include "core/i18n.h"

AppRegistry REGISTRY;

static const char* HIDDEN_FILE = DIR_SYSTEM "/hidden_apps.txt";
static const char* ORDER_FILE  = DIR_SYSTEM "/app_order.txt";

void AppRegistry::loadHidden() {
  _hiddenIds.clear();
  fs::FS* fs = STO.defaultFs();
  if (!fs) return;
  String raw = STO.readFile(fs, HIDDEN_FILE, 4096);
  int start = 0;
  while (start < (int)raw.length()) {
    int nl = raw.indexOf('\n', start);
    if (nl < 0) nl = (int)raw.length();
    String line = raw.substring(start, nl);
    line.trim();
    if (line.length() > 0) _hiddenIds.push_back(line);
    start = nl + 1;
  }
}

void AppRegistry::loadOrder() {
  _orderIds.clear();
  fs::FS* fs = STO.defaultFs();
  if (!fs) return;
  String raw = STO.readFile(fs, ORDER_FILE, 4096);
  int start = 0;
  while (start < (int)raw.length()) {
    int nl = raw.indexOf('\n', start);
    if (nl < 0) nl = (int)raw.length();
    String line = raw.substring(start, nl);
    line.trim();
    if (line.length() > 0) _orderIds.push_back(line);
    start = nl + 1;
  }
}

void AppRegistry::saveOrder() {
  fs::FS* fs = STO.defaultFs();
  if (!fs) return;
  String out;
  for (size_t i = 0; i < _all.size(); i++) {
    out += _all[i].manifest.id.c_str();
    out += '\n';
  }
  STO.writeFile(fs, ORDER_FILE, out);
}

void AppRegistry::applyOrder() {
  if (_orderIds.empty()) return;
  std::vector<RegisteredApp> ordered;
  ordered.reserve(_all.size());
  std::vector<bool> used(_all.size(), false);
  for (size_t o = 0; o < _orderIds.size(); o++) {
    for (size_t i = 0; i < _all.size(); i++) {
      if (!used[i] && String(_all[i].manifest.id.c_str()) == _orderIds[o]) {
        ordered.push_back(_all[i]);
        used[i] = true;
        break;
      }
    }
  }
  for (size_t i = 0; i < _all.size(); i++) {
    if (!used[i]) ordered.push_back(_all[i]);
  }
  _all = ordered;
}

bool AppRegistry::moveVisibleApp(int fromIdx, int toIdx) {
  if (fromIdx < 0 || toIdx < 0 || fromIdx >= (int)_visible.size() || toIdx >= (int)_visible.size())
    return false;
  if (fromIdx == toIdx) return true;
  String fromId = _visible[(size_t)fromIdx].manifest.id.c_str();
  String toId = _visible[(size_t)toIdx].manifest.id.c_str();
  int aFrom = -1, aTo = -1;
  for (int i = 0; i < (int)_all.size(); i++) {
    String cur = _all[(size_t)i].manifest.id.c_str();
    if (cur == fromId) aFrom = i;
    if (cur == toId) aTo = i;
  }
  if (aFrom < 0 || aTo < 0) return false;
  RegisteredApp moved = _all[(size_t)aFrom];
  _all.erase(_all.begin() + aFrom);
  _all.insert(_all.begin() + aTo, moved);
  _orderIds.clear();
  for (size_t i = 0; i < _all.size(); i++) _orderIds.push_back(String(_all[i].manifest.id.c_str()));
  saveOrder();
  rebuildVisible();
  return true;
}

void AppRegistry::resetOrder() {
  _orderIds.clear();
  fs::FS* fs = STO.defaultFs();
  if (fs) STO.removePath(fs, ORDER_FILE);
  begin();
}

void AppRegistry::saveHidden() {
  fs::FS* fs = STO.defaultFs();
  if (!fs) return;
  String out;
  for (auto& id : _hiddenIds) {
    out += id;
    out += '\n';
  }
  STO.writeFile(fs, HIDDEN_FILE, out);
}

bool AppRegistry::isHidden(const String& id) const {
  for (auto& h : _hiddenIds) {
    if (h == id) return true;
  }
  return false;
}

void AppRegistry::setHidden(const String& id, bool hidden) {
  // Ne pas autoriser le masquage d'Apps / Parametres pour garder l'acces
  if (hidden && (id == "app-manager" || id == "settings")) return;
  bool found = false;
  for (size_t i = 0; i < _hiddenIds.size(); i++) {
    if (_hiddenIds[i] == id) {
      found = true;
      if (!hidden) _hiddenIds.erase(_hiddenIds.begin() + (int)i);
      break;
    }
  }
  if (hidden && !found) _hiddenIds.push_back(id);
  saveHidden();
  for (auto& a : _all) {
    if (String(a.manifest.id.c_str()) == id) a.hidden = hidden;
  }
  rebuildVisible();
}

void AppRegistry::registerNative(const char* id, const char* name, const char* glyph,
                                 uint32_t color, const char* category, const char* summary,
                                 AppBase* (*factory)()) {
  RegisteredApp r;
  CardApp::initManifest(r.manifest);
  r.manifest.id = id;
  r.manifest.name = name;
  r.manifest.glyph = glyph;
  r.manifest.color = color;
  r.manifest.version = CARDOS_VERSION;
  r.manifest.author = "CardOS Team";
  r.manifest.category = category;
  r.manifest.type = "native";
  r.manifest.entry = "";
  r.manifest.summary = summary;
  r.manifest.apiVersion = CARDOS_API_VERSION;
  r.manifest.permissions = CardApp::PERM_NONE;
  r.appDir = String(DIR_APPS) + "/" + id;
  r.isNative = true;
  r.hidden = false;
  r.factory = factory;
  _all.push_back(r);
}

void AppRegistry::syncNativeManifest(const RegisteredApp& app) {
  fs::FS* fs = STO.defaultFs();
  if (!fs) return;
  String mPath = app.appDir + "/manifest.json";
  if (fs->exists(mPath.c_str())) {
    String cur = STO.readFile(fs, mPath, 1024);
    if (cur.indexOf("\"" CARDOS_VERSION "\"") >= 0) return; // deja a jour
  }
  std::string json = CardApp::serializeManifestJson(app.manifest);
  STO.writeFile(fs, mPath, String(json.c_str()));
}

void AppRegistry::begin() {
  _all.clear();
  // 19 apps systeme historiques + 4 apps ecosysteme .capp
  registerNative("files",         "Fichiers",   "F",  0x7AB7FF, "outil",   "Explorateur SD / LittleFS", createFilesApp);
  registerNative("notes",         "Notes",      "N",  0xF2C94C, "outil",   "Editeur texte rapide",      createNotesApp);
  registerNative("calc",          "Calcul",     "=",  0x6EE7B7, "outil",   "Calculatrice scientifique", createCalcApp);
  registerNative("clock",         "Horloge",    "H",  0xFF8E8A, "outil",   "Heure, chrono, minuteurs",  createClockApp);
  registerNative("nettools",      "Reseau",     "#",  0x93C5FD, "reseau",  "Ping, DNS, infos IP",       createNetToolsApp);
  registerNative("ble",           "Bluetooth",  "B",  0x60A5FA, "reseau",  "Scan BLE et clavier HID",   createBleApp);
  registerNative("security",      "Securite",   "S",  0xFF7B72, "reseau",  "Test force mot de passe",   createPentestApp);
  registerNative("ir",            "InfraRouge", "IR", 0xFFA782, "outil",   "Telecommande IR TX",        createIrApp);
  registerNative("audio",         "Audio",      "A",  0xC4B5FD, "media",   "Lecteur WAV, synthe, mic",  createAudioApp);
  registerNative("gpio",          "GPIO/I2C",   "G",  0x5EEAD4, "outil",   "Scanner I2C et broches",    createGpioApp);
  registerNative("ebook",         "E-Book",     "E",  0xD6C2B8, "media",   "Lecteur texte / livres",    createEbookApp);
  registerNative("snake",         "Snake",      "Sn", 0x86EFAC, "jeu",     "Snake classique fluide",    createSnakeApp);
  registerNative("tetris",        "Tetris",     "T",  0xE879F9, "jeu",     "Tetris retro Material",     createTetrisApp);
  registerNative("flappy",        "Flappy",     "Fl", 0xFDE047, "jeu",     "Flappy Bird equilibre",     createFlappyApp);
  registerNative("geodash",       "GeoDash",    "GD", 0x38BDF8, "jeu",     "Runner rythmique neon",     createGeoDashApp);
  registerNative("game2048",      "2048",       "48", 0xFDBA74, "jeu",     "Puzzle 2048 tactile",       createGame2048App);
  registerNative("chip8",         "CHIP-8",     "C8", 0x94A3B8, "jeu",     "Emulateur ROMs CHIP-8",     createChip8App);
  registerNative("app-manager",   "Apps",       "AM", 0x34D399, "systeme", "Gerer et exporter apps",    createAppManagerApp);
  registerNative("app-installer", "Installer",  "IN", 0xFBBF24, "systeme", "Installer .capp download",  createAppInstallerApp);
  registerNative("app-store",     "Store",      "ST", 0xA78BFA, "systeme", "Telecharger des .capp",     createAppStoreApp);
  registerNative("app-studio",    "Studio",     "<>", 0xFB7185, "outil",   "Creer ses apps CardScript", createAppStudioApp);
  registerNative("terminal",      "Terminal",   ">_", 0x38BDF8, "outil",   "Console systeme locale",    createTerminalApp);
  registerNative("converter",     "Convert",    "CV", 0xFBBF24, "outil",   "Unites & bases DEC/HEX/BIN",createConverterApp);
  registerNative("todo",          "Taches",     "TD", 0x4ADE80, "outil",   "Checklist persistante",     createTodoApp);
  registerNative("secvault",      "Coffre 2FA", "2F", 0xF59E0B, "reseau",  "MDP, TOTP, AES, Canaux",    createSecVaultApp);
  registerNative("audiolab",      "Audio Lab",  "AL", 0xA78BFA, "media",   "FFT, Accordeur, dB",        createAudioLabApp);
  registerNative("toolkit",       "QR & Morse", "QR", 0x2DD4BF, "outil",   "QR Code & Morse TX",        createToolkitApp);
  registerNative("netpro",        "Net Pro",    "NP", 0x60A5FA, "reseau",  "ESP-NOW, WoL, MQTT, Meteo", createNetProApp);
  registerNative("mines",         "Demineur",   "MN", 0xFB7185, "jeu",     "Demineur classique",        createMinesweeperApp);
  registerNative("breakout",      "CasseBr",    "CB", 0x34D399, "jeu",     "Casse-briques retro",       createBreakoutApp);
  registerNative("scores",        "Scores",     "SC", 0xFBBF24, "jeu",     "Tableau scores unifie",     createScoresApp);
  registerNative("cybernet",      "Cyber Net",  "CN", 0x38BDF8, "reseau",  "PCAP, Telnet, DNS, Ports",  createCyberNetApp);
  registerNative("hwdeck",        "HW Deck",    "HW", 0xFB923C, "outil",   "UART, Logic, CapBus, IMU",  createHwDeckApp);
  registerNative("cybersec",      "CryptoHEX",  "CX", 0xA78BFA, "secu",    "AES-GCM, Secrets, HEX",     createCyberSecApp);
  registerNative("codepad",       "CodePad",    "CP", 0x34D399, "dev",     "Editeur onglets + Run",     createCodePadApp);
  registerNative("deckinfo",      "Cyberdeck",  "CD", 0xF472B6, "systeme", "Thermique, Loadouts, BG",   createDeckInfoApp);
  registerNative("settings",      "Parametres", "*",  0xCBD5E1, "systeme", "Systeme, themes, store",    createSettingsApp);

  // Synchronise les manifests des apps systeme dans /cardos/application/<id>/
  for (auto& a : _all) syncNativeManifest(a);

  loadHidden();
  loadOrder();
  reload();
}

void AppRegistry::scanScriptApps() {
  fs::FS* fs = STO.defaultFs();
  if (!fs) return;
  auto entries = STO.list(fs, DIR_APPS);
  for (auto& e : entries) {
    if (!e.isDir) continue;
    String dir = String(DIR_APPS) + "/" + e.name;
    String mPath = dir + "/manifest.json";
    if (!fs->exists(mPath.c_str())) continue;
    String json = STO.readFile(fs, mPath, 4096);
    CardApp::AppManifest m;
    if (!CardApp::parseManifestJson(json.c_str(), json.length(), m)) continue;
    if (m.type != "script") continue;
    // Evite d'ecraser une app native du meme id
    bool exists = false;
    for (auto& a : _all) {
      if (a.manifest.id == m.id) { exists = true; break; }
    }
    if (exists) continue;
    RegisteredApp r;
    r.manifest = m;
    r.appDir = dir;
    r.isNative = false;
    r.hidden = isHidden(String(m.id.c_str()));
    r.factory = nullptr;
    _all.push_back(r);
  }
}

void AppRegistry::rebuildVisible() {
  _visible.clear();
  for (auto& a : _all) {
    if (!a.hidden) _visible.push_back(a);
  }
}

void AppRegistry::reload() {
  // Garde uniquement les apps natives puis rescane /cardos/application/
  std::vector<RegisteredApp> natives;
  for (auto& a : _all) {
    if (a.isNative) {
      a.hidden = isHidden(String(a.manifest.id.c_str()));
      natives.push_back(a);
    }
  }
  _all = natives;
  scanScriptApps();
  applyOrder();
  rebuildVisible();
}

const RegisteredApp* AppRegistry::findById(const String& id) const {
  for (auto& a : _all) {
    if (String(a.manifest.id.c_str()) == id) return &a;
  }
  return nullptr;
}

bool AppRegistry::isInstalled(const String& id) const {
  return findById(id) != nullptr;
}

String AppRegistry::installedVersion(const String& id) const {
  const RegisteredApp* a = findById(id);
  return a ? String(a->manifest.version.c_str()) : String("");
}

bool AppRegistry::uninstall(const String& id, String& outErr) {
  outErr = "";
  const RegisteredApp* a = findById(id);
  if (!a) { outErr = L3("App introuvable", "App not found", "App non trovata"); return false; }
  if (a->isNative) { outErr = L3("App systeme protegee", "Protected system app", "App di sistema protetta"); return false; }
  fs::FS* fs = STO.defaultFs();
  if (!fs) { outErr = L3("Stockage indisponible", "Storage unavailable", "Archivio non disponibile"); return false; }
  if (!STO.removeRecursive(fs, a->appDir)) {
    outErr = L3("Suppression echouee", "Delete failed", "Eliminazione fallita");
    return false;
  }
  reload();
  return true;
}

AppBase* AppRegistry::createInstance(const RegisteredApp& app) const {
  if (app.isNative && app.factory) return app.factory();
  if (!app.isNative) return createScriptApp(app.appDir, app.manifest);
  return nullptr;
}
