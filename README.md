<div align="center">

# 📟 CardOS ADV

**Un mini-OS Material You complet pour M5Stack Cardputer ADV — 100 % autonome, sur le clavier de la machine.**

[![Build](https://github.com/IXARX-nice/Cardos/actions/workflows/build.yml/badge.svg)](https://github.com/IXARX-nice/Cardos/actions/workflows/build.yml)
[![PlatformIO](https://img.shields.io/badge/PlatformIO-ESP32--S3-FF6B35)](https://platformio.org)
[![Board](https://img.shields.io/badge/M5Stack-Cardputer%20ADV-FF6B35)](https://docs.m5stack.com/en/core/Cardputer-Adv)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

Launcher pixel · Menu rapide sur le bouton **G0** · **18 applications** · Sons synthétisés I2S
Aucun serveur, aucune interface Web : tout se fait sur l'écran **240×135** et le clavier 56 touches.

</div>

---

## ✨ Aperçu

| | |
|---|---|
| 🎨 **Interface** | Thème Material You / Pixel : coins très arrondis, tuiles colorées, barre de statut Android (heure, Wi-Fi, BT, SD, batterie %), toasts animés, 5 thèmes dynamiques |
| ⚡ **Menu G0** | Centre de contrôle global (appui court sur G0, depuis n'importe quelle app) : luminosité, volume, radios, torche, capture d'écran BMP, veille… |
| 🔊 **Audio** | Effets sonores synthétisés (ES8311 + ampli 1 W), dictaphone, piano, boîte à rythmes |
| 🎮 **Jeux** | Snake, Tetris, Flappy, 2048 et un émulateur **CHIP-8** complet — 60 FPS via sprite double-buffer, zéro scintillement |
| 🔧 **Pro** | Explorateur de fichiers, notes, calculatrice scientifique/programmeur, Wi-Fi, NetTools, Bluetooth HID, audit réseau défensif, IR universelle, GPIO/I2C/UART |

## 🚀 Démarrage rapide

### Compiler (PC)

```bash
pio run                 # compilation
pio run -t upload       # flash
```

Mode download sur l'ADV : interrupteur latéral sur **OFF** → maintenir **G0** →
brancher l'USB-C → relâcher G0.

### Compiler sans PC (téléphone uniquement)

- **Cloud** : chaque push déclenche le workflow GitHub Actions du dépôt —
  le `firmware.bin` est téléchargeable dans *Actions → Artifacts*.
- **Local** : via Termux (`pkg install python git`, `pip install platformio`, `pio run`).

👉 Détails pas à pas : **[GUIDE-COMPILATION-TELEPHONE.md](GUIDE-COMPILATION-TELEPHONE.md)**

### Carte SD

Les dossiers sont créés automatiquement au premier boot :

```
/music        .wav (dictaphone + lecteur)        /notes       notes .txt/.md
/ir           fichiers .ir Flipper Zero          /ebooks      livres .txt/.md
/roms         ROMs CHIP-8 .ch8                   /photos      images .bmp/.jpg/.png
/screenshots  captures BMP du menu G0            /system      wifi.txt (ssid<TAB>motdepasse)
```

Sans carte SD, tout retombe sur la mémoire interne (LittleFS) — bascule via **Tab** dans l'explorateur.

## 🧭 Applications & raccourcis

### Navigation unifiée (zéro Fn forcé)

| Action | Touche directe (menus) | Compatibilité Fn / Matériel | Rôle exact |
|---|---|---|---|
| **Haut / Bas / Gauche / Droite** | `w` `s` `a` `d` **ou** `;` `.` `,` `/` | `Fn` + `;` `.` `,` `/` | Déplacement, ajustement valeur, navigation entre volets |
| **Confirmer** | `Entrée` (ou `Espace` dans menus) | — | Valide l'élément ou l'action sélectionnée |
| **Retour / Fermer** | `` ` `` (backtick seul) | `Esc` (`Fn` + `` ` ``) | Ferme le sous-menu/overlay ou revient à l'écran parent |
| **Onglet / Page** | `Tab` / `Shift+Tab` | — | **Règle unique** : cycle l'onglet, la page (Launcher) ou la racine (SD/LFS). Ne rentre jamais en conflit avec les volets. |
| **Volet / Sous-menu** | `m` | `Opt` (appui court) | **PANE_SWITCH** : ouvre le sous-menu contextuel ou bascule entre volet gauche (liste) et volet droit (actions) |
| **Menu rapide G0** | — | Bouton physique **G0** | Ouvre/ferme le centre de contrôle global depuis n'importe quelle app |

*(Dans les modes de saisie libre — Notes Édition, Calculatrice, Piano/Rythme, UART, CHIP-8 Jeu, Clavier BLE HID, `TextPrompt` — les lettres `w/a/s/d/;/,/./\`/m` restent normales et `Fn+flèches` / `Fn+\`` restent toujours disponibles.)*

| App | Description | Touches clés |
|---|---|---|
| **Fichiers** | Navigation SD/LittleFS, copier/couper/coller, renommer, visionneuses texte/image/WAV (streaming), fonds `.bmp` | `m` actions · `f` fond d'écran BMP · `Tab` SD/LFS |
| **Notes** | Éditeur plein écran, sauvegarde SD | `Ctrl+S` sauver · `Esc` sauver+retour |
| **Calculatrice** | Scientifique (`sin cos tan ln log sqrt ^ % ()`) + mode programmeur DEC/HEX/BIN/ASCII | `Tab` / `Shift+Tab` changer de mode |
| **Horloge** | Grand format + anneau secondes, chrono, **minuteur / Pomodoro / alarme en arrière-plan** | `e` alarme · `Del` reset · `Tab` onglet |
| **Wi-Fi** | Scan **asynchrone** (zero freeze) avec spinner, auto-connexion au boot, mots de passe persistés, NTP | `r` scanner · `x` déconnecter · `m` actions |
| **NetTools** | Infos IP/MAC, ping TCP graphique, scan de ports, découverte LAN | `e` cible · `Entrée` lancer · `Tab` onglet |
| **Bluetooth** | Scan BLE **asynchrone** (zero freeze), beacon iBeacon, **clavier HID sans fil** | `Entrée`/`r` scan · `Tab` onglet |
| **Sécurité** | Détecteur passif de deauth + portail captif local + **testeur de sécurité mot de passe** (local) | `Entrée` tester · `Del` stop · `Tab` onglet |
| **InfraRouge** | Codes marques NEC/Sony, TV-B-Gone (ligne sélectionnable), fichiers `.ir` Flipper | `g` TV-B-Gone · `Tab` Marques/.ir |
| **Audio Studio** | Dictaphone WAV + vumètre, piano 4 ondes, rythme 120 BPM, **lecteur WAV streaming (~4 Ko RAM)** | Piano : `a w s e d f…` · `Tab` onglet |
| **GPIO/I2C** | Scan I2C Grove, scope analogique, PWM, terminal UART EXT | `Tab` onglet · `Esc` quitte UART vers onglets |
| **Snake / Tetris / Flappy / GeoDash / 2048 / CHIP-8** | Arcade 60 FPS (nouveau **GeoDash** + Flappy adouci + Tetris réaligné) | `w/a/s/d`, `; , . /` ou `Espace` |
| **E-Book** | Lecteur paginé, page mémorisée, mode nuit | `f` police · `n` nuit |
| **Paramètres** | Sous-menu instantané, 5 thèmes, **auto-dim 10–30 s**, **fond d'écran BMP**, **Wi-Fi boot**, NTP | `←/→` ajuster · `m` volet · `f` ×2 formater |

## 🗂️ Architecture

```
include/core/   logic (pure C++11 testable) · wavplayer (streaming) · anim · theme · system (timers/dim/boot Wi-Fi) · input · audio · storage · ui · app
include/ui/     launcher (grille animée) · quickmenu (grille Android G0) · submenu (split-pane/drawer réutilisable)
include/apps/   fabriques des 19 applications
src/apps/       une application par fichier, cycle de vie strict onEnter/onExit
src/main.cpp    boot splash, boucle, G0 global, torche, verrou clavier, capture
```

Chaque app est créée à son lancement et entièrement détruite à sa sortie
(buffers libérés). Le rendu passe par un sprite `LGFX` 240×135 poussé en une
fois à chaque frame : aucun scintillement.

## ⚙️ Réalités matérielles (vérifiées, doc officielle M5Stack)

| Sujet | Réalité ADV | Impact |
|---|---|---|
| SoC | ESP32-S3FN8, 8 Mo flash, **sans PSRAM** | Partitions custom 8 Mo, `qio_qspi` |
| IR | Émetteur TX seul (GPIO44) | `.ir` importés depuis la SD, pas d'apprentissage |
| Audio | Codec ES8311 (I2S) | `M5.Speaker` / `M5.Mic` 16 kHz |
| Clavier | TCA8418, flèches Fn+`; , . /` | Traduit par la librairie officielle |
| Bouton G0 | BtnA = strap download | Menu rapide au runtime ; G0 maintenu au boot = flash |

## 🛠️ Développement

- Build de référence : **GitHub Actions** (`.github/workflows/build.yml`) — chaque push compile et publie le firmware.
- Instructions pour agents IA et conventions de code : **[AGENTS.md](AGENTS.md)**
- Dépendances : `M5Cardputer`, `M5Unified`, `M5GFX`, `IRremoteESP8266` (BLE = Bluedroid intégré).

## ⚠️ Limites connues

- **MP3 non décodé** — lecture WAV uniquement dans cette version.
- **Sécurité défensive uniquement** : détection passive, pas d'injection de trames.
- Batterie estimée par tension ; horloge synchronisée via NTP (Wi-Fi requis) ; clavier BLE HID à ré-appairer après reboot.
- Projet en cours de validation sur matériel : la CI GitHub garantit la compilation, les tests terrain restent à faire.

## 📄 Licence

MIT — voir [LICENSE](LICENSE). Inspiré des écosystèmes open-source M5Cardputer (UserDemo, Nemo, Bruce…).

<div align="center"><i>Conçu pour la machine dans la poche. 🛠️📟</i></div>
