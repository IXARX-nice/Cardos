#include "apps/apps.h"
#include "config.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/logic3.h"
#include "core/cyberdeck.h"
#include "core/storage.h"
#include "core/wifi_mgr.h"
#include "core/audio.h"
#include <SD.h>
#include <WiFiClient.h>
#include <HTTPClient.h>
#include <esp_system.h>
#include <mbedtls/gcm.h>
#include <mbedtls/sha256.h>
#include <stdio.h>
#include <string.h>
#include <vector>

static void deriveKey256(const String& pass, uint8_t key[32]) {
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts_ret(&ctx, 0);
  mbedtls_sha256_update_ret(&ctx, (const uint8_t*)pass.c_str(), pass.length());
  mbedtls_sha256_finish_ret(&ctx, key);
  mbedtls_sha256_free(&ctx);
}

static bool gcmEncryptToSd(const char* path, const uint8_t* plain, size_t len, const String& pass) {
  uint8_t key[32];
  deriveKey256(pass, key);
  uint8_t iv[12];
  for (int i = 0; i < 12; i++) iv[i] = (uint8_t)(esp_random() & 0xFFu);
  std::vector<uint8_t> ct(len);
  uint8_t tag[16];
  mbedtls_gcm_context gcm;
  mbedtls_gcm_init(&gcm);
  int rc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256);
  if (rc == 0) {
    rc = mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, len, iv, 12,
                                   nullptr, 0, plain, ct.data(), 16, tag);
  }
  mbedtls_gcm_free(&gcm);
  memset(key, 0, sizeof(key));
  if (rc != 0) return false;
  File f = SD.open(path, FILE_WRITE);
  if (!f) return false;
  f.write((const uint8_t*)"GCM1", 4);
  f.write(iv, 12);
  f.write(tag, 16);
  if (len > 0) f.write(ct.data(), len);
  f.close();
  return true;
}

static bool gcmDecryptFromSd(const char* path, std::vector<uint8_t>& out, const String& pass) {
  out.clear();
  File f = SD.open(path, FILE_READ);
  if (!f) return false;
  size_t total = f.size();
  if (total < 32) { f.close(); return false; }
  uint8_t hdr[32];
  if (f.read(hdr, 32) != 32 || memcmp(hdr, "GCM1", 4) != 0) { f.close(); return false; }
  size_t ctLen = total - 32;
  std::vector<uint8_t> ct(ctLen);
  if (ctLen > 0 && f.read(ct.data(), ctLen) != (int)ctLen) { f.close(); return false; }
  f.close();
  out.resize(ctLen);
  uint8_t key[32];
  deriveKey256(pass, key);
  mbedtls_gcm_context gcm;
  mbedtls_gcm_init(&gcm);
  int rc = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, 256);
  if (rc == 0) {
    rc = mbedtls_gcm_auth_decrypt(&gcm, ctLen, hdr + 4, 12, nullptr, 0,
                                  hdr + 16, 16, ct.data(), out.data());
  }
  mbedtls_gcm_free(&gcm);
  memset(key, 0, sizeof(key));
  if (rc != 0) { out.clear(); return false; }
  return true;
}

class CyberSecApp : public AppBase {
public:
  const char* title() const override { return "Crypto & HEX"; }
  bool wantsEsc() const override { return !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    _tab = 0;
    refreshFiles();
    draw();
  }

  void onExit() override { wipeSecrets(); }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      if (_prompt.update(in)) {
        if (!_prompt.cancelled && _prompt.value.length() > 0) handlePromptDone(_prompt.value);
        _promptMode = 0;
      }
      draw();
      return;
    }

    if (_secretsUnlocked && millis() - _lastSecretMs > 180000u) {
      wipeSecrets();
      toast(L3("Secrets purges (3m)", "Secrets wiped (3m)", "Segreti puliti (3m)"), 1800);
    }
    if (in.pTab) { _tab = (_tab + 1) % 4; AudioFX::tabSwitch(); }
    if (in.pShiftTab) { _tab = (_tab + 3) % 4; AudioFX::tabSwitch(); }

    if (_tab == 0) updateGcm(in);
    else if (_tab == 1) updateSecrets(in);
    else if (_tab == 2) updateHex(in);
    else updateSync(in);

    draw();
  }

private:
  int _tab = 0;
  TextPrompt _prompt;
  int _promptMode = 0;
  String _pendingEntry;

  std::vector<String> _files;
  int _sel = 0;
  String _gcmMsg;

  bool _secretsUnlocked = false;
  String _secretsPlain;
  uint32_t _lastSecretMs = 0;

  int _hexDirIdx = 0;
  std::vector<String> _hexList;
  int _hexSel = 0;
  bool _hexOpen = false;
  bool _stringsMode = false;
  uint32_t _hexOffset = 0;
  String _hexMagic;
  uint8_t _hexBuf[96];
  int _hexLen = 0;
  String _stringsText;

  String _syncUrl = "http://192.168.1.10:8080/notes/";
  String _syncMsg;

  void wipeSecrets() {
    for (size_t i = 0; i < _secretsPlain.length(); i++) _secretsPlain[i] = '\0';
    _secretsPlain = "";
    _secretsUnlocked = false;
  }

  void handlePromptDone(const String& val) {
    if (_promptMode == 1 && !_files.empty() && _sel < (int)_files.size()) {
      String full = String(DIR_NOTES) + "/" + _files[_sel];
      if (_files[_sel].endsWith(".gcm")) {
        std::vector<uint8_t> plain;
        if (gcmDecryptFromSd(full.c_str(), plain, val)) {
          String outP = full.substring(0, full.length() - 4);
          File wf = SD.open(outP.c_str(), FILE_WRITE);
          if (wf) { if (!plain.empty()) wf.write(plain.data(), plain.size()); wf.close(); }
          _gcmMsg = L3("Dechiffre + tag OK!", "Decrypted + tag OK!", "Decifrato + tag OK!");
          AudioFX::ok();
          refreshFiles();
        } else {
          _gcmMsg = L3("Cle/tag invalide!", "Bad key or tag!", "Chiave/tag errato!");
          AudioFX::err();
        }
      } else {
        String txt = STO.readFile(&SD, full, 8192);
        if (txt.length() > 0 && gcmEncryptToSd((full + ".gcm").c_str(), (const uint8_t*)txt.c_str(), txt.length(), val)) {
          _gcmMsg = L3("Chiffre AES-256-GCM", "Encrypted AES-GCM", "Cifrato AES-GCM");
          AudioFX::ok();
          refreshFiles();
        } else {
          _gcmMsg = L3("Echec GCM", "GCM failed", "Errore GCM");
          AudioFX::err();
        }
      }
    } else if (_promptMode == 2) {
      if (!SD.exists(FILE_SECRETS)) {
        String init = "proj1:ssh_key=/cardos/notes/id_ed25519\n";
        gcmEncryptToSd(FILE_SECRETS, (const uint8_t*)init.c_str(), init.length(), val);
        _secretsPlain = init;
        _secretsUnlocked = true;
        _lastSecretMs = millis();
        AudioFX::ok();
      } else {
        std::vector<uint8_t> plain;
        if (gcmDecryptFromSd(FILE_SECRETS, plain, val)) {
          _secretsPlain = "";
          for (uint8_t c : plain) _secretsPlain += (char)c;
          _secretsUnlocked = true;
          _lastSecretMs = millis();
          AudioFX::ok();
        } else {
          toast(L3("Cle invalide", "Bad key", "Chiave errata"), 1600);
          AudioFX::err();
        }
      }
    } else if (_promptMode == 3) {
      _pendingEntry = val;
      _promptMode = 4;
      _prompt.open(L3("Confirmer cle", "Confirm key", "Conferma chiave"), "", true, 32);
    } else if (_promptMode == 4) {
      _secretsPlain += _pendingEntry + "\n";
      _pendingEntry = "";
      gcmEncryptToSd(FILE_SECRETS, (const uint8_t*)_secretsPlain.c_str(), _secretsPlain.length(), val);
      _lastSecretMs = millis();
      AudioFX::ok();
    } else if (_promptMode == 5) {
      _syncUrl = val;
    }
  }

  void refreshFiles() {
    _files.clear();
    if (!STO.sdOk) return;
    auto items = STO.list(&SD, DIR_NOTES);
    for (auto& e : items) if (!e.isDir) _files.push_back(e.name);
    if (_sel >= (int)_files.size()) _sel = 0;
    refreshHexDir();
  }

  void refreshHexDir() {
    static const char* DIRS[4] = {DIR_NOTES, DIR_OTA, DIR_PCAP, DIR_DOWNLOAD};
    _hexList.clear();
    if (!STO.sdOk) return;
    auto items = STO.list(&SD, DIRS[_hexDirIdx & 3]);
    for (auto& e : items) if (!e.isDir) _hexList.push_back(String(DIRS[_hexDirIdx & 3]) + "/" + e.name);
    _hexSel = 0;
  }

  void loadHexSlice() {
    if (_hexSel >= (int)_hexList.size()) return;
    File f = SD.open(_hexList[_hexSel].c_str(), FILE_READ);
    if (!f) return;
    if (_hexOffset == 0) {
      uint8_t head[64];
      int hn = f.read(head, sizeof(head));
      _hexMagic = CardLogic3::detectMagic(head, hn > 0 ? (size_t)hn : 0);
      f.seek(0);
    }
    if (_stringsMode) {
      uint8_t tmp[512];
      f.seek(_hexOffset);
      int n = f.read(tmp, sizeof(tmp));
      char out[260];
      CardLogic3::extractStrings(tmp, n > 0 ? (size_t)n : 0, 4, out, sizeof(out));
      _stringsText = out;
    } else {
      f.seek(_hexOffset);
      _hexLen = f.read(_hexBuf, 64);
      if (_hexLen < 0) _hexLen = 0;
    }
    f.close();
  }

  void updateGcm(const InputState& in) {
    if (_files.empty()) return;
    if (in.pUp && _sel > 0) { _sel--; AudioFX::navTick(); }
    if (in.pDown && _sel + 1 < (int)_files.size()) { _sel++; AudioFX::navTick(); }
    String full = String(DIR_NOTES) + "/" + _files[_sel];
    if (in.pressed('h')) {
      uint32_t sz = 0;
      String hx = OtaVerify::computeSdSha256(full.c_str(), &sz);
      if (hx.length() == 64) {
        STO.writeFile(&SD, full + ".sha256", hx + "  " + _files[_sel] + "\n");
        _gcmMsg = "SHA256: " + hx.substring(0, 12) + "...";
        AudioFX::ok();
      }
    }
    if (in.pEnter) {
      _promptMode = 1;
      _prompt.open(L3("Mot de passe GCM", "GCM password", "Password GCM"), "", true, 32);
    }
  }

  void updateSecrets(const InputState& in) {
    if (in.pEnter && !_secretsUnlocked) {
      _promptMode = 2;
      _prompt.open(L3("Cle coffre projets", "Project vault key", "Chiave progetti"), "", true, 32);
    } else if (_secretsUnlocked) {
      if (in.pressed('a')) {
        _promptMode = 3;
        _prompt.open(L3("Ajouter projet:val", "Add project:val", "Aggiungi proj:val"), "", false, 48);
      }
      if (in.pressed('w')) { wipeSecrets(); AudioFX::back(); }
    }
  }

  void updateHex(const InputState& in) {
    if (!_hexOpen) {
      if (in.pLeft) { _hexDirIdx = (_hexDirIdx + 3) % 4; refreshHexDir(); AudioFX::navTick(); }
      if (in.pRight) { _hexDirIdx = (_hexDirIdx + 1) % 4; refreshHexDir(); AudioFX::navTick(); }
      if (in.pUp && _hexSel > 0) { _hexSel--; AudioFX::navTick(); }
      if (in.pDown && _hexSel + 1 < (int)_hexList.size()) { _hexSel++; AudioFX::navTick(); }
      if (in.pEnter && !_hexList.empty()) {
        _hexOpen = true;
        _stringsMode = false;
        _hexOffset = 0;
        loadHexSlice();
        AudioFX::ok();
      }
    } else {
      if (in.pBackspace) { _hexOpen = false; AudioFX::back(); return; }
      if (in.pressed('s')) { _stringsMode = !_stringsMode; loadHexSlice(); AudioFX::click(); }
      if (in.pDown) { _hexOffset += _stringsMode ? 256 : 64; loadHexSlice(); AudioFX::navTick(); }
      if (in.pUp && _hexOffset >= (_stringsMode ? 256u : 64u)) { _hexOffset -= _stringsMode ? 256u : 64u; loadHexSlice(); AudioFX::navTick(); }
    }
  }

  void updateSync(const InputState& in) {
    if (in.pressed('u')) {
      _promptMode = 5;
      _prompt.open("WebDAV/HTTP URL", _syncUrl, false, 72);
    }
    if (in.pEnter) {
      if (!WIFI_MGR.isConnected()) { toast(L3("Wi-Fi requis", "Wi-Fi required", "Wi-Fi richiesto"), 1500); return; }
      int pushed = 0;
      auto items = STO.list(&SD, DIR_NOTES);
      HTTPClient http;
      for (auto& e : items) {
        if (e.isDir || e.size > 8192) continue;
        String body = STO.readFile(&SD, String(DIR_NOTES) + "/" + e.name, 8192);
        if (!body.length()) continue;
        String target = _syncUrl;
        if (!target.endsWith("/")) target += "/";
        target += e.name;
        if (http.begin(target)) {
          http.setTimeout(2500);
          int code = http.PUT(body);
          http.end();
          if (code >= 200 && code < 300) pushed++;
        }
        if (pushed >= 4) break;
      }
      _syncMsg = String(L3("Sync HTTP PUT: ", "HTTP PUT synced: ", "Sync HTTP PUT: ")) + String(pushed);
      AudioFX::notify();
    }
  }

  void draw() {
    const Theme& t = th();
    clearBg();
    const char* tabs[4] = {"GCM", L3("Secrets", "Secrets", "Segreti"), "HEX", "Sync"};
    drawTabBar(tabs, 4, _tab);
    int y = CONTENT_Y + 20;

    if (_tab == 0) {
      CANVAS->setFont(&fonts::Font0);
      int start = (_sel >= 4) ? (_sel - 3) : 0;
      for (int i = 0; i < 4 && start + i < (int)_files.size(); i++) {
        int idx = start + i;
        bool isS = (idx == _sel);
        if (isS) CANVAS->fillRoundRect(6, y + i * 13, scrW() - 12, 12, 4, t.primaryContainer);
        CANVAS->setTextColor(isS ? t.onPrimaryContainer : t.text);
        char b[36];
        truncateText(_files[idx].c_str(), scrW() - 20, b, sizeof(b));
        CANVAS->drawString(b, 10, y + i * 13 + 2);
      }
      if (_gcmMsg.length()) {
        CANVAS->setTextColor(t.ok);
        CANVAS->drawString(_gcmMsg, 8, y + 56);
      }
      drawFooterBar(L3("ENT:GCM  H:SHA256  Tab:Ong.", "ENT:GCM  H:SHA256  Tab:Tab", "ENT:GCM  H:SHA256  Tab:Sch."));
    } else if (_tab == 1) {
      CANVAS->setFont(&fonts::Font0);
      if (!_secretsUnlocked) {
        cardOutlined(8, y + 6, scrW() - 16, 44, t.surfaceContainer, t.outlineVariant, Shape::CARD);
        CANVAS->setTextColor(t.text);
        CANVAS->drawString(L3("Coffre projets AES-256-GCM", "AES-256-GCM project vault", "Vault progetti AES-256-GCM"), 14, y + 16);
        CANVAS->setTextColor(t.sub);
        CANVAS->drawString(L3("Auto-purge RAM apres 3 min", "Auto RAM wipe after 3 min", "Pulizia RAM dopo 3 min"), 14, y + 30);
        drawFooterBar(L3("ENT:Deverrouiller", "ENT:Unlock", "ENT:Sblocca"));
      } else {
        int sy = y, p = 0;
        for (int ln = 0; ln < 5 && p < (int)_secretsPlain.length(); ln++) {
          int nl = _secretsPlain.indexOf('\n', p);
          String s = (nl < 0) ? _secretsPlain.substring(p) : _secretsPlain.substring(p, nl);
          CANVAS->setTextColor(t.text);
          CANVAS->drawString(s.substring(0, 36), 8, sy);
          sy += 11;
          if (nl < 0) break;
          p = nl + 1;
        }
        drawFooterBar(L3("A:Ajouter  W:Verrouiller", "A:Add  W:Wipe/Lock", "A:Aggiungi  W:Blocca"));
      }
    } else if (_tab == 2) {
      CANVAS->setFont(&fonts::Font0);
      if (!_hexOpen) {
        static const char* DNM[4] = {"notes", "ota", "pcap", "download"};
        CANVAS->setTextColor(t.primary);
        CANVAS->drawString(String("/cardos/") + DNM[_hexDirIdx & 3] + "/", 8, y);
        int sy = y + 12;
        int start = (_hexSel >= 4) ? (_hexSel - 3) : 0;
        for (int i = 0; i < 4 && start + i < (int)_hexList.size(); i++) {
          int idx = start + i;
          bool isS = (idx == _hexSel);
          if (isS) CANVAS->fillRoundRect(6, sy + i * 12, scrW() - 12, 11, 3, t.primaryContainer);
          CANVAS->setTextColor(isS ? t.onPrimaryContainer : t.text);
          String bn = _hexList[idx].substring(_hexList[idx].lastIndexOf('/') + 1);
          CANVAS->drawString(bn.substring(0, 34), 10, sy + i * 12 + 2);
        }
        drawFooterBar(L3("G/D:Dossier  ENT:Inspecter", "L/R:Dir  ENT:Inspect", "S/D:Cart.  ENT:Ispez."));
      } else {
        CANVAS->setTextColor(t.primary);
        char hdr[44];
        snprintf(hdr, sizeof(hdr), "[%s] @%04lX %s", _hexMagic.c_str(), (unsigned long)_hexOffset,
                 _stringsMode ? "STR" : "HEX");
        CANVAS->drawString(hdr, 6, y);
        if (_stringsMode) {
          int sy = y + 11, p = 0;
          for (int ln = 0; ln < 5 && p < (int)_stringsText.length(); ln++) {
            int nl = _stringsText.indexOf('\n', p);
            String s = (nl < 0) ? _stringsText.substring(p) : _stringsText.substring(p, nl);
            CANVAS->setTextColor(t.text);
            CANVAS->drawString(s.substring(0, 37), 6, sy);
            sy += 10;
            if (nl < 0) break;
            p = nl + 1;
          }
        } else {
          for (int r = 0; r < 5 && r * 8 < _hexLen; r++) {
            char line[48];
            int p = 0;
            for (int c = 0; c < 8 && r * 8 + c < _hexLen; c++) {
              p += snprintf(line + p, sizeof(line) - p, "%02X ", _hexBuf[r * 8 + c]);
            }
            while (p < 24) line[p++] = ' ';
            for (int c = 0; c < 8 && r * 8 + c < _hexLen; c++) {
              uint8_t ch = _hexBuf[r * 8 + c];
              line[p++] = (ch >= 32 && ch < 127) ? (char)ch : '.';
            }
            line[p] = '\0';
            CANVAS->setTextColor(t.text);
            CANVAS->drawString(line, 6, y + 11 + r * 10);
          }
        }
        drawFooterBar(L3("H/B:Scroll S:Strings DEL:Ret", "U/D:Scroll S:Strings DEL:Back", "S/G:Scroll S:Strings DEL:Ind"));
      }
    } else {
      cardOutlined(6, y, scrW() - 12, 46, t.surfaceContainer, t.outlineVariant, Shape::CARD);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.text);
      CANVAS->drawString(L3("Sync HTTP/WebDAV (notes)", "HTTP/WebDAV sync (notes)", "Sync HTTP/WebDAV (notes)"), 12, y + 8);
      CANVAS->setTextColor(t.primary);
      CANVAS->drawString(_syncUrl.substring(0, 33), 12, y + 21);
      CANVAS->setTextColor(t.ok);
      CANVAS->drawString(_syncMsg, 12, y + 34);
      drawFooterBar(L3("ENT:Push  U:URL", "ENT:Push  U:URL", "ENT:Push  U:URL"));
    }

    if (_prompt.active) _prompt.draw();
  }
};

AppBase* createCyberSecApp() { return new CyberSecApp(); }
