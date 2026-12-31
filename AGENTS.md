# AGENTS.md — Instructions pour les agents IA travaillant sur CardOS ADV

> Lis ce fichier en premier. Il décrit le projet, ses contraintes matérielles
> non négociables et les conventions à respecter avant de modifier le code.

## 1. Le projet en une phrase

**CardOS ADV** est un firmware autonome (sans interface Web) pour le
**M5Stack Cardputer ADV** (K132-Adv, module Stamp-S3A / ESP32-S3FN8) :
mini-OS type Material You / Pixel avec launcher, menu rapide global sur le
bouton G0, et 18 applications intégrées (fichiers, notes, calculatrice, Wi-Fi,
outils réseau, Bluetooth HID, sécurité défensive, IR, audio, GPIO, jeux, CHIP-8,
e-book, paramètres). Code source en C++ Arduino-ESP32 sous PlatformIO, UI en
français, écran 240×135.

## 2. Contraintes matérielles ADV — NE PAS JAMAIS VIOLER

Ces faits sont vérifiés dans la documentation officielle M5Stack ; les ignorer
produit du code qui ne compile pas sur la cible ou ne fonctionne pas :

| Contrainte | Détail | Conséquence obligatoire |
|---|---|---|
| **Pas de PSRAM** | ESP32-S3FN8 : 8 Mo flash, aucune PSRAM | `qio_qspi`, jamais de buffers géants supposés en PSRAM |
| **Partitions 8 Mo** | `partitions_8mb.csv` : factory 4 Mo + spiffs/LittleFS 3 Mo | Ne pas changer les offsets sans relire le fichier |
| **IR TX uniquement** | GPIO44, aucun récepteur (pas d'apprentissage) | Lire des `.ir` Flipper, jamais supposer une réception IR |
| **Audio ES8311** | Codec I2S partagé haut-parleur/micro | `Speaker.end()` avant `Mic.begin()` et inversement |
| **Bouton G0** | GPIO0 = BtnA = strap BOOT/download | G0 au runtime = menu rapide ; ne jamais le bloquer durablement |
| **Clavier TCA8418** | Flèches = Fn+`;` `,` `.` `/` (déjà traduites par M5Cardputer) | Utiliser `InputState` (core/input.h), pas les codes bruts |
| **Écran 240×135** | ST7789V2, sprite plein écran `M5Canvas` | Dessiner sur `*CANVAS`, jamais directement sur `Display` |
| **Grove / EXT** | Grove SCL=G1 SDA=G2 ; UART EXT TX=G13 RX=G15 | Voir `config.h` pour tous les pins |
| **Stockage partagé Android (dev)** | Pas de symlinks ni bit exécutable sur `/storage/emulated/0` | Scripts via `sh script.sh` |

## 3. Build & vérification

```bash
pio run                  # compilation (env: cardputer-adv)
pio run -t upload        # flash (mode download ADV : switch OFF + G0 maintenu + USB)
pio device monitor       # logs série 115200
```

- La CI GitHub Actions (`.github/workflows/build.yml`) compile à chaque push et
  publie `firmware.bin` en artifact. **C'est la vérification de référence** quand
  la machine de dev n'a pas PlatformIO (cas du développement sur téléphone).
- Flash manuel si besoin : `bootloader.bin @0x0`, `partitions.bin @0x8000`,
  `firmware.bin @0x10000`.
- Aucun test unitaire n'existe sur la cible : valider = compilation propre +
  comportement cohérent des apps sur les zones CONTENT_Y..DISP_H.

## 4. Arborescence

```
platformio.ini                  # env cardputer-adv (m5stack-stamps3)
partitions_8mb.csv              # 8 Mo : factory 4 Mo + LittleFS 3 Mo
include/config.h                # pins ADV + dossiers SD (ne pas dupliquer ces constantes)
include/core/
  app.h                         # AppBase : onEnter / onUpdate / onExit (contrat de toutes les apps)
  theme.h                       # 5 thèmes Material You + easing cubique
  system.h                      # CardSystem : réglages NVS, batterie, NTP, screenshot BMP
  input.h                       # InputState normalisé (fronts montants pXxx, chars, états maintenus)
  audio.h                       # AudioFX : sons synthétisés non-bloquants (Speaker M5Unified)
  storage.h                     # Storage : SD SPI2 + LittleFS, helpers FS
  ui.h                          # CANVAS sprite, statusBar, toast, TextPrompt, widgets
include/ui/ launcher.h quickmenu.h
include/apps/apps.h             # fabriques createXxxApp()
src/main.cpp                    # boot, boucle, G0 global, torche, verrou clavier
src/core/*.cpp src/ui/*.cpp     # implémentations noyau + launcher + menu rapide
src/apps/<app>.cpp              # une app par fichier (18 apps)
```

## 5. Conventions de code (à suivre pour tout ajout)

1. **Nouvelle app** = classe dérivant `AppBase` dans `src/apps/<nom>.cpp` +
   fabrique `createXxxApp()` déclarée dans `include/apps/apps.h` + entrée dans
   `buildAppRegistry()` (`src/ui/launcher.cpp`, tuile colorée + glyphe 1–2 car.).
2. **Cycle de vie strict** : ressources allouées dans `onEnter()` (ou au premier
   usage), **tout libérer dans `onExit()`/destructeur** (buffers `malloc`, fichiers
   ouverts, modes radio/promiscuous, tâches). L'app suivante doit retrouver une RAM propre.
3. **Rendu** : dessiner uniquement sur `*CANVAS` (sprite), zone utile
   `CONTENT_Y` (22) → `scrH()`. La barre de statut est dessinée par `main` —
   sauf apps `fullscreen()` qui dessinent plein écran.
4. **Entrées** : passer par `InputState` — `pUp/pDown/...` (fronts), `pressed('a')`,
   `held('w')`, `chars` pour le texte. **Esc** quitte l'app par défaut
   (`wantsEsc()`), sauf quand un prompt/éditeur le consomme.
5. **Thème** : utiliser `th()` et les couleurs du thème courant ; rayons d'angle
   généreux (12–18 px), `fillRoundRect`, easing `easeOutCubic/easeOutBack`.
6. **Texte UI en français**, identifiants de code en anglais ou franco-anglais
   cohérent avec le fichier modifié. Polices sûres : `fonts::Font2`, `Font4`,
   `FreeSans9pt7b`, `FreeSans12pt7b` (éviter les variantes non vérifiées).
7. **Sons** : passer par `AudioFX` (respecte le mode silencieux) ; ne pas appeler
   `Speaker.tone` directement sauf cas justifié (piano = canal 6, lecture = canal 5).
8. **Prompt texte** : réutiliser `TextPrompt` (ui.h) plutôt que d'écrire un nouveau système de saisie.
9. **Persistance** : réglages globaux dans `CardSystem` (NVS `cardos`) ;
   fichiers utilisateur sous les dossiers de `config.h` (`/notes`, `/ir`, `/roms`…).
10. **Sécurité** : l'app Sécurité est **défensive** (détection passive, AP propre).
    Ne pas ajouter d'injection de trames (deauth/beacon flooding). Pas de secret
    en dur dans le code (mots de passe Wi-Fi par défaut = démo locale uniquement).

## 6. Pièges connus

- `M5Canvas::drawJpgFile/drawPngFile/drawBmpFile` exigent `<SD.h>` inclus **avant**
  M5GFX — c'est fait dans `core/ui.h`, ne pas casser l'ordre d'inclusion.
- Le sprite fait 240×135×2 ≈ 65 Ko : ne pas créer de gros buffers temporaires
  sans les libérer (SRAM limitée, pas de PSRAM).
- `BLEDevice::deinit()` + `init()` pour basculer scan/HID ; ne pas appeler
  `SYS.setBt(false)` comme seul « arrêt » BLE (le flag est découplé volontairement).
- Git sur stockage partagé Android : exception « dubious ownership » →
  `git config --global --add safe.directory <chemin-du-projet>` avant tout git.
- `pio run` depuis le téléphone : voir `GUIDE-COMPILATION-TELEPHONE.md`
  (GitHub Actions = référence ; Termux possible mais lent).

## 7. Flux de travail git

- Branche principale : `main`. Commits atomiques, messages courts (FR ou EN, impératif).
- Ne jamais committer : `.pio/`, fichiers `.bin` compilés, tokens/secrets.
- Après push, vérifier le run Actions ; en cas d'erreur de compilation, corriger
  avant tout nouveau push fonctionnel.

## 8. État et limites connues

- Pas de décodeur MP3 (lecture WAV uniquement, via `Speaker.playWav`).
- Estimation batterie par tension (`M5.Power`) : indicative sous charge.
- Horloge à `--:--` tant que le NTP n'a pas synchronisé (Wi-Fi requis).
- BLE HID = clavier seul (pas de souris/multimédia), appairage à refaire après reboot.
- Détails produit et raccourcis : voir `README.md`.

## 9. Écosystème `.capp` & dossier unique `/cardos/` (v1.2.0)
- **Racine unique** : au démarrage, `STO.begin()` crée exclusivement `/cardos/` à la racine (avec `application/`, `download/`, `music/`, `ir/`, `roms/`, `notes/`, `ebooks/`, `screenshots/`, `wallpapers/`, `photos/`, `system/`) et migre les anciens dossiers racine.
- **Format `.capp`** (`include/core/capp.h` — pure C++11, testable sur hôte) : ZIP standard (`STORE` méthode 0 et `DEFLATE` méthode 8), `manifest.json` + point d'entrée `main.card` + garde-fous anti path-traversal (`isSafeAppId`, `isSafeArchiveEntry`).
- **Règles impératives** :
  - `AppStore` (`src/apps/appstore.cpp`) télécharge **exclusivement** dans `/cardos/download/<id>-<ver>.capp` (via `.part` puis rename). L'URL par défaut (`STORE_DEFAULT_URL`) est modifiable dans `Parametres > URL Store`.
  - `AppInstaller` (`src/apps/appinstaller.cpp`) liste **exclusivement** `SD:/cardos/download/*.capp`.
  - `AppRegistry` (`include/core/appregistry.h` / `src/core/appregistry.cpp`) unifie les 23 apps natives Flash (avec leurs `manifest.json` synchronisés sous `/cardos/application/<id>/`) et les apps `.capp` script découvertes dynamiquement par `reload()`.
  - `CardScript` (`include/core/cardscript.h` / `src/core/cardscript.cpp`) est pur C++11, avec watchdog `opLimit = 25000`, stockage bac-à-sable `<appDir>/data/` et réseau HTTP limité à `PERM_WIFI`.
  - **Exemples & catalogue** : sources dans `store/src/<id>/`, paquets `.capp` compressés dans `store/packages/`, catalogue dans `store/index.json`.

### Créer et tester une app `.capp` (rappel rapide agent)
1. Créer `store/src/<id>/manifest.json` (`type: "script"`, `apiVersion: 1`) + `main.card`.
2. Empaqueter en ZIP (`STORE` ou `DEFLATE`) sous `store/packages/<id>-<ver>.capp`.
3. Mettre à jour `store/index.json` avec l'URL GitHub raw et `sizeBytes`.
4. Valider sur hôte avec `g++ -std=c++11 -Wall -Wextra -Werror` avant push.
