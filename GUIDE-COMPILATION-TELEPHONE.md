# Compiler CardOS ADV depuis un téléphone (sans PC)

Le projet est dans `/storage/emulated/0/OpenCode/initial-project` sur votre téléphone.
Deux méthodes, du plus simple au plus autonome :

---

## Méthode 1 — Cloud gratuit GitHub Actions (recommandé, 0 installation)

Le fichier `.github/workflows/build.yml` est déjà dans le projet : GitHub
compile pour vous sur des serveurs, vous téléchargez juste le `.bin`.

1. Créez un compte sur **github.com** (navigateur du téléphone, gratuit).
2. Créez un **nouveau dépôt** (ex. `cardos-adv`), vide.
3. Envoyez le contenu du dossier `initial-project` dans ce dépôt :
   - soit via Termux + `git push` (voir méthode 2, uniquement pour git),
   - soit depuis le navigateur : dépôt → « Add file → Upload files » →
     sélectionnez les fichiers/dossiers du projet (glissez le dossier
     `initial-project` entier, la structure `.github/workflows/` est conservée).
4. Ouvrez l'onglet **Actions** du dépôt : le workflow « Build CardOS ADV »
   démarre tout seul au push (2 à 5 min la première fois).
5. À la fin, cliquez sur le run → **Artifacts → `cardos-adv-firmware`** :
   vous récupérez `firmware.bin` (+ `bootloader.bin`, `partitions.bin`).

C'est aussi le moyen le plus simple juste pour **vérifier que le code compile**
et voir les éventuelles erreurs, ligne par ligne, dans les logs du run.

## Méthode 2 — Compilation locale avec Termux (100 % sur le téléphone)

Termux est un terminal Linux pour Android. Prenez-le sur **F-Droid**
(la version Play Store est obsolète) ou sur la page GitHub de Termux.

```bash
termux-setup-storage        # autorise l'accès au stockage partagé (le projet y est)
pkg update -y
pkg install -y python git
pip install --upgrade platformio
cd /storage/emulated/0/OpenCode/initial-project
pio run                     # 5 à 15 min la 1re fois (télécharge le toolchain ESP32-S3)
```

- Espace nécessaire : ~2–3 Go (toolchain + platform). Le téléphone chauffera, c'est normal.
- Les packages PlatformIO s'installent dans `~/.platformio` (stockage interne,
  exécutable) ; le projet reste sur le stockage partagé, ce qui suffit pour compiler.
- Résultat : `.pio/build/cardputer-adv/firmware.bin` (+ bootloader/partitions).
- Si `pio` n'est pas trouvé après installation : `python -m platformio run`.

## Et pour flasher le Cardputer ADV depuis le téléphone ?

La compilation est 100 % faisable depuis le téléphone (méthodes ci-dessus).
Le **flash** est la partie délicate sans PC :

1. **PC (le plus simple)** : transférez les 3 `.bin`, puis
   `pio run -t upload`, ou esptool avec
   `bootloader.bin @0x0`, `partitions.bin @0x8000`, `firmware.bin @0x10000`.
   Mode download ADV : interrupteur OFF, maintenir **G0**, brancher l'USB-C, relâcher G0.
2. **Téléphone + câble USB-C OTG** : possible mais capricieux selon le modèle
   (accès USB à exposer à Termux/Chrome). À tenter en dernier recours.
3. **Astuce** : même sans flasher tout de suite, compilez d'abord (méthode 1 ou 2)
   pour valider le code — les erreurs éventuelles apparaissent dans les logs,
   et je peux les corriger ici ensuite.
