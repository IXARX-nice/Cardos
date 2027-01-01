#include "core/ota_mgr.h"
#include "config.h"
#include "core/storage.h"
#include "core/wifi_mgr.h"
#include "core/logic2.h"
#include "core/ui.h"
#include "core/i18n.h"
#include <SD.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <mbedtls/sha256.h>
#include <ctype.h>

OtaManager OTA_MGR;

// Extracteur JSON minimaliste (zero heap bloat)
static String jsonStrAfter(const String& src, int from, const char* key) {
  String pat = String("\"") + key + "\"";
  int k = src.indexOf(pat, from);
  if (k < 0) return "";
  int col = src.indexOf(':', k + pat.length());
  if (col < 0) return "";
  int q1 = src.indexOf('"', col + 1);
  if (q1 < 0) return "";
  int q2 = src.indexOf('"', q1 + 1);
  if (q2 < 0) return "";
  return src.substring(q1 + 1, q2);
}

static uint32_t jsonUintAfter(const String& src, int from, const char* key) {
  String pat = String("\"") + key + "\"";
  int k = src.indexOf(pat, from);
  if (k < 0) return 0;
  int col = src.indexOf(':', k + pat.length());
  if (col < 0) return 0;
  int p = col + 1;
  while (p < (int)src.length() && (src[p] == ' ' || src[p] == '\t')) p++;
  uint32_t v = 0;
  while (p < (int)src.length() && src[p] >= '0' && src[p] <= '9') {
    v = v * 10u + (uint32_t)(src[p] - '0');
    p++;
  }
  return v;
}

static String cleanVerForFile(const String& tag) {
  String out;
  int start = (tag.startsWith("v") || tag.startsWith("V")) ? 1 : 0;
  for (int i = start; i < (int)tag.length() && (int)out.length() < 16; i++) {
    char c = tag[i];
    if (isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_') out += c;
  }
  return out.length() ? out : String("latest");
}

void OtaManager::checkAsync() {
  if (_checking || _downloading) return;
  if (!WIFI_MGR.isConnected()) {
    _err = L3("Wi-Fi non connecte", "Wi-Fi disconnected", "Wi-Fi disconnesso");
    return;
  }
  _err = "";
  _checking = true;
  xTaskCreate(checkTaskEntry, "ota_chk", 10240, this, 1, nullptr);
}

void OtaManager::startDownloadAsync() {
  if (_downloading || _checking) return;
  if (!WIFI_MGR.isConnected()) {
    _err = L3("Wi-Fi non connecte", "Wi-Fi disconnected", "Wi-Fi disconnesso");
    return;
  }
  if (!STO.sdOk) {
    _err = L3("Carte SD absente", "SD card missing", "Scheda SD assente");
    return;
  }
  if (_dlUrl.length() == 0) {
    _err = L3("Verifiez d'abord", "Check for update first", "Controlla prima");
    return;
  }
  _err = "";
  _cancel = false;
  _dlDoneOk = false;
  _dlBytes = 0;
  _progress = 0.0f;
  _downloading = true;
  xTaskCreate(dlTaskEntry, "ota_dl", 12288, this, 1, nullptr);
}

void OtaManager::cancel() { _cancel = true; }

void OtaManager::tick() {
  if (_notifyReady) {
    _notifyReady = false;
    if (_hasUpdate) {
      toast(String(L3("MAJ dispo: ", "Update ready: ", "Agg. disp.: ")) + _latestTag, 2600);
    }
  }
  if (_dlDoneOk) {
    _dlDoneOk = false;
    toast(String(L3("OTA pret: ", "OTA ready: ", "OTA pronto: ")) + DIR_OTA, 2800);
  }
}

void OtaManager::checkTaskEntry(void* arg) {
  static_cast<OtaManager*>(arg)->runCheck();
  vTaskDelete(nullptr);
}

void OtaManager::dlTaskEntry(void* arg) {
  static_cast<OtaManager*>(arg)->runDownload();
  vTaskDelete(nullptr);
}

void OtaManager::runCheck() {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(12000);
  if (!http.begin(client, OTA_API_URL)) {
    _err = L3("Erreur HTTPS", "HTTPS error", "Errore HTTPS");
    _checking = false;
    return;
  }
  http.addHeader("Accept", "application/vnd.github+json");
  http.addHeader("User-Agent", "CardOS-ADV-OTA");
  int code = http.GET();
  if (code != 200) {
    _err = String("HTTP ") + code;
    http.end();
    _checking = false;
    return;
  }
  String body = http.getString();
  http.end();

  String tag = jsonStrAfter(body, 0, "tag_name");
  if (tag.length() == 0) {
    _err = L3("JSON invalide", "Invalid JSON", "JSON invalido");
    _checking = false;
    return;
  }

  // Cherche l'asset "firmware.bin"
  int fwPos = body.indexOf("\"name\":\"firmware.bin\"");
  if (fwPos < 0) fwPos = body.indexOf("\"name\": \"firmware.bin\"");
  if (fwPos < 0) {
    _err = L3("firmware.bin absent", "firmware.bin missing", "firmware.bin assente");
    _checking = false;
    return;
  }
  String url = jsonStrAfter(body, fwPos, "browser_download_url");
  uint32_t sz = jsonUintAfter(body, fwPos, "size");
  String dig = jsonStrAfter(body, fwPos, "digest");
  if (dig.startsWith("sha256:")) dig = dig.substring(7);
  dig.toLowerCase();

  _latestTag = tag;
  _dlUrl = url;
  _expectedSize = sz;
  _expectedSha256 = dig;
  _checkedOnce = true;

  if (CardLogic2::compareVersions(CARDOS_VERSION, tag.c_str()) < 0 && url.length() > 0) {
    _hasUpdate = true;
    _notifyReady = true;
  } else {
    _hasUpdate = false;
  }
  _checking = false;
}

void OtaManager::runDownload() {
  SD.mkdir(DIR_ROOT);
  SD.mkdir(DIR_OTA);

  String ver = cleanVerForFile(_latestTag);
  String finalPath = String(DIR_OTA) + "/cardos-adv-" + ver + ".bin";
  String partPath = finalPath + ".part";
  SD.remove(partPath.c_str());

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(20000);
  if (!http.begin(client, _dlUrl)) {
    _err = L3("Connexion echouee", "Connection failed", "Connessione fallita");
    _downloading = false;
    return;
  }
  http.addHeader("User-Agent", "CardOS-ADV-OTA");
  int code = http.GET();
  if (code != 200) {
    _err = String("HTTP ") + code;
    http.end();
    _downloading = false;
    return;
  }

  int totalLen = http.getSize();
  if (totalLen <= 0) totalLen = (int)_expectedSize;
  File f = SD.open(partPath.c_str(), FILE_WRITE);
  if (!f) {
    _err = L3("Ecriture SD KO", "SD write error", "Errore scrittura SD");
    http.end();
    _downloading = false;
    return;
  }

  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  mbedtls_sha256_starts_ret(&ctx, 0);

  WiFiClient* stream = http.getStreamPtr();
  uint8_t buf[2048];
  uint32_t written = 0;
  uint32_t lastRxMs = millis();

  while (http.connected() || stream->available() > 0) {
    if (_cancel) {
      _err = L3("Annule", "Canceled", "Annullato");
      break;
    }
    int avail = stream->available();
    if (avail > 0) {
      int toRead = avail > (int)sizeof(buf) ? (int)sizeof(buf) : avail;
      int rd = stream->readBytes(buf, (size_t)toRead);
      if (rd > 0) {
        if (f.write(buf, (size_t)rd) != (size_t)rd) {
          _err = L3("SD pleine/erreur", "SD full/error", "SD piena/errore");
          break;
        }
        mbedtls_sha256_update_ret(&ctx, buf, (size_t)rd);
        written += (uint32_t)rd;
        _dlBytes = written;
        lastRxMs = millis();
        if (totalLen > 0) _progress = (float)written / (float)totalLen;
      }
    } else {
      if (totalLen > 0 && written >= (uint32_t)totalLen) break;
      if (millis() - lastRxMs > 12000) {
        _err = L3("Timeout reseau", "Network timeout", "Timeout rete");
        break;
      }
      delay(5);
    }
  }

  f.close();
  http.end();

  uint8_t hash[32];
  mbedtls_sha256_finish_ret(&ctx, hash);
  mbedtls_sha256_free(&ctx);

  if (_err.length() > 0 || written < 65536) {
    SD.remove(partPath.c_str());
    if (_err.length() == 0) _err = L3("Fichier trop petit", "File too small", "File troppo piccolo");
    _downloading = false;
    return;
  }

  // Verifie SHA-256 si fourni par GitHub Releases API
  if (_expectedSha256.length() == 64) {
    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", hash[i]);
    hex[64] = '\0';
    if (_expectedSha256 != String(hex)) {
      SD.remove(partPath.c_str());
      _err = L3("SHA-256 invalide !", "Bad SHA-256!", "SHA-256 invalido!");
      _downloading = false;
      return;
    }
  }

  // Conserve toutes les versions dans /cardos/ota/ (remplace uniquement si meme version)
  if (SD.exists(finalPath.c_str())) SD.remove(finalPath.c_str());
  if (!SD.rename(partPath.c_str(), finalPath.c_str())) {
    SD.remove(partPath.c_str());
    _err = L3("Rename SD KO", "SD rename failed", "Rinomina SD fallita");
    _downloading = false;
    return;
  }

  _savedPath = finalPath;
  _progress = 1.0f;
  _dlDoneOk = true;
  _downloading = false;
}

std::vector<OtaDownloadedBin> OtaManager::listDownloaded() const {
  std::vector<OtaDownloadedBin> out;
  if (!STO.sdOk) return out;
  auto items = STO.list(&SD, DIR_OTA);
  for (auto& e : items) {
    if (!e.isDir && STO.hasExt(e.name, ".bin")) {
      out.push_back({e.name, (uint32_t)e.size});
    }
  }
  return out;
}

bool OtaManager::deleteDownloaded(const String& name) {
  if (!STO.sdOk || name.length() == 0) return false;
  String p = String(DIR_OTA) + "/" + name;
  return SD.remove(p.c_str());
}
