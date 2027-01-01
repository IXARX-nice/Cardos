#include "core/capp_fs.h"
#include "core/storage.h"
#include "config.h"
#include <SD.h>
#include "core/i18n.h"

namespace CappFS {

static bool readFileBytes(fs::FS* fs, const String& path,
                          std::vector<uint8_t>& out, size_t maxBytes) {
  out.clear();
  if (!fs) return false;
  File f = fs->open(path.c_str(), "r");
  if (!f || f.isDirectory()) { if (f) f.close(); return false; }
  size_t sz = f.size();
  if (sz == 0 || sz > maxBytes) { f.close(); return false; }
  out.resize(sz);
  size_t got = f.read(out.data(), sz);
  f.close();
  if (got != sz) { out.clear(); return false; }
  return true;
}

std::vector<String> listDownloadPackages() {
  std::vector<String> out;
  if (!STO.sdOk) return out; // App Installer lit UNIQUEMENT la SD /cardos/download
  auto entries = STO.list(&SD, DIR_DOWNLOAD);
  for (auto& e : entries) {
    if (!e.isDir && CardApp::hasCappExt(e.name.c_str())) {
      out.push_back(e.name);
    }
  }
  return out;
}

bool readManifest(fs::FS* fs, const String& cappPath,
                  CardApp::AppManifest& out, String& outErr) {
  outErr = "";
  std::vector<uint8_t> zip;
  if (!readFileBytes(fs, cappPath, zip, 131072)) {
    outErr = L3("Paquet illisible (>128 Ko ?)", "Unreadable package (>128 KB?)", "Pacchetto illeggibile (>128 KB?)");
    return false;
  }
  std::vector<CardApp::ZipEntryData> entries;
  std::string err;
  if (!CardApp::unpackCappBuffer(zip.data(), zip.size(), entries, err)) {
    outErr = err.c_str();
    return false;
  }
  for (auto& e : entries) {
    if (e.name == "manifest.json") {
      if (!CardApp::parseManifestJson((const char*)e.bytes.data(), e.bytes.size(), out)) {
        outErr = L3("manifest.json invalide", "Invalid manifest.json", "manifest.json non valido");
        return false;
      }
      return true;
    }
  }
  outErr = L3("manifest.json absent", "Missing manifest.json", "manifest.json mancante");
  return false;
}

bool installPackage(fs::FS* fs, const String& cappPath,
                    CardApp::AppManifest& outManifest, String& outErr) {
  outErr = "";
  if (!fs) { outErr = L3("Carte SD absente", "SD card missing", "Scheda SD assente"); return false; }
  std::vector<uint8_t> zip;
  if (!readFileBytes(fs, cappPath, zip, 131072)) {
    outErr = L3("Paquet illisible (>128 Ko ?)", "Unreadable package (>128 KB?)", "Pacchetto illeggibile (>128 KB?)");
    return false;
  }
  std::vector<CardApp::ZipEntryData> entries;
  std::string err;
  if (!CardApp::unpackCappBuffer(zip.data(), zip.size(), entries, err)) {
    outErr = err.c_str();
    return false;
  }
  // Libere immediatement le buffer ZIP brut (economie RAM sans PSRAM)
  std::vector<uint8_t>().swap(zip);

  bool hasManifest = false;
  for (auto& e : entries) {
    if (e.name == "manifest.json") {
      hasManifest = CardApp::parseManifestJson((const char*)e.bytes.data(), e.bytes.size(), outManifest);
      break;
    }
  }
  if (!hasManifest) { outErr = L3("manifest.json invalide/absent", "Invalid/missing manifest.json", "manifest.json invalido/mancante"); return false; }
  if (outManifest.type != "script") { outErr = L3("Seules les apps script sont installables", "Only script apps can be installed", "Solo app script installabili"); return false; }
  if (outManifest.apiVersion > CARDOS_API_VERSION) {
    outErr = L3("API CardOS trop ancienne", "CardOS API too old", "API CardOS troppo vecchia");
    return false;
  }

  // Verifie la presence du script principal
  bool hasEntry = false;
  for (auto& e : entries) {
    if (e.name == outManifest.entry) { hasEntry = true; break; }
  }
  if (!hasEntry) { outErr = L3("Script principal manquant", "Main script missing", "Script principale mancante"); return false; }

  String destDir = String(DIR_APPS) + "/" + String(outManifest.id.c_str());
  // Preserve le dossier data/ si mise a jour d'une app existante
  STO.ensureParentDirs(fs, destDir + "/manifest.json");
  fs->mkdir(destDir.c_str());
  fs->mkdir((destDir + "/data").c_str());

  for (auto& e : entries) {
    if (!CardApp::isSafeArchiveEntry(e.name.c_str())) continue;
    String target = destDir + "/" + String(e.name.c_str());
    if (!STO.writeBytes(fs, target, e.bytes.data(), e.bytes.size())) {
      outErr = L3("Ecriture SD echouee", "SD write failed", "Scrittura SD fallita");
      return false;
    }
  }
  return true;
}

bool exportApp(fs::FS* fs, const String& appId, String& outPath, String& outErr) {
  outErr = "";
  outPath = "";
  if (!fs || !CardApp::isSafeAppId(appId.c_str())) {
    outErr = L3("ID app invalide", "Invalid app ID", "ID app non valido");
    return false;
  }
  String appDir = String(DIR_APPS) + "/" + appId;
  String mJson = STO.readFile(fs, appDir + "/manifest.json", 4096);
  CardApp::AppManifest m;
  if (!CardApp::parseManifestJson(mJson.c_str(), mJson.length(), m)) {
    outErr = L3("manifest.json illisible", "Unreadable manifest.json", "manifest.json illeggibile");
    return false;
  }

  auto files = STO.list(fs, appDir);
  std::vector<CardApp::ZipEntryData> entries;
  for (auto& f : files) {
    if (f.isDir) continue; // n'exporte pas data/ prive
    std::vector<uint8_t> data;
    if (readFileBytes(fs, appDir + "/" + f.name, data, 65536)) {
      CardApp::ZipEntryData ze;
      ze.name = f.name.c_str();
      ze.bytes = data;
      entries.push_back(ze);
    }
  }
  if (entries.empty()) { outErr = L3("Dossier app vide", "Empty app folder", "Cartella app vuota"); return false; }

  std::vector<uint8_t> zip;
  if (!CardApp::packCappBuffer(entries, zip)) {
    outErr = L3("Compression .capp echouee", ".capp compression failed", "Compressione .capp fallita");
    return false;
  }
  outPath = String(DIR_DOWNLOAD) + "/" + appId + "-" + String(m.version.c_str()) + ".capp";
  if (!STO.writeBytes(fs, outPath, zip.data(), zip.size())) {
    outErr = L3("Impossible d'ecrire dans download", "Cannot write to download", "Scrittura in download fallita");
    return false;
  }
  return true;
}

} // namespace CappFS
