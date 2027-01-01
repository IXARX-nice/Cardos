# AGENTS.md — CardOS ADV

Guide de référence pour tout agent de code travaillant sur ce dépôt.
Lire ce document avant toute modification structurelle.

## 1. Identité du projet
- **Produit** : CardOS ADV (`v2.0.0`, API `1`) — mini-OS autonome **Material You 3** pour **M5Stack Cardputer ADV** (K132-Adv, Stamp-S3A), sans serveur ni interface Web.
- **Stack** : PlatformIO · framework Arduino (`espressif32@6.9.0`, `m5stack-stamps3`) · `M5Cardputer@^1.1.1` · `M5Unified@^0.2.19` · `M5GFX@^0.2.26` · `IRremoteESP8266` · Bluedroid intégré.
- **Cible** : ESP32-S3FN8 (**8 Mo flash, SANS PSRAM**, `board_build.arduino.memory_type = qio_qspi`, `240 MHz`).
- **Dépôt** : `https://github.com/IXARX-nice/Cardos` (branche `main`, **format d'objets Git SHA-256**).
- **Mémoire actuelle (`v1.6.1`)** : RAM `23,3 %` (`76 412 / 327 680 o`) · Flash `54,0 %` (`2 230 049 / 4 128 768 o`). Cibles de vigilance : garder **RAM < 30 %** et **Flash < 60 %**.

## 2. Contraintes matérielles critiques
| Élément | Réalité Cardputer ADV | Conséquence code |
|---|---|---|
| **Mémoire** | ESP32-S3FN8, **0 o PSRAM** | `qio_qspi` obligatoire ; pas de gros buffers persistants (`CANVAS` 240×135×2 ≈ 65 Ko) |
| **microSD** | SPI2 (`CS=12, MOSI=14, MISO=39, SCK=40`) | Tous les dossiers système vivent **exclusivement** sous `SD:/cardos/` ; boot bloquant si SD absente |
| **IR** | **TX uniquement** (`GPIO44`), aucun récepteur | Lecture de `.ir` Flipper + TV-B-Gone TX ; ne jamais supposer une réception IR |
| **Audio ES8311** | Codec I2S partagé speaker/mic (`ASDOUT` = **GPIO46**) | `Speaker.end()` avant `Mic.begin()` et inversement ; délai stabilisation ~50 ms ; double-buffer `isRecording()` + filtre DC + détection flatline |
| **Bouton G0** | `GPIO0` = `BtnA` = strap BOOT/download | Appui court runtime = `QuickMenu` global ; réveil écran sans action parasite ; ne jamais bloquer durablement |
| **Clavier TCA8418** | Flèches = `Fn` + `;` `,` `.` `/` (traduites par M5Cardputer) | Toujours passer par `InputState` (`include/core/input.h`), jamais les codes bruts |
| **Écran 240×135** | ST7789V2, sprite plein écran `M5Canvas` | Dessiner **exclusivement** sur `*CANVAS`, jamais directement sur `Display` |
| **Batterie** | ADC direct `GPIO10` (`VBAT/2`) | Estimation indicative sous charge (`SYS.batteryLevel()` / `batteryVoltageMv()`) |
| **Grove / EXT** | Grove I2C : `SCL=G1, SDA=G2` · UART EXT : `TX=G13, RX=G15` | Centraliser tous les pins dans `include/config.h` |
| **RGB / Backlight** | `GPIO38` partagé | Géré via `SYS.applyBrightness()` / `SYS.s.torch` |

## 3. Build, tests hôte & vérification
```bash
pio run                  # compilation (env: cardputer-adv)
pio run -t upload        # flash (mode download ADV : switch OFF + G0 maintenu + USB)
pio device monitor       # logs série 115200
```
- **Partitions (`partitions_8mb.csv`)** — **ne jamais modifier les offsets** :
  - `nvs @ 0x9000` (`0x5000`) · `otadata @ 0xE000` (`0x2000`) · `phy_init @ 0x10000` (`0x1000`)
  - **`factory @ 0x20000` (`0x3F0000`, ~4 Mo)** · `spiffs @ 0x410000` (`0x300000`, LittleFS 3 Mo) · `coredump @ 0x710000` (`0xF0000`)
- **Flash manuel** : `bootloader.bin @ 0x0`, `partitions.bin @ 0x8000`, `firmware.bin @ 0x20000` (vérifier `partitions_8mb.csv`).
- **CI GitHub Actions (`.github/workflows/build.yml`)** : référence de build. Comme le dépôt utilise le format **SHA-256**, `actions/checkout` échoue — **conserver impérativement le téléchargement via l'API tarball GitHub**. L'artifact `cardos-adv-firmware` publie `bootloader.bin`, `partitions.bin` et `firmware.bin`.
- **Tests unitaires hôte (C++11 pur)** : avant tout push touchant `i18n`, `logic`, `capp` ou `cardscript`, compiler et exécuter sur hôte avec :
  ```bash
  g++ -std=c++11 -Wall -Wextra -Werror -Iinclude <test.cpp> src/core/i18n.cpp -o /tmp/test && /tmp/test
  ```
  (Tester notamment : `L3()` en FR/EN/IT, les **168 `StrId`** non vides et ASCII purs avec `\n` autorisé, `CardLogic::*`, et `capp.h`).

## 4. Arborescence réelle (`v1.6.1`)
```text
platformio.ini                   # env cardputer-adv (m5stack-stamps3, qio_qspi, 8 Mo)
partitions_8mb.csv               # factory 4 Mo (@0x20000) + LittleFS 3 Mo (@0x410000)
.github/workflows/build.yml      # build CI via API tarball GitHub (SHA-256 safe)
README.md                        # documentation utilisateur + changelog
AGENTS.md                        # ce guide
include/
  config.h                       # version, pins ADV, URL Store, chemins /cardos/*
  core/
    app.h                        # contrat AppBase (onEnter/onUpdate/onExit/wantsEsc/fullscreen)
    appregistry.h                # AppRegistry : 32 apps natives + scripts .capp dynamiques
    anim.h                       # courbes d'animation / transitions fluides
    audio.h                      # AudioFX : SFX non-bloquants (respecte mode silencieux)
    capp.h                       # format ZIP .capp (STORE/DEFLATE) + sécurité path-traversal (C++11 pur)
    capp_fs.h                    # lecture/installation/export .capp sur SD
    cardscript.h                 # moteur CardScript (C++11 pur, sandbox, watchdog)
    i18n.h                       # Lang (FR/EN/IT), 168 StrId, g_osLang, helper inline L3(fr,en,it)
    input.h                      # InputState normalisé (fronts pXxx, pressed, held, chars)
    logic.h                      # logique pure testable hôte (dim timeout, etc.)
    storage.h                    # Storage : SD SPI2 + LittleFS helpers, SD-only /cardos/
    system.h                     # CardSystem : NVS, ScreenPower, langue, batterie, NTP, BMP shot
    taskmgr.h                    # TaskManager : app active, tâches de fond, services (G0)
    theme.h                      # Material You 3 tonal (M3Style, generateMonetTheme, seed wallpaper)
    ui.h                         # CANVAS sprite, statusBar, drawFooterBar, toast, TextPrompt, widgets
    wavplayer.h                  # WavStreamer triple-buffer pour lecture WAV sans glitch
    wifi_mgr.h                   # WifiManager : auto-boot, scan async, /cardos/system/wifi.txt
  ui/
    appicons.h                   # 32 icônes vectorielles Material You + icône .capp
    launcher.h                   # grille réordonnable, recherche ('f'), pagination fluide
    quickmenu.h                  # centre de contrôle G0 (5×2 tuiles + sliders + Tâches intégrées)
    submenu.h                    # SubMenu split-pane réutilisable (Settings, Files, Apps, Studio)
  apps/apps.h                    # fabriques createXxxApp()
src/
  main.cpp                       # boot HyperOS 2 ("card.Os"), check SD bloquant, choix langue 1er boot, boucle
  core/*.cpp                     # implémentations noyau
  ui/*.cpp                       # appicons, launcher, quickmenu, submenu
  apps/                          # 32 apps natives + scriptapp.cpp (runtime .capp)
    files.cpp, notes.cpp, calc.cpp, clock.cpp, todo.cpp, converter.cpp, terminal.cpp,
    ebook.cpp, audio.cpp, nettools.cpp, ble.cpp, pentest.cpp, ir.cpp, gpio.cpp,
    snake.cpp, tetris.cpp, flappy.cpp, geodash.cpp, game2048.cpp, chip8.cpp,
    appmanager.cpp, appinstaller.cpp, appstore.cpp, appstudio.cpp, settings.cpp, scriptapp.cpp
store/
  index.json                     # catalogue App Store
  src/<id>/                      # sources (manifest.json + main.card)
  packages/*.capp                # paquets précompilés (compteur-neon, des-rpg, esquive)
```

## 5. Conventions de code impératives

### A. Architecture & Cycle de vie
1. **Ajouter une app native** : classe dérivant `AppBase` dans `src/apps/<nom>.cpp` + fabrique `createXxxApp()` dans `include/apps/apps.h` + enregistrement `registerNative(...)` dans `src/core/appregistry.cpp` + nom traduit dans `appDisplayName()` (`src/core/i18n.cpp`) + résumé traduit dans `appDisplaySummary()` (`src/apps/appmanager.cpp`) + icône vectorielle dédiée dans `src/ui/appicons.cpp`.
2. **Cycle de vie strict** : allouer dans `onEnter()` (ou au premier usage), **tout libérer dans `onExit()` / destructeur** (buffers `malloc`, fichiers ouverts, tâches FreeRTOS, serveurs HTTP, modes radio/promiscuous, codec audio).
3. **Entrées** : utiliser `InputState` (`pUp/pDown/...`, `pressed('a')`, `held('w')`, `chars`). `Esc` quitte l'app sauf si un prompt/éditeur le consomme.
4. **Menu rapide `G0` & Tâches** : le `TaskManager` (`core/taskmgr.h/cpp`) est intégré directement dans la section inférieure du `QuickMenu` (pas d'app séparée). Ne pas recréer d'app Wi-Fi dédiée : **tout le Wi-Fi est unifié dans `Paramètres > Wi-Fi`**.
5. **Stockage & Boot SD** : `STO.defaultFs()` pointe sur `SD` lorsque montée. **Ne pas dupliquer `/cardos/` dans LittleFS** — sans carte SD au démarrage, `main.cpp` affiche un écran bloquant jusqu'à insertion. Les réseaux Wi-Fi enregistrés vivent dans `SD:/cardos/system/wifi.txt` (format `ssid\tpass`).

### B. Internationalisation 100 % FR / EN / IT (OBLIGATOIRE)
1. **Zéro texte utilisateur en dur** : tout texte visible (titres, onglets, toasts, dialogues, menus contextuels, erreurs, barres d'aide, portail captif, descriptions) **doit** passer par `tr(StrId::...)` (`include/core/i18n.h`) ou le helper zéro-allocation `L3("fr", "en", "it")`.
2. **INTERDICTION absolue** : ne **jamais** placer `L3(...)` dans un tableau `static const char* const[]` (la langue serait figée au premier appel). Utiliser soit un tableau local non-`static`, soit une fonction `switch`, soit une affectation à l'ouverture (comme `FilesApp::openContextMenu()`).
3. **ASCII pur obligatoire** : les polices LovyanGFX `Font0` et `Font2` sont strictement ASCII (`0x20–0x7E`). Ne **jamais** mettre d'accents (`é`, `è`, `à`, `ù`) ni de tirets cadratins (`—`) dans `i18n.cpp` ou `L3(...)` ; utiliser des équivalents ASCII (`e`, `a`, `u`, `-`).
4. **Longueur `240×135`** : garder les traductions EN et IT aussi compactes (ou plus courtes) que FR pour éviter tout débordement, en particulier dans `drawFooterBar(...)` et le `QuickMenu`.
5. **Premier démarrage** : tant que `SYS.s.langChosen == false` (NVS `langset`), `main.cpp` affiche `waitForLanguageSelection()` avec drapeaux vectoriels FR/EN/IT. Changement instantané à chaud via `Paramètres > Langue` (`SYS.setLang()`).
6. Toujours `#include "core/i18n.h"` dans tout fichier appelant `tr(...)` ou `L3(...)`.

### C. UI Material You 3, Écran & Alimentation
1. **Rendu** : dessiner exclusivement sur `*CANVAS` (zone utile `CONTENT_Y = 22` → `scrH() = 135`). Utiliser les tokens du thème actif `th()` (`surfaceContainerLowest/Low/High/Highest`, `primary`, `primaryContainer`, `onPrimaryContainer`, `secondary`, `tertiary`, `text`, `sub`, `outlineVariant`, `ok`, `amber`, `danger`) et les rayons `Shape::*`.
2. **Barre de statut** (`src/core/ui.cpp`) : le titre est décalé dynamiquement après la largeur réelle de l'heure (`titleX = 6 + clockW + 12`) et tronqué avant les icônes de télémétrie (`rx`). Ne jamais hardcoder de position `x` fixe pour le titre.
3. **Barres d'aide** : toujours utiliser `drawFooterBar(...)` (bandeau opaque standardisé de `12 px` en bas de l'écran) pour éviter tout mélange de texte avec le contenu des listes.
4. **Machine à états `ScreenPower`** (`include/core/system.h`) : `Active` → (après `dimTimeoutSec`) → `DimHud` (veille HUD avec pilule `BAT XX%` + heure) → (**5 secondes plus tard**) → `ScreenOff`. La tuile `Veille` de `G0` appelle `enterStandby()`. **N'importe quelle touche ou `G0` réveille uniquement l'écran (`wakeScreen()`) en consommant la touche sans action parasite.**
5. **Audio** : utiliser `AudioFX` (respecte `SYS.s.silent`). Sur Cardputer ADV, préserver impérativement le correctif `GPIO46` (`ASDOUT`), la bascule propre Speaker ↔ Mic et les délais de stabilisation ES8311.

### D. Sécurité & Défense
- L'app `Sécurité` (`src/apps/pentest.cpp`) est strictement **défensive** (détection passive de trames, AP de démonstration local, test local de force de mot de passe). **Ne jamais ajouter d'injection de trames (deauth/beacon flood).**
- **Jamais de secret ni de token GitHub** dans le code, les commits, `.git/config`, ou la sortie chat. Utiliser uniquement des headers d'autorisation éphémères (`git -c http.https://github.com/.extraheader=...` / `Authorization: Bearer`).

## 6. Pièges connus
- **`<SD.h>` avant M5GFX** : `M5Canvas::drawBmpFile/drawJpgFile/drawPngFile` exigent `<SD.h>` inclus avant `<M5Cardputer.h>` / M5GFX (déjà garanti dans `core/ui.h` — ne pas casser l'ordre).
- **SubMenu API** : `SubMenu` expose `configure(...)`, `setEmbedded(...)`, `setSplitWidth(...)`, `setPane(...)`, `setActions(...)`, `SubMenuResult` et `SubMenuEvent` (il n'existe **pas** de `reset()` ni de `SubMenuAction`).
- **BLE** : utiliser `BLEDevice::deinit()` + `init("CardputerADV")` pour basculer scan / beacon / HID ; `SYS.s.btOn` est un indicateur système découplé.
- **SRAM limitée (sans PSRAM)** : éviter les allocations heap répétées dans les boucles de rendu ; préférer buffers pile + `snprintf`.
- **Dépôt Git SHA-256** :
  - L'API GitHub Releases exige le **SHA complet 64 caractères** (`git rev-parse HEAD`) pour `target_commitish`.
  - Lors du téléchargement d'artifacts GitHub Actions en Python (`urllib`), **supprimer le header `Authorization` sur redirection** (Azure Blob renvoie HTTP 401 sinon).
- **Stockage Android (Termux)** : `git config --global --add safe.directory <chemin>` pour éviter *dubious ownership*.

## 7. Écosystème `.capp` & `/cardos/`
- **Arborescence unique `SD:/cardos/`** : `application/`, `download/`, `music/`, `ir/`, `roms/`, `notes/`, `ebooks/`, `screenshots/`, `wallpapers/`, `photos/`, `system/` (inclut `wifi.txt`, `boot.log`, `backup.json`, `pin.hash`, `scores.json`, `favs.txt`, `totp.txt`, `wol.txt`, `weather.txt`) et `ota/` (archive multi-versions `cardos-adv-<ver>.bin` pour M5Launcher).
- **Format `.capp`** (`include/core/capp.h`) : ZIP standard (`STORE` / `DEFLATE`), `manifest.json` + `main.card`, taille max `128 Ko`, validation anti path-traversal (`isSafeAppId`, `isSafeArchiveEntry`).
- **`AppStore`** télécharge exclusivement dans `/cardos/download/<id>-<ver>.capp` (via `.part` puis rename atomique) depuis `STORE_DEFAULT_URL` (modifiable dans `Paramètres > URL Store`).
- **`AppInstaller`** liste exclusivement `SD:/cardos/download/*.capp`.
- **`AppRegistry`** unifie les **32 apps natives** (manifests synchronisés sous `/cardos/application/<id>/`) et les scripts `.capp` chargés dynamiquement par `reload()`.
- **`OTA_MGR`** (`core/ota_mgr.h/cpp`) : vérifie `releases/latest` sur GitHub, télécharge en chunks de 2 Ko vers `SD:/cardos/ota/cardos-adv-<ver>.bin.part`, vérifie SHA-256 (`digest`), renomme sans jamais supprimer les anciennes versions (compatible M5Launcher).
- **`logic2.h`** : logique pure C++11 testable sur hôte (semver, `isSafeScriptPin`, Base32, résistances, Morse, FFT64, `rmsToDb`, `freqToNote`, `encodeQr` V1–V3).
- **`docs/`** : flasher Web Serial GitHub Pages (`esp-web-tools@10`).
- **`CardScript`** (`core/cardscript.h/cpp`) : C++11 pur, watchdog `opLimit = 25000`, stockage sandbox `<appDir>/data/`, HTTP réservé à `PERM_WIFI`.
- **Ajouter une app Store** : créer `store/src/<id>/manifest.json` (`type: "script"`, `apiVersion: 1`) + `main.card`, empaqueter dans `store/packages/<id>-<ver>.capp`, mettre à jour `store/index.json` (URL raw + `sizeBytes`), tester en C++11 pur sur hôte.

## 8. Flux de travail Git & Release
- Branche principale : `main`. Commits atomiques, messages concis.
- **Ne jamais committer** : `.pio/`, `*.bin` compilés, fichiers temporaires, tokens/secrets.
- Après chaque changement significatif :
  1. Audit `i18n` (zéro texte FR en dur hors `L3`/`i18n.cpp`, zéro `L3` dans un tableau `static`, zéro caractère non-ASCII dans `L3`/`i18n.cpp`).
  2. Tests hôte `g++ -std=c++11 -Wall -Wextra -Werror`.
  3. Push sur `main` → attendre la CI GitHub Actions verte → vérifier `RAM < 30 %` et `Flash < 60 %`.
  4. Mettre à jour `CARDOS_VERSION` (`include/config.h`) + `README.md`, puis publier la Release GitHub avec `bootloader.bin`, `partitions.bin`, `firmware.bin` et les paquets `store/packages/*.capp`.
