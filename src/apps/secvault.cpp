#include "apps/apps.h"
#include "core/ui.h"
#include "core/i18n.h"
#include "core/logic2.h"
#include "core/extras.h"
#include "core/storage.h"
#include "core/audio.h"
#include "core/system.h"
#include <SD.h>
#include <WiFi.h>
#include <esp_system.h>
#include <mbedtls/md.h>
#include <mbedtls/aes.h>
#include <mbedtls/sha256.h>
#include <time.h>
#include <stdio.h>
#include <vector>

struct TotpEntry {
  String label;
  String secret;
};

static uint32_t computeTotp(const String& b32Secret, uint64_t counter) {
  uint8_t key[64];
  size_t klen = CardLogic2::base32Decode(b32Secret.c_str(), key, sizeof(key));
  if (klen == 0) return 0;
  uint8_t msg[8];
  for (int i = 7; i >= 0; i--) { msg[i] = (uint8_t)(counter & 0xFFu); counter >>= 8; }
  uint8_t hmac[20];
  const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);
  mbedtls_md_hmac(md, key, klen, msg, 8, hmac);
  int off = hmac[19] & 0x0F;
  uint32_t bin = ((uint32_t)(hmac[off] & 0x7F) << 24) |
                 ((uint32_t)hmac[off + 1] << 16) |
                 ((uint32_t)hmac[off + 2] << 8) |
                 ((uint32_t)hmac[off + 3]);
  return bin % 1000000u;
}

static bool aesCryptFile(const String& inPath, const String& outPath, const String& pass, bool encrypt) {
  File fi = SD.open(inPath.c_str(), FILE_READ);
  if (!fi) return false;
  size_t sz = fi.size();
  if (sz == 0 || sz > 32768) { fi.close(); return false; }
  uint8_t* inBuf = (uint8_t*)malloc(sz + 16);
  if (!inBuf) { fi.close(); return false; }
  fi.read(inBuf, sz);
  fi.close();

  uint8_t key[32];
  mbedtls_sha256_context sctx;
  mbedtls_sha256_init(&sctx);
  mbedtls_sha256_starts_ret(&sctx, 0);
  mbedtls_sha256_update_ret(&sctx, (const uint8_t*)pass.c_str(), pass.length());
  mbedtls_sha256_finish_ret(&sctx, key);
  mbedtls_sha256_free(&sctx);

  mbedtls_aes_context aes;
  mbedtls_aes_init(&aes);
  bool ok = false;

  if (encrypt) {
    uint8_t iv[16];
    for (int i = 0; i < 4; i++) {
      uint32_t r = esp_random();
      memcpy(iv + i * 4, &r, 4);
    }
    uint8_t pad = (uint8_t)(16 - (sz % 16));
    size_t outLen = sz + pad;
    memset(inBuf + sz, pad, pad);
    uint8_t* outBuf = (uint8_t*)malloc(outLen);
    if (outBuf) {
      uint8_t ivWork[16];
      memcpy(ivWork, iv, 16);
      mbedtls_aes_setkey_enc(&aes, key, 256);
      mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_ENCRYPT, outLen, ivWork, inBuf, outBuf);
      File fo = SD.open(outPath.c_str(), FILE_WRITE);
      if (fo) {
        fo.write(iv, 16);
        fo.write(outBuf, outLen);
        fo.close();
        ok = true;
      }
      free(outBuf);
    }
  } else {
    if (sz >= 32 && ((sz - 16) % 16) == 0) {
      uint8_t iv[16];
      memcpy(iv, inBuf, 16);
      size_t encLen = sz - 16;
      uint8_t* outBuf = (uint8_t*)malloc(encLen);
      if (outBuf) {
        mbedtls_aes_setkey_dec(&aes, key, 256);
        mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_DECRYPT, encLen, iv, inBuf + 16, outBuf);
        uint8_t pad = outBuf[encLen - 1];
        if (pad >= 1 && pad <= 16 && pad <= encLen) {
          File fo = SD.open(outPath.c_str(), FILE_WRITE);
          if (fo) {
            fo.write(outBuf, encLen - pad);
            fo.close();
            ok = true;
          }
        }
        free(outBuf);
      }
    }
  }
  mbedtls_aes_free(&aes);
  free(inBuf);
  return ok;
}

class SecVaultApp : public AppBase {
public:
  const char* title() const override { return L3("Coffre 2FA", "2FA Vault", "Cassaf. 2FA"); }
  bool wantsEsc() const override { return !_prompt.active; }
  bool wantsTextInput() const override { return _prompt.active; }

  void onEnter() override {
    _tab = 0; _sel = 0; _scroll = 0;
    _pwLen = 16; _pwSym = true;
    generatePw();
    loadTotp();
    reloadNotes();
    memset(_chCount, 0, sizeof(_chCount));
    memset(_chPeak, -100, sizeof(_chPeak));
  }

  void onUpdate(const InputState& in) override {
    if (_prompt.active) {
      if (_prompt.update(in) && !_prompt.cancelled) {
        String v = _prompt.value; v.trim();
        if (_promptKind == 1 && v.length() > 0) {
          _pendingTotpLabel = v;
          _promptKind = 2;
          _prompt.open(L3("Secret Base32", "Base32 Secret", "Segreto Base32"), "", false, 64);
          return;
        } else if (_promptKind == 2 && v.length() > 4) {
          _totp.push_back({_pendingTotpLabel, v});
          saveTotp();
          toast(L3("Compte 2FA ajoute", "2FA account added", "Account 2FA aggiunto"));
          AudioFX::ok();
        } else if (_promptKind == 3 && v.length() > 0) {
          runAesOnSelected(v);
        }
      }
      draw();
      _prompt.draw();
      return;
    }

    if (in.pTab || in.pShiftTab) {
      _tab = (_tab + (in.pTab ? 1 : 3)) % 4;
      _sel = 0; _scroll = 0;
      AudioFX::tabSwitch();
    }

    if (_tab == 0) { // MDP Gen
      if (in.pEnter || in.pressed('r')) { generatePw(); AudioFX::ok(); }
      if (in.pRight && _pwLen < 24) { _pwLen += 2; generatePw(); AudioFX::navTick(); }
      if (in.pLeft && _pwLen > 8) { _pwLen -= 2; generatePw(); AudioFX::navTick(); }
      if (in.pressed('s')) { _pwSym = !_pwSym; generatePw(); AudioFX::click(); }
      if (in.pressed('c')) { Clipboard::push(_genPw); toast(L3("Copie !", "Copied!", "Copiato!")); AudioFX::ok(); }
    } else if (_tab == 1) { // TOTP
      if (in.pDown && _sel + 1 < (int)_totp.size()) { _sel++; AudioFX::navTick(); }
      if (in.pUp && _sel > 0) { _sel--; AudioFX::navTick(); }
      if (in.pressed('n')) { _promptKind = 1; _prompt.open(L3("Nom du compte", "Account name", "Nome account"), "", false, 20); }
      if (in.pDel && !_totp.empty()) {
        _totp.erase(_totp.begin() + _sel);
        if (_sel >= (int)_totp.size() && _sel > 0) _sel--;
        saveTotp();
        toast(L3("Supprime", "Deleted", "Eliminato"));
        AudioFX::back();
      }
    } else if (_tab == 2) { // AES Vault
      if (in.pDown && _sel + 1 < (int)_notes.size()) { _sel++; AudioFX::navTick(); }
      if (in.pUp && _sel > 0) { _sel--; AudioFX::navTick(); }
      if (in.pressed('r')) { reloadNotes(); AudioFX::click(); }
      if (in.pEnter && !_notes.empty()) {
        _promptKind = 3;
        _prompt.open(L3("Mot de passe AES", "AES Password", "Password AES"), "", true, 32);
      }
    } else if (_tab == 3) { // Wi-Fi Channels 1-14
      if (in.pEnter || in.pressed('r')) { scanChannels(); }
    }
    draw();
  }

private:
  int _tab = 0, _sel = 0, _scroll = 0;
  int _pwLen = 16;
  bool _pwSym = true;
  String _genPw;
  std::vector<TotpEntry> _totp;
  std::vector<String> _notes;
  int _chCount[15];
  int _chPeak[15];
  bool _chScanned = false;
  TextPrompt _prompt;
  int _promptKind = 0;
  String _pendingTotpLabel;

  void generatePw() {
    static const char* BASE = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    static const char* SYM  = "!@#$%^&*_-+=?";
    String pool = BASE;
    if (_pwSym) pool += SYM;
    _genPw = "";
    for (int i = 0; i < _pwLen; i++) {
      _genPw += pool[esp_random() % pool.length()];
    }
  }

  void loadTotp() {
    _totp.clear();
    if (!STO.sdOk || !SD.exists(FILE_TOTP)) return;
    String raw = STO.readFile(&SD, FILE_TOTP, 4096);
    int pos = 0;
    while (pos < (int)raw.length()) {
      int nl = raw.indexOf('\n', pos);
      String ln = (nl < 0) ? raw.substring(pos) : raw.substring(pos, nl);
      ln.trim();
      int tab = ln.indexOf('\t');
      if (tab > 0) _totp.push_back({ln.substring(0, tab), ln.substring(tab + 1)});
      if (nl < 0) break;
      pos = nl + 1;
    }
  }

  void saveTotp() {
    if (!STO.sdOk) return;
    SD.mkdir(DIR_SYSTEM);
    String out;
    for (auto& e : _totp) out += e.label + "\t" + e.secret + "\n";
    STO.writeFile(&SD, FILE_TOTP, out);
  }

  void reloadNotes() {
    _notes.clear();
    if (!STO.sdOk) return;
    auto all = STO.list(&SD, DIR_NOTES);
    for (auto& e : all) {
      if (!e.isDir && (STO.hasExt(e.name, ".txt") || STO.hasExt(e.name, ".enc"))) _notes.push_back(e.name);
    }
  }

  void runAesOnSelected(const String& pass) {
    if (_notes.empty() || _sel >= (int)_notes.size()) return;
    String name = _notes[_sel];
    String inP = String(DIR_NOTES) + "/" + name;
    bool isEnc = STO.hasExt(name, ".enc");
    String outP = isEnc ? (String(DIR_NOTES) + "/" + name.substring(0, name.length() - 4))
                        : (inP + ".enc");
    if (aesCryptFile(inP, outP, pass, !isEnc)) {
      toast(isEnc ? L3("Dechiffre !", "Decrypted!", "Decifrato!") : L3("Chiffre (.enc) !", "Encrypted (.enc)!", "Cifrato (.enc)!"));
      AudioFX::ok();
      reloadNotes();
    } else {
      toast(L3("Cle/fichier invalide", "Bad key/file", "Chiave/file invalido"));
      AudioFX::err();
    }
  }

  void scanChannels() {
    memset(_chCount, 0, sizeof(_chCount));
    for (int i = 0; i <= 14; i++) _chPeak[i] = -100;
    WiFi.mode(WIFI_STA);
    int n = WiFi.scanNetworks(false, true);
    for (int i = 0; i < n; i++) {
      int ch = WiFi.channel(i);
      int rssi = WiFi.RSSI(i);
      if (ch >= 1 && ch <= 14) {
        _chCount[ch]++;
        if (rssi > _chPeak[ch]) _chPeak[ch] = rssi;
      }
    }
    WiFi.scanDelete();
    _chScanned = true;
    toast(String(n) + L3(" reseaux", " APs", " reti"), 1200);
    AudioFX::ok();
  }

  void draw() {
    const Theme& t = th();
    const char* TABS[4] = {L3("MDP", "PW", "PW"), "TOTP", "AES", L3("Canaux", "Ch1-14", "Canali")};
    drawTabBar(TABS, 4, _tab);
    int y0 = CONTENT_Y + 21;

    if (_tab == 0) {
      cardOutlined(8, y0 + 6, scrW() - 16, 46, t.surfaceContainer, t.primary, Shape::CARD);
      CANVAS->setFont(&fonts::Font2);
      CANVAS->setTextDatum(middle_center);
      CANVAS->setTextColor(t.primary);
      CANVAS->drawString(_genPw.c_str(), scrW() / 2, y0 + 29);
      CANVAS->setFont(&fonts::Font0);
      CANVAS->setTextColor(t.sub);
      char info[40];
      snprintf(info, sizeof(info), L3("Long: %d  Symboles: %s  (esp_random)", "Len: %d  Symbols: %s  (esp_random)", "Lung: %d  Simboli: %s  (esp_random)"),
               _pwLen, _pwSym ? "ON" : "OFF");
      CANVAS->drawString(info, scrW() / 2, y0 + 66);
      CANVAS->setTextDatum(top_left);
      drawFooterBar(L3("ENT:Nouv  < >:Long  s:Sym  c:Copier", "ENT:New  < >:Len  s:Sym  c:Copy", "ENT:Nuova  < >:Lun  s:Sim  c:Copia"));
    } else if (_tab == 1) {
      if (_totp.empty()) {
        CANVAS->setFont(&fonts::Font0);
        CANVAS->setTextColor(t.sub);
        CANVAS->setTextDatum(middle_center);
        CANVAS->drawString(L3("Aucun compte 2FA (touche n)", "No 2FA account (press n)", "Nessun account 2FA (tasto n)"), scrW() / 2, y0 + 36);
        CANVAS->setTextDatum(top_left);
      } else {
        time_t now = time(nullptr);
        bool timeOk = SYS.clockValid();
        uint64_t ctr = (uint64_t)now / 30ULL;
        int rem = 30 - (int)(now % 30);
        const TotpEntry& e = _totp[_sel];
        cardOutlined(10, y0 + 2, scrW() - 20, 62, t.surfaceContainer, t.outlineVariant, Shape::CARD);
        CANVAS->setFont(&fonts::Font2);
        CANVAS->setTextDatum(middle_center);
        CANVAS->setTextColor(t.text);
        CANVAS->drawString(e.label.c_str(), scrW() / 2, y0 + 16);
        char codeBuf[12];
        if (timeOk) {
          uint32_t c = computeTotp(e.secret, ctr);
          snprintf(codeBuf, sizeof(codeBuf), "%03u %03u", (unsigned)(c / 1000), (unsigned)(c % 1000));
        } else {
          snprintf(codeBuf, sizeof(codeBuf), "--- ---");
        }
        CANVAS->setFont(&fonts::Font4);
        CANVAS->setTextColor(timeOk ? t.primary : t.amber);
        CANVAS->drawString(codeBuf, scrW() / 2, y0 + 38);
        CANVAS->setTextDatum(top_left);
        progressBar(20, y0 + 54, scrW() - 40, 4, timeOk ? (rem / 30.0f) : 0.f, rem <= 5 ? t.danger : t.ok);
        if (!timeOk) {
          CANVAS->setFont(&fonts::Font0);
          CANVAS->setTextColor(t.amber);
          CANVAS->setTextDatum(middle_center);
          CANVAS->drawString(L3("Sync NTP requise (Parametres)", "NTP sync required (Settings)", "Sincr NTP richiesta (Impost.)"), scrW() / 2, y0 + 72);
          CANVAS->setTextDatum(top_left);
        }
      }
      drawFooterBar(L3("n:Ajouter  H/B:Compte  DEL:Suppr", "n:Add  U/D:Account  DEL:Del", "n:Agg.  S/G:Account  DEL:Elim."));
    } else if (_tab == 2) {
      std::vector<String> labels = _notes;
      if (labels.empty()) labels.push_back(L3("(aucun .txt/.enc dans /cardos/notes)", "(no .txt/.enc in /cardos/notes)", "(nessun .txt/.enc in /cardos/notes)"));
      _scroll = drawMenuList(6, y0, scrW() - 12, 13, labels, _sel, _scroll, t.primaryContainer, 24);
      drawFooterBar(L3("ENT:Chiffrer/Dechiffrer  r:Maj", "ENT:Encrypt/Decrypt  r:Ref", "ENT:Cifra/Decifra  r:Agg"));
    } else {
      int maxC = 1;
      for (int c = 1; c <= 14; c++) if (_chCount[c] > maxC) maxC = _chCount[c];
      int bw = 13, gx = 16;
      for (int c = 1; c <= 14; c++) {
        int x = gx + (c - 1) * (bw + 2);
        int bh = _chCount[c] > 0 ? (int)(52.f * _chCount[c] / maxC) : 2;
        uint32_t col = _chCount[c] >= 4 ? t.danger : (_chCount[c] >= 2 ? t.amber : (_chCount[c] == 1 ? t.ok : t.surfaceContainerHighest));
        CANVAS->fillRoundRect(x, y0 + 58 - bh, bw, bh, 2, col);
        CANVAS->setFont(&fonts::Font0);
        CANVAS->setTextDatum(top_center);
        CANVAS->setTextColor(t.sub);
        char cb[4]; snprintf(cb, sizeof(cb), "%d", c);
        CANVAS->drawString(cb, x + bw / 2, y0 + 62);
      }
      CANVAS->setTextDatum(top_left);
      if (!_chScanned) {
        CANVAS->setFont(&fonts::Font0);
        CANVAS->setTextColor(t.sub);
        CANVAS->setTextDatum(middle_center);
        CANVAS->drawString(L3("ENT pour scanner 1-14", "ENT to scan ch 1-14", "ENT per scan canali 1-14"), scrW() / 2, y0 + 26);
        CANVAS->setTextDatum(top_left);
      }
      drawFooterBar(L3("ENT/r:Scanner canaux 2.4GHz", "ENT/r:Scan 2.4GHz channels", "ENT/r:Scan canali 2.4GHz"));
    }
  }
};

AppBase* createSecVaultApp() { return new SecVaultApp(); }
