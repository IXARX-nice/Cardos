#pragma once
#include <Arduino.h>
#include <FS.h>
#include <vector>
#include "core/capp.h"

// Pont entre CardApp (capp.h) et le systeme de fichiers SD / LittleFS.
namespace CappFS {

// Liste UNIQUEMENT les paquets .capp presents dans SD:/cardos/download/
std::vector<String> listDownloadPackages();

// Lit manifest.json d'un fichier .capp sans l'installer
bool readManifest(fs::FS* fs, const String& cappPath,
                  CardApp::AppManifest& out, String& outErr);

// Installe un .capp dans /cardos/application/<id>/ (avec verification API + nettoyage)
bool installPackage(fs::FS* fs, const String& cappPath,
                    CardApp::AppManifest& outManifest, String& outErr);

// Exporte une app de /cardos/application/<id>/ vers /cardos/download/<id>-<ver>.capp
bool exportApp(fs::FS* fs, const String& appId, String& outPath, String& outErr);

} // namespace CappFS
