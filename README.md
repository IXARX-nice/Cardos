<div align="center">

# 📟 CardOS ADV

**Un mini-OS Material You complet pour M5Stack Cardputer ADV — 100 % autonome, sur le clavier de la machine.**

[![Build](https://github.com/IXARX-nice/Cardos/actions/workflows/build.yml/badge.svg)](https://github.com/IXARX-nice/Cardos/actions/workflows/build.yml)
[![PlatformIO](https://img.shields.io/badge/PlatformIO-ESP32--S3-FF6B35)](https://platformio.org)
[![Board](https://img.shields.io/badge/M5Stack-Cardputer%20ADV-FF6B35)](https://docs.m5stack.com/en/core/Cardputer-Adv)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)

Launcher pixel · Menu rapide sur le bouton **G0** · **25 applications natives** + apps `.capp` · Sons synthétisés I2S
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
| 🔧 **Pro** | Explorateur de fichiers, notes, calculatrice scientifique/programmeur, NetTools, Bluetooth HID, audit réseau défensif, IR universelle, GPIO/I2C/UART |

## 🆕 Nouveautés v2.1.0 — Cyberdeck Update (OTA)
- **Command Palette (`Ctrl+K` / `k` sur le launcher)** : lanceur fuzzy instantané pour exécuter des actions OS (`DND`, `Eco/Perf`, `Wi-Fi`, `PCAP`, `DNS`, `OTA`, `Capture`, `Loadout`) ou ouvrir n'importe quelle app.
- **Cyber Net (`cybernet`)** : capture **PCAP 802.11 strictement passive** (`/cardos/pcap/`, rotation 256 Ko, hop canaux, top SSID), client **Telnet/TCP** léger (`Ctrl+C`/`Ctrl+Q`), **DNS Sinkhole** UDP:53 local (`/cardos/system/dns_block.txt`), **scanner de ports/bannières** LAN (export `scan.csv`) et sonde/config **SOCKS5**.
- **HW Deck (`hwdeck`)** : pont **USB CDC ↔ EXT UART** (`G13`/`G15`), **analyseur logique / fréquencemètre** GPIO (`G1/G2/G13/G15`), sonde **Cap-Bus / RadioIf** + logger **GNSS NMEA → GPX**, et niveau/télémétrie **IMU BMI270** (verrouillage posé à plat).
- **Crypto & HEX (`cybersec`)** : chiffrement authentifié **AES-256-GCM** (`.gcm`) + manifestes **`.sha256`**, coffre de **secrets/clés par projet** avec auto-purge RAM (3 min), inspecteur **HEX/ASCII + magic bytes + strings**, et sync **HTTP/WebDAV**.
- **CodePad (`codepad`)** : éditeur multi-onglets Markdown / CardScript avec coloration syntaxique minimale, recherche (`Ctrl+F`), sauvegarde (`Ctrl+S`) et exécution directe (`Ctrl+R`).
- **Cyberdeck (`deckinfo`) & OTA avancée** : télémétrie énergétique & thermique ESP32-S3 (auto-throttle 80 MHz à 72 °C), export/import de **loadouts** complets (`/cardos/system/loadouts/`), moniteur de tâches coopératives (`BgTasks`), et vérification visuelle **SHA-256** + garde-fou taille anti-brick dans `Paramètres > OTA` (touche `v`). **37 apps natives** au total, **100 % FR / EN / IT**.
- *Note* : `BadUSB / DuckyScript` a été volontairement exclu (sécurité). `SSH` complet et `WireGuard` sont différés pour préserver la Flash 8 Mo.

## 🆕 Nouveautés v2.0.0
- **OTA GitHub & Archive M5Launcher (`/cardos/ota/`)** : vérification silencieuse de la dernière release GitHub dès la connexion Wi-Fi (badge `OTA` dans la barre d'état et le menu rapide `G0`). Téléchargement en streaming (`2 Ko`) avec contrôle d'intégrité **SHA-256** (`digest` GitHub) enregistré sous **`/cardos/ota/cardos-adv-<version>.bin`**. **Toutes les versions téléchargées sont conservées** afin de pouvoir choisir ou revenir sur une ancienne version directement dans **M5Launcher**.
- **Flasher Web Serial (GitHub Pages)** : page statique `docs/index.html` (`esp-web-tools@10`) pour flasher les binaires de release depuis Chrome/Edge sans PlatformIO (`bootloader @ 0x0`, `partitions @ 0x8000`, `firmware @ 0x20000`).
- **Noyau & Ergonomie** : mode **Ne pas déranger** (`DND`, toggle `d` dans `G0`), profils CPU **Eco / Normal / Perf** (`80 / 160 / 240 MHz`, `e` dans `G0`), **favoris épinglés** (touches `1`–`4`, épingler avec `p` sur le launcher), **presse-papiers circulaire** (5 entrées), **journal de boot/crash** (`/cardos/system/boot.log`), **sauvegarde & restauration** (`/cardos/system/backup.json`), **verrouillage PIN 4 chiffres** optionnel (SHA-256 salé) et **fuseaux horaires + DST**.
- **Sécurité & BLE** : nouvelle app **Coffre 2FA** (`secvault` : générateur MDP `esp_random()`, **TOTP RFC 6238**, coffre **AES-256-CBC** `.txt`/`.enc`, analyseur de canaux Wi-Fi `1–14`) + inspecteur BLE (`i` : `MAC`, `RSSI`, `SVC`, `MFG`).
- **Audio Lab, QR, Morse & Résistances** : nouvelle app **Audio Lab** (`audiolab` : spectre **FFT 64**, accordeur note/cents, sonomètre dB estimé + pic), nouvelle app **QR & Morse** (`toolkit` : QR Code V1–V3 vectoriel texte/URL/Wi-Fi + émetteur Morse bip/flash) et onglet **Résistances** 4/5 anneaux dans Convertisseur.
- **Réseau Pro** : nouvelle app **Net Pro** (`netpro` : chat **ESP-NOW P2P** hors ligne, **Wake-on-LAN**, testeur **HTTP GET**, publisher **MQTT** minimal et **Météo Open-Meteo** sans clé API).
- **CardScript étendu & Jeux** : API matérielles sandboxées (`i2c_scan/read/write`, `pin_mode`, `digital_read/write`, `pwm_write` limitées aux broches sûres `G1, G2, G13, G15`), nouvelles apps **Démineur** (`mines`), **Casse-Briques** (`breakout`) et tableau des **Scores** unifié (`scores`, branché sur les 7 jeux). **37 apps natives** au total, **100 % FR / EN / IT**.

## 🆕 Nouveautés v1.6.1
- **Traduction intégrale 100 % FR / EN / IT** : audit complet de tout le code source (`core/`, `ui/` et les 37 apps natives + jeux + écosystème `.capp` + portail captif + descriptions dans `Apps` + modèles `Studio`). Ajout du helper zéro-allocation `L3(fr, en, it)` pour traduire dynamiquement tous les messages, toasts, onglets, boîtes de dialogue, menus contextuels et erreurs en temps réel.
- **Compatibilité police ASCII garantie** : nettoyage des tirets cadratins (`—`) et caractères accentués hors ASCII dans les chaînes affichées par `Font0`/`Font2`.

## 🆕 Nouveautés v1.6.0
- **Logos vectoriels Material You** : chaque application native (25 apps) dispose désormais de sa propre icône vectorielle géométrique épurée dans le launcher (plus une icône modulaire dédiée pour les paquets `.capp`).
- **Multilingue complet (Français / English / Italiano)** : moteur `i18n` statique zéro-allocation traduisant tout l'OS, **sélecteur de langue au premier démarrage** avec drapeaux vectoriels, et changement instantané dans **Paramètres → Langue**.
- **Barre de statut corrigée** : le titre de l'OS ou de l'application est décalé dynamiquement après la largeur réelle de l'heure (`+12 px`) et tronqué avant les icônes de télémétrie.
- **Cycle Dim → Extinction 5 s & Veille réveillable** : 5 secondes après l'activation de la veille HUD, l'écran s'éteint complètement ; idem pour **Veille** dans `G0`. **N'importe quelle touche ou `G0`** rallume l'écran sans déclencher d'action parasite.
- **Veille HUD redessinée** : ligne `BAT XX%` et statut Wi-Fi présentés dans une pilule centrée avec icône batterie vectorielle.
- **Aperçu des Paramètres nettoyé** : suppression du doublon `< / > ajuster` + badge `< >` sur les curseurs.
- **Audit global des textes (`240×135`)** : correction des derniers textes trop longs dans `Installer`, `GPIO`, `Store`, `Sécurité` et les barres d'aide.

## 🆕 Nouveautés v1.5.0
- **Menu rapide G0 & barres d'aide corrigés (`drawFooterBar`)** : plus aucun chevauchement de texte ! Labels compacts `Font0` dans G0 (5×2 tuiles + espace propre `G0  Rapide` + bandeau `Taches`) et barre d'aide opaque `12 px` standardisée sur toutes les apps.
- **Audio & Microphone ES8311 entièrement refondus** : intégration du correctif matériel **Cardputer ADV `GPIO46` (`ASDOUT`)** (évite les échantillons plats `0xFFFF`/`0xFFF8`), double-buffer synchronisé (`isRecording()`), filtre DC, détection de saturation/flatline, délais de stabilisation ES8311 lors des bascules Speaker ↔ Mic et streaming WAV triple-buffer sans bip parasite.
- **Wi-Fi unifié dans Paramètres** : l'application Wi-Fi autonome est retirée. Toute la gestion Wi-Fi (État, auto-boot, Scanner asynchrone, Réseaux connus) vit dans **une seule section `Wi-Fi` dans Paramètres**, réellement persistée sur la carte SD dans **`/cardos/system/wifi.txt`**.
- **Stockage système 100 % sur carte SD** : aucun dossier `/cardos/` n'est créé dans LittleFS. Au démarrage sans carte SD FAT32, un écran bloquant **« Carte SD non détectée »** s'affiche tant qu'une carte n'est pas insérée (`ENT`/`G0` pour réessayer, `r` pour redémarrer).

## 🆕 Nouveautés v1.4.0 (Material You 3)
- **True Material You (Material Design 3)** : 5 palettes tonales générées depuis la couleur seed (`accent1/2/3`, `neutral1/2`), 5 styles (`Tonal Spot`, `Vibrant`, `Expressive`, `Mono`, `Fruit Salad`) et **extraction dynamique de couleur depuis le fond d'écran BMP**.
- **Démarrage HyperOS 2** : anneau orbital bleu lumineux multi-couches avec **`card.Os`** centré.
- **Audio Studio entièrement réparé** : libération/réactivation propre du codec ES8311 (`ensureSpeaker()`), lecture WAV à 3 buffers tournants + parseur RIFF streaming (sans bip parasite), dictaphone PCM 16 bits propre, vrai clavier piano blanc/noir et boîte à rythmes 4 pistes (`70–180 BPM`).
- **Fichiers** : `Esc` remonte désormais au dossier parent (quitte l'app uniquement à `/`).
- **Wi-Fi & Bluetooth unifiés** : connexion automatique au démarrage gérée par `WIFI_MGR`, bascules synchronisées partout, sous-pages **Wi-Fi connus** (connecter / oublier) et **Appareils BT** (scan BLE) directement dans **Paramètres**.
- **Fonctionnalités** :
  - **Recherche instantanée** dans le launcher (`f`).
  - **Veille HUD** minimaliste horloge sur fond noir AMOLED quand l'écran se dimme.
  - **Terminal** local (`ls`, `cat`, `info`, `ram`, `sd`, `wifi`, `date`, `apps`, `clear`, `reboot`).
  - **Convertisseur** universel hors-ligne (longueur, masse, température, données, bases DEC/HEX/BIN/OCT).
  - **Tâches** : checklist persistante (`/cardos/system/todos.txt`).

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

---

## 📦 Écosystème d'applications `.capp` (v1.2.0)

Dès le premier démarrage, CardOS ADV crée **un seul dossier racine** `/cardos/` sur la carte SD (et LittleFS en secours) contenant toutes les données :

```text
/cardos/
  application/   # Toutes les apps (système + .capp installées)
  download/      # Paquets .capp téléchargés (source UNIQUE d'App Installer)
  music/  ir/  roms/  notes/  ebooks/  screenshots/  wallpapers/  photos/  system/
```

Les anciens dossiers racine (`/music`, `/notes`, `/screenshots`, etc.) sont migrés automatiquement vers `/cardos/` au démarrage.

### Flux d'installation (simple comme un APK)
1. **Store** : télécharge des paquets `.capp` directement dans **`/cardos/download/`** (sans les installer automatiquement).
2. **Installer** : lit **uniquement** `SD:/cardos/download/*.capp`, vérifie le `manifest.json` et l'API, puis installe l'app dans `/cardos/application/<id>/`.
3. **Apps** : gestionnaire unifié pour lancer, masquer/afficher, exporter en `.capp` ou désinstaller (les apps système `SYS` sont protégées).
4. **Studio** : éditeur intégré pour créer, tester en direct, installer ou exporter ses propres apps directement sur le Cardputer.

### Tutoriel : Créer et installer une app `.capp` en 5 minutes

Un paquet `.capp` est une **archive ZIP standard** (`STORE` ou `DEFLATE`) contenant au minimum :
- `manifest.json`
- `main.card` (script **CardScript** exécuté dans une sandbox sans redémarrage)

#### 1. Créer `manifest.json`
```json
{
  "id": "mon-compteur",
  "name": "Mon Compteur",
  "glyph": "+",
  "color": "#34D399",
  "version": "1.0.0",
  "author": "Moi",
  "category": "outil",
  "type": "script",
  "entry": "main.card",
  "summary": "Un compteur simple",
  "apiVersion": 1,
  "permissions": ["storage", "audio"]
}
```
Permissions disponibles : `"storage"`, `"wifi"`, `"audio"`, `"ir"`, `"prefs"`.

#### 2. Créer `main.card`
```text
n = num(read("n.txt"))

function on_update()
  if up() or ok() then
    n = n + 1
    click()
    write("n.txt", str(n))
  end
end

function on_draw()
  clear("bg")
  card(20, 34, 200, 68, "surface")
  text(120, 50, str(n), "primary", "center", 3)
  text(120, 110, "UP / ENT = +1", "sub", "center", 1)
end
```

#### 3. Empaqueter en `.capp` (PC ou téléphone)
```bash
zip -r mon-compteur-1.0.0.capp manifest.json main.card
```
Copiez `mon-compteur-1.0.0.capp` dans `SD:/cardos/download/`, ouvrez **Installer** sur le Cardputer, validez avec **ENT** : l'app apparaît aussitôt dans le launcher !

#### Référence rapide CardScript
- **Hooks** : `on_start()`, `on_update()`, `on_draw()`, `on_exit()`
- **Écran (240×135)** : `clear(col)`, `rect(x,y,w,h,col)`, `fill_rect(...)`, `round_rect(x,y,w,h,r,col)`, `circle(x,y,r,col)`, `fill_circle(...)`, `line(x1,y1,x2,y2,col)`, `tri(...)`, `card(x,y,w,h,col)`, `bar(x,y,w,h,frac,col)`, `text(x,y,s,col,align,size)`, `text_w(s)`
- **Entrées** : `up()`, `down()`, `left()`, `right()`, `ok()`, `back()`, `space()`, `tab()`, `del()`, `pressed(k)`, `held(k)`, `chars()`, `dt()`
- **Audio** : `beep(freq, ms)`, `tone(midi, ms)`, `click()`, `notify()`, `err()`
- **Stockage privé** (`data/`) : `read(file)`, `write(file, data)`, `exists(file)`
- **Système** : `toast(msg)`, `time_str()`, `date_str()`, `battery()`, `millis()`, `rand(lo, hi)`, `exit()`
- **Réseau** (si `"wifi"` déclaré) : `wifi_ok()`, `http_get(url)`

---

## 🔄 Nouveautés v1.3.0
- **Correction du redémarrage `.capp`** : tables Huffman DEFLATE déplacées sur le tas (plus de débordement de pile `loopTask`), pile portée à `16 Ko`, et suppression du double appel `on_start()`.
- **Wi-Fi repensé (`WIFI_MGR`)** : 3 onglets (**Réseaux**, **Connus**, **Statut**), scan asynchrone dédupliqué avec barres de signal, reconnexion automatique en arrière-plan avec backoff (5 s → 30 s) et oubli de réseau.
- **Arrière-plan & Gestionnaire de tâches intégré (menu rapide G0)** : faites défiler G0 vers le bas (ou `Tab`) pour voir la RAM libre, reprendre ou fermer les apps en arrière-plan (jusqu'à 3 apps légères vivantes avec garde-fou mémoire `55 Ko`) et contrôler les services système (Wi-Fi, Minuteur, Pomodoro, Alarme, Auto-dim).
- **Disposition personnalisable du launcher** : appuyez sur **`m` / Opt** sur le launcher (ou **Disposer apps** dans G0), saisissez une icône avec `ENT`, déplacez-la avec les flèches / `WASD`, puis validez avec `ESC` (sauvegardé dans `/cardos/system/app_order.txt`).
