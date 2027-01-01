#include "core/extras.h"
#include "config.h"
#include "core/storage.h"
#include "core/system.h"
#include "core/wifi_mgr.h"
#include "core/i18n.h"
#include <SD.h>
#include <esp_system.h>
#include <mbedtls/sha256.h>

// -------------------- Clipboard --------------------
namespace Clipboard {
  static const int CAP = 5;
  static String s_buf[CAP];
  static int s_count = 0;

  void push(const String& text) {
    if (text.length() == 0) return;
    // Evite doublon exact en tete
    if (s_count > 0 && s_buf[0] == text) return;
    int lim = (s_count < CAP) ? s_count : CAP - 1;
    for (int i = lim; i > 0; i--) s_buf[i] = s_buf[i - 1];
    s_buf[0] = text.substring(0, 128);
    if (s_count < CAP) s_count++;
  }
  int count() { return s_count; }
  String get(int idx) { return (idx >= 0 && idx < s_count) ? s_buf[idx] : String(""); }
  String latest() { return s_count > 0 ? s_buf[0] : String(""); }
}

// -------------------- ScoreMgr --------------------
namespace ScoreMgr {
  static const char* GAMES[] = {"snake", "tetris", "flappy", "geodash", "2048", "mines", "breakout"};
  static const int NGAMES = 7;

  static int parseScoreKey(const String& json, const char* key) {
    String pat = String("\"") + key + "\":";
    int k = json.indexOf(pat);
    if (k < 0) return 0;
    int p = k + pat.length();
    while (p < (int)json.length() && (json[p] == ' ' || json[p] == '\t')) p++;
    return atoi(json.c_str() + p);
  }

  std::vector<Entry> loadAll() {
    std::vector<Entry> out;
    String raw = STO.sdOk ? STO.readFile(&SD, FILE_SCORES, 2048) : String("");
    for (int i = 0; i < NGAMES; i++) {
      out.push_back({GAMES[i], parseScoreKey(raw, GAMES[i])});
    }
    return out;
  }

  int getBest(const char* gameId) {
    if (!STO.sdOk || !gameId) return 0;
    String raw = STO.readFile(&SD, FILE_SCORES, 2048);
    return parseScoreKey(raw, gameId);
  }

  void submit(const char* gameId, int score) {
    if (!STO.sdOk || !gameId || score <= 0) return;
    auto all = loadAll();
    bool changed = false;
    bool found = false;
    for (auto& e : all) {
      if (e.game == gameId) {
        found = true;
        if (score > e.best) { e.best = score; changed = true; }
      }
    }
    if (!found) { all.push_back({gameId, score}); changed = true; }
    if (!changed) return;
    String j = "{\n";
    for (size_t i = 0; i < all.size(); i++) {
      j += "  \"" + all[i].game + "\": " + String(all[i].best);
      if (i + 1 < all.size()) j += ",";
      j += "\n";
    }
    j += "}\n";
    SD.mkdir(DIR_SYSTEM);
    STO.writeFile(&SD, FILE_SCORES, j);
  }
}

// -------------------- BootLog --------------------
namespace BootLog {
  static const char* resetName(esp_reset_reason_t r) {
    switch (r) {
      case ESP_RST_POWERON:  return "POWERON";
      case ESP_RST_SW:       return "SW_RESET";
      case ESP_RST_PANIC:    return "PANIC/GURU";
      case ESP_RST_INT_WDT:  return "INT_WDT";
      case ESP_RST_TASK_WDT: return "TASK_WDT";
      case ESP_RST_WDT:      return "WDT";
      case ESP_RST_BROWNOUT: return "BROWNOUT";
      case ESP_RST_DEEPSLEEP:return "DEEPSLEEP";
      default:               return "OTHER";
    }
  }

  void recordBoot() {
    if (!STO.sdOk) return;
    SD.mkdir(DIR_SYSTEM);
    String cur = STO.readFile(&SD, FILE_BOOTLOG, 8192);
    if (cur.length() > 6500) cur = cur.substring(cur.length() - 4000);
    char line[96];
    snprintf(line, sizeof(line), "v%s | %s | heap=%u min=%u\n",
             CARDOS_VERSION,
             resetName(esp_reset_reason()),
             (unsigned)ESP.getFreeHeap(),
             (unsigned)ESP.getMinFreeHeap());
    cur += line;
    STO.writeFile(&SD, FILE_BOOTLOG, cur);
  }

  String readTail(size_t maxChars) {
    if (!STO.sdOk) return "";
    String raw = STO.readFile(&SD, FILE_BOOTLOG, 8192);
    if (raw.length() > maxChars) raw = raw.substring(raw.length() - maxChars);
    return raw;
  }

  void clear() {
    if (STO.sdOk) SD.remove(FILE_BOOTLOG);
  }
}

// -------------------- PinLock (SHA-256 sale) --------------------
namespace PinLock {
  static const char* SALT = "CardOSv2PIN#";

  static String hashPin(const char* pin4) {
    String in = String(SALT) + String(pin4 ? pin4 : "");
    uint8_t digest[32];
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts_ret(&ctx, 0);
    mbedtls_sha256_update_ret(&ctx, (const uint8_t*)in.c_str(), in.length());
    mbedtls_sha256_finish_ret(&ctx, digest);
    mbedtls_sha256_free(&ctx);
    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", digest[i]);
    hex[64] = '\0';
    return String(hex);
  }

  bool isSet() {
    return STO.sdOk && SD.exists(FILE_PINHASH);
  }

  bool setPin(const char* pin4) {
    if (!STO.sdOk || !pin4 || strlen(pin4) < 4) return false;
    SD.mkdir(DIR_SYSTEM);
    return STO.writeFile(&SD, FILE_PINHASH, hashPin(pin4));
  }

  void clearPin() {
    if (STO.sdOk) SD.remove(FILE_PINHASH);
  }

  bool verify(const char* pin4) {
    if (!isSet()) return true;
    String saved = STO.readFile(&SD, FILE_PINHASH, 128);
    saved.trim();
    return saved == hashPin(pin4);
  }
}

// -------------------- FavMgr --------------------
namespace FavMgr {
  void load(String out[MAX_FAVS]) {
    for (int i = 0; i < MAX_FAVS; i++) out[i] = "";
    if (!STO.sdOk || !SD.exists(FILE_FAVS)) {
      out[0] = "files";
      out[1] = "audio";
      out[2] = "nettools";
      out[3] = "settings";
      return;
    }
    String raw = STO.readFile(&SD, FILE_FAVS, 512);
    int idx = 0, pos = 0;
    while (pos < (int)raw.length() && idx < MAX_FAVS) {
      int nl = raw.indexOf('\n', pos);
      String line = (nl < 0) ? raw.substring(pos) : raw.substring(pos, nl);
      line.trim();
      if (line.length()) out[idx++] = line;
      if (nl < 0) break;
      pos = nl + 1;
    }
  }

  void save(const String favs[MAX_FAVS]) {
    if (!STO.sdOk) return;
    SD.mkdir(DIR_SYSTEM);
    String out;
    for (int i = 0; i < MAX_FAVS; i++) {
      if (favs[i].length()) out += favs[i] + "\n";
    }
    STO.writeFile(&SD, FILE_FAVS, out);
  }

  bool isFav(const String& appId) {
    String favs[MAX_FAVS];
    load(favs);
    for (int i = 0; i < MAX_FAVS; i++) if (favs[i] == appId) return true;
    return false;
  }

  bool toggle(const String& appId) {
    String favs[MAX_FAVS];
    load(favs);
    for (int i = 0; i < MAX_FAVS; i++) {
      if (favs[i] == appId) {
        for (int j = i; j < MAX_FAVS - 1; j++) favs[j] = favs[j + 1];
        favs[MAX_FAVS - 1] = "";
        save(favs);
        return false;
      }
    }
    for (int i = 0; i < MAX_FAVS; i++) {
      if (favs[i].length() == 0) {
        favs[i] = appId;
        save(favs);
        return true;
      }
    }
    favs[MAX_FAVS - 1] = appId;
    save(favs);
    return true;
  }
}

// -------------------- BackupMgr --------------------
namespace BackupMgr {
  static int jInt(const String& j, const char* key, int defVal) {
    String pat = String("\"") + key + "\":";
    int k = j.indexOf(pat);
    if (k < 0) return defVal;
    return atoi(j.c_str() + k + pat.length());
  }

  bool exportAll(String& outErr) {
    if (!STO.sdOk) { outErr = L3("SD absente", "SD missing", "SD assente"); return false; }
    SD.mkdir(DIR_SYSTEM);
    String wifi = STO.readFile(&SD, DIR_SYSTEM "/wifi.txt", 4096);
    wifi.replace("\\", "\\\\"); wifi.replace("\"", "\\\""); wifi.replace("\n", "\\n"); wifi.replace("\r", "");
    String favs = STO.readFile(&SD, FILE_FAVS, 512);
    favs.replace("\"", ""); favs.replace("\n", ","); favs.replace("\r", "");
    String ord = STO.readFile(&SD, DIR_SYSTEM "/app_order.txt", 1024);
    ord.replace("\"", ""); ord.replace("\n", ","); ord.replace("\r", "");

    String j = "{\n";
    j += "  \"version\": \"" CARDOS_VERSION "\",\n";
    j += "  \"theme\": " + String((int)SYS.s.theme) + ",\n";
    j += "  \"m3style\": " + String((int)SYS.s.m3Style) + ",\n";
    j += "  \"bright\": " + String((int)SYS.s.brightness) + ",\n";
    j += "  \"vol\": " + String((int)SYS.s.volume) + ",\n";
    j += "  \"lang\": " + String((int)SYS.s.lang) + ",\n";
    j += "  \"dim\": " + String((int)SYS.s.dimTimeoutSec) + ",\n";
    j += "  \"dnd\": " + String(SYS.s.dnd ? 1 : 0) + ",\n";
    j += "  \"pwr\": " + String((int)SYS.s.powerProfile) + ",\n";
    j += "  \"tz\": " + String((int)SYS.s.tzIndex) + ",\n";
    j += "  \"favs\": \"" + favs + "\",\n";
    j += "  \"order\": \"" + ord + "\",\n";
    j += "  \"wifi\": \"" + wifi + "\"\n";
    j += "}\n";
    if (!STO.writeFile(&SD, FILE_BACKUP, j)) {
      outErr = L3("Ecriture KO", "Write failed", "Scrittura fallita");
      return false;
    }
    return true;
  }

  static String jStr(const String& j, const char* key) {
    String pat = String("\"") + key + "\": \"";
    int k = j.indexOf(pat);
    if (k < 0) return "";
    int p = k + pat.length();
    String out;
    while (p < (int)j.length() && j[p] != '"') {
      if (j[p] == '\\' && p + 1 < (int)j.length()) {
        char n = j[++p];
        if (n == 'n') out += '\n';
        else out += n;
      } else {
        out += j[p];
      }
      p++;
    }
    return out;
  }

  bool importAll(String& outErr) {
    if (!STO.sdOk || !SD.exists(FILE_BACKUP)) {
      outErr = L3("backup.json absent", "backup.json missing", "backup.json assente");
      return false;
    }
    String j = STO.readFile(&SD, FILE_BACKUP, 8192);
    if (j.length() < 10) { outErr = L3("Backup invalide", "Invalid backup", "Backup invalido"); return false; }

    SYS.s.theme = (uint8_t)jInt(j, "theme", SYS.s.theme);
    SYS.s.m3Style = (uint8_t)jInt(j, "m3style", SYS.s.m3Style);
    SYS.s.brightness = (uint8_t)jInt(j, "bright", SYS.s.brightness);
    SYS.s.volume = (uint8_t)jInt(j, "vol", SYS.s.volume);
    SYS.setLang((Lang)(jInt(j, "lang", SYS.s.lang) % (int)Lang::COUNT), false);
    SYS.s.dimTimeoutSec = (uint8_t)jInt(j, "dim", SYS.s.dimTimeoutSec);
    SYS.s.dnd = jInt(j, "dnd", 0) != 0;
    SYS.s.powerProfile = (uint8_t)jInt(j, "pwr", 2);
    SYS.s.tzIndex = (uint8_t)jInt(j, "tz", 1);
    SYS.applyPowerProfile();
    SYS.applyTimezone();
    SYS.applyBrightness();
    SYS.rebuildTheme();
    SYS.save();

    String wifi = jStr(j, "wifi");
    if (wifi.length()) { STO.writeFile(&SD, DIR_SYSTEM "/wifi.txt", wifi); WIFI_MGR.loadSaved(); }
    String favs = jStr(j, "favs");
    if (favs.length()) { favs.replace(",", "\n"); STO.writeFile(&SD, FILE_FAVS, favs); }
    String ord = jStr(j, "order");
    if (ord.length()) { ord.replace(",", "\n"); STO.writeFile(&SD, DIR_SYSTEM "/app_order.txt", ord); }
    return true;
  }
}
