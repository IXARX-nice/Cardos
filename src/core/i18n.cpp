#include "core/i18n.h"
#include <string.h>

Lang g_osLang = Lang::FR;

struct TriStr {
  const char* fr;
  const char* en;
  const char* it;
};

static const TriStr kStrings[(uint16_t)StrId::COUNT] = {
  // Generiques
  /* OK */               {"OK", "OK", "OK"},
  /* BACK */             {"Retour", "Back", "Indietro"},
  /* CANCEL */           {"Annuler", "Cancel", "Annulla"},
  /* DELETE_WORD */      {"Eff.", "Del", "Canc."},
  /* CLOSE */            {"Fermer", "Close", "Chiudi"},
  /* SAVE */             {"Sauver", "Save", "Salva"},
  /* OPEN */             {"Ouvrir", "Open", "Apri"},
  /* YES */              {"Oui", "Yes", "Si"},
  /* NO */               {"Non", "No", "No"},
  /* ON */               {"ON", "ON", "ON"},
  /* OFF */              {"OFF", "OFF", "OFF"},
  /* ACTIVE */           {"ACTIF", "ACTIVE", "ATTIVO"},
  /* INACTIVE */         {"INACTIF", "OFF", "SPENTO"},
  /* EMPTY */            {"(vide)", "(empty)", "(vuoto)"},
  /* LOADING */          {"Chargement...", "Loading...", "Caricamento..."},
  /* NONE */             {"Aucun", "None", "Nessuno"},
  /* ADJUST_HINT */      {"< > Ajuster", "< > Adjust", "< > Regola"},
  /* SEARCH_NONE */      {"Aucune app", "No app found", "Nessuna app"},

  // Premier demarrage & SD
  /* LANG_PICK_TITLE */  {"Langue / Language", "Choose Language", "Lingua / Language"},
  /* LANG_PICK_HINT */   {"H/B:Choisir  ENT:OK", "U/D:Select  ENT:OK", "S/G:Scegli  ENT:OK"},
  /* NO_SD_TITLE */      {"Carte SD absente", "SD Card Missing", "Scheda SD assente"},
  /* NO_SD_LINE1 */      {"Inserez microSD FAT32", "Insert FAT32 microSD", "Inserisci microSD FAT32"},
  /* NO_SD_LINE2 */      {"pour /cardos/ & reglages", "for /cardos/ & settings", "per /cardos/ e impost."},
  /* NO_SD_RETRY */      {"ENT/G0 : Reessayer", "ENT/G0 : Retry", "ENT/G0 : Riprova"},
  /* NO_SD_CHECKING */   {"Detection SD...", "Checking SD...", "Ricerca SD..."},
  /* NO_SD_REBOOT */     {"r : Redemarrer", "r : Reboot", "r : Riavvia"},
  /* OFFLINE */          {"Hors ligne", "Offline", "Offline"},
  /* WIFI_OK */          {"Wi-Fi OK", "Wi-Fi OK", "Wi-Fi OK"},

  // Launcher
  /* LAUNCHER_APPS */    {"APPS", "APPS", "APP"},
  /* LAUNCHER_MOVE */    {"DEPLACER", "MOVE", "SPOSTA"},
  /* LAUNCHER_REORDER_HINT */ {"ENT:Saisir  ESC:Fin", "ENT:Grab  ESC:Done", "ENT:Prendi  ESC:Fine"},
  /* LAUNCHER_ORDER_SAVED */  {"Ordre sauve", "Order saved", "Ordine salvato"},
  /* LAUNCHER_ORDER_RESET */  {"Ordre defaut", "Default order", "Ordine default"},

  // QuickMenu G0
  /* QM_QUICK */         {"Rapide", "Quick", "Rapido"},
  /* QM_TASKS */         {"Taches", "Tasks", "Attivita"},
  /* QM_TILE_WIFI */     {"WiFi", "WiFi", "WiFi"},
  /* QM_TILE_BT */       {"BT", "BT", "BT"},
  /* QM_TILE_SOUND */    {"Son", "Sound", "Audio"},
  /* QM_TILE_MUTE */     {"Muet", "Mute", "Muto"},
  /* QM_TILE_TORCH */    {"Torche", "Torch", "Torcia"},
  /* QM_TILE_LOCK */     {"Verr.", "Lock", "Blocco"},
  /* QM_TILE_SHOT */     {"Shot", "Shot", "Foto"},
  /* QM_TILE_HIDE */     {"Red.", "Hide", "Riduci"},
  /* QM_TILE_SLEEP */    {"Veille", "Sleep", "Sosp."},
  /* QM_TILE_REBOOT */   {"Reboot", "Reboot", "Riavv."},
  /* QM_TILE_DIM */      {"Dim", "Dim", "Dim"},
  /* QM_HINT_TASKS */    {"v Taches (%u) [Tab]", "v Tasks (%u) [Tab]", "v Attivita (%u) [Tab]"},
  /* QM_REORDER_APPS */  {"Disposer apps", "Reorder apps", "Riordina app"},
  /* QM_CLOSE_ALL */     {"Tout fermer", "Close all", "Chiudi tutto"},
  /* QM_ACTIVE_BADGE */  {"ACTIF", "ACTIVE", "ATTIVO"},
  /* QM_FOOTER_TASKS */  {"ENT:Ouvrir  DEL:Fermer", "ENT:Open  DEL:Close", "ENT:Apri  DEL:Chiudi"},

  // Parametres
  /* SET_TITLE */        {"Reglages", "Settings", "Impostaz."},
  /* SET_LANG */         {"Langue", "Language", "Lingua"},
  /* SET_LANG_DESC */    {"FR / EN / IT\nimmediat", "FR / EN / IT\ninstant", "FR / EN / IT\nimmediato"},
  /* SET_THEME */        {"Theme", "Theme", "Tema"},
  /* SET_THEME_DESC */   {"Palette seed M3", "M3 seed palette", "Tavolozza M3"},
  /* SET_STYLE */        {"Style M3", "M3 Style", "Stile M3"},
  /* SET_STYLE_DESC */   {"Tonal / Vibrant\nExpressive", "Tonal / Vibrant\nExpressive", "Tonal / Vibrant\nExpressive"},
  /* SET_BRIGHT */       {"Luminosite", "Brightness", "Luminosita"},
  /* SET_BRIGHT_DESC */  {"Retroeclairage", "Backlight level", "Retroilluminaz."},
  /* SET_VOL */          {"Volume HP", "Volume", "Volume"},
  /* SET_VOL_DESC */     {"Haut-parleur", "ES8311 speaker", "Altoparlante"},
  /* SET_DIM */          {"Auto-dim", "Auto-dim", "Auto-dim"},
  /* SET_DIM_DESC */     {"HUD + OFF 5s", "HUD + OFF 5s", "HUD + OFF 5s"},
  /* SET_WALL */         {"Fond ecran", "Wallpaper", "Sfondo"},
  /* SET_WALL_DESC */    {"BMP sur SD", "BMP on SD", "BMP su SD"},
  /* SET_WALL_DYN */     {"Couleur fond", "Dynamic col.", "Col. sfondo"},
  /* SET_WALL_DYN_DESC */{"Seed depuis BMP", "Seed from BMP", "Seed da BMP"},
  /* SET_HUD */          {"Veille HUD", "HUD Clock", "Orol. HUD"},
  /* SET_HUD_DESC */     {"Horloge AMOLED", "AMOLED clock", "Orologio AMOLED"},
  /* SET_SILENT */       {"Silencieux", "Silent", "Silenzioso"},
  /* SET_SILENT_DESC */  {"Coupe sons UI", "Mute UI sounds", "Muta suoni UI"},
  /* SET_WIFI */         {"Wi-Fi", "Wi-Fi", "Wi-Fi"},
  /* SET_WIFI_DESC */    {"Etat, Scan,\nConnus SD", "State, Scan,\nSaved SD", "Stato, Scan,\nSalvati SD"},
  /* SET_BT */           {"Bluetooth", "Bluetooth", "Bluetooth"},
  /* SET_BT_DESC */      {"Etat BLE global", "BLE radio state", "Stato BLE"},
  /* SET_BT_DEV */       {"Appareils BT", "BT Devices", "Dispos. BT"},
  /* SET_BT_DEV_DESC */  {"Scanner BLE", "Scan nearby BLE", "Scansione BLE"},
  /* SET_LOCK */         {"Verrou clav.", "Key lock", "Blocco tast."},
  /* SET_LOCK_DESC */    {"Bloque hors G0", "Lock outside G0", "Blocca fuori G0"},
  /* SET_NTP */          {"Sync NTP", "NTP Sync", "Sync NTP"},
  /* SET_NTP_DESC */     {"Heure Internet", "Internet time", "Ora Internet"},
  /* SET_TIME */         {"Heure man.", "Set time", "Imposta ora"},
  /* SET_TIME_DESC */    {"Format HHMM", "HHMM format", "Formato HHMM"},
  /* SET_STORE */        {"URL Store", "Store URL", "URL Store"},
  /* SET_STORE_DESC */   {"index.json", "index.json", "index.json"},
  /* SET_ABOUT */        {"A propos", "About", "Info"},
  /* SET_ABOUT_DESC */   {"SoC, Flash, SD", "SoC, Flash, SD", "SoC, Flash, SD"},
  /* SET_REBOOT */       {"Redemarrer", "Reboot", "Riavvia"},
  /* SET_REBOOT_DESC */  {"Sauve & reboot", "Save & reboot", "Salva & riavvia"},
  /* SET_ABOUT_FOOTER */ {"ESC/ENT:Ret  f(x2):LFS", "ESC/ENT:Back f(x2):LFS", "ESC/ENT:Ind  f(x2):LFS"},

  // Wi-Fi Hub
  /* WIFI_TAB_STATE */   {"Etat", "State", "Stato"},
  /* WIFI_TAB_SCAN */    {"Scanner", "Scan", "Scan"},
  /* WIFI_TAB_SAVED */   {"Connus", "Saved", "Salvati"},
  /* WIFI_ON_LBL */      {"ACTIVE", "ENABLED", "ATTIVO"},
  /* WIFI_OFF_LBL */     {"COUPE", "OFF", "SPENTO"},
  /* WIFI_AUTOBOOT_LBL */{"Auto-boot: ", "Auto-boot: ", "Auto-boot: "},
  /* WIFI_SCAN_BTN */    {"Scanner 2.4GHz", "Scan 2.4GHz", "Scansione 2.4GHz"},
  /* WIFI_RECONN_BTN */  {"Reconnecter", "Reconnect", "Riconnetti"},
  /* WIFI_DISCONN_BTN */ {"Deconnecter", "Disconnect", "Disconnetti"},
  /* WIFI_SCANNING */    {"Scan Wi-Fi...", "Scanning Wi-Fi...", "Scansione Wi-Fi..."},
  /* WIFI_NONE_SCAN */   {"r pour scanner", "Press r to scan", "Premi r per scan"},
  /* WIFI_NONE_SAVED */  {"Aucun reseau sur SD", "No network on SD", "Nessuna rete su SD"},
  /* WIFI_PASS_PROMPT */ {"Mot de passe: ", "Password: ", "Password: "},
  /* WIFI_FOOTER_STATE */{"ENT:Act  Tab:Ong  ESC", "ENT:Act  Tab:Next ESC", "ENT:Az   Tab:Succ ESC"},
  /* WIFI_FOOTER_SCAN */ {"ENT:Conn  r:Scan  Tab", "ENT:Conn  r:Scan  Tab", "ENT:Conn  r:Scan  Tab"},
  /* WIFI_FOOTER_SAVED */{"ENT:Conn  DEL:Oublier", "ENT:Conn  DEL:Forget", "ENT:Conn  DEL:Diment."},

  // BT
  /* BT_TITLE */         {"Appareils BLE", "BLE Devices", "Dispositivi BLE"},
  /* BT_SCANNING */      {"Scan BLE (3s)...", "BLE scan (3s)...", "Scan BLE (3s)..."},
  /* BT_EMPTY */         {"r = Scanner BLE", "r = Scan BLE", "r = Scan BLE"},
  /* BT_FOOTER */        {"r:Scan  ESC:Retour", "r:Scan  ESC:Back", "r:Scan  ESC:Indietro"},

  // 25 Apps natives
  /* APP_FILES */        {"Fichiers", "Files", "File"},
  /* APP_NOTES */        {"Notes", "Notes", "Note"},
  /* APP_CALC */         {"Calcul", "Calc", "Calcol."},
  /* APP_CLOCK */        {"Horloge", "Clock", "Orologio"},
  /* APP_NETTOOLS */     {"Reseau", "Network", "Rete"},
  /* APP_BLE */          {"Bluetooth", "Bluetooth", "Bluetooth"},
  /* APP_SECURITY */     {"Securite", "Security", "Sicurezza"},
  /* APP_IR */           {"InfraRouge", "IR Remote", "Infrarosso"},
  /* APP_AUDIO */        {"Audio", "Audio", "Audio"},
  /* APP_GPIO */         {"GPIO/I2C", "GPIO/I2C", "GPIO/I2C"},
  /* APP_EBOOK */        {"E-Book", "E-Book", "E-Book"},
  /* APP_SNAKE */        {"Snake", "Snake", "Snake"},
  /* APP_TETRIS */       {"Tetris", "Tetris", "Tetris"},
  /* APP_FLAPPY */       {"Flappy", "Flappy", "Flappy"},
  /* APP_GEODASH */      {"GeoDash", "GeoDash", "GeoDash"},
  /* APP_2048 */         {"2048", "2048", "2048"},
  /* APP_CHIP8 */        {"CHIP-8", "CHIP-8", "CHIP-8"},
  /* APP_APPS */         {"Apps", "Apps", "App"},
  /* APP_INSTALLER */    {"Installer", "Installer", "Installa"},
  /* APP_STORE */        {"Store", "Store", "Store"},
  /* APP_STUDIO */       {"Studio", "Studio", "Studio"},
  /* APP_TERMINAL */     {"Terminal", "Terminal", "Terminale"},
  /* APP_CONVERTER */    {"Convert", "Convert", "Converti"},
  /* APP_TODO */         {"Taches", "Tasks", "Attivita"},
  /* APP_SETTINGS */     {"Parametres", "Settings", "Impostaz."},

  // Audio Studio
  /* AUD_TAB_REC */      {"Dicta.", "Rec", "Reg."},
  /* AUD_TAB_PIANO */    {"Piano", "Piano", "Piano"},
  /* AUD_TAB_DRUM */     {"Rythme", "Drums", "Ritmo"},
  /* AUD_TAB_PLAY */     {"Ecouter", "Play", "Ascolta"},
  /* AUD_READY */        {"Dictaphone pret", "Recorder ready", "Registr. pronto"},
  /* AUD_FLAT_WARN */    {"Signal plat! Micro?", "Flat signal! Mic?", "Segnale piatto!"},
  /* AUD_CLIP_WARN */    {"Saturation micro!", "Mic clipping!", "Distorsione mic!"},
  /* AUD_FOOTER_REC_IDLE */ {"ENT:Enreg.  Tab:Onglet", "ENT:Record  Tab:Next", "ENT:Reg.  Tab:Succ"},
  /* AUD_FOOTER_REC_ON */   {"ENT/ESC:Stop & sauver", "ENT/ESC:Stop & save", "ENT/ESC:Stop & salva"},
  /* AUD_FOOTER_PIANO */    {"a-;:Bl.  wetyuop:Noires", "a-;:Wht  wetyuop:Blk", "a-;:Bi.  wetyuop:Nere"},
  /* AUD_FOOTER_DRUM */     {"ENT:Play  1-4:Pads  Tab", "ENT:Play  1-4:Pads  Tab", "ENT:Play  1-4:Pad  Tab"},
  /* AUD_FOOTER_PLAY */     {"ENT:Lire  <>:Vol  r:Maj", "ENT:Play  <>:Vol  r:Ref", "ENT:Play  <>:Vol  r:Agg"},

  // Footers communs
  /* FTR_BACK */         {"ESC:Retour", "ESC:Back", "ESC:Indietro"},
  /* FTR_ESC_ENT_BACK */ {"ESC/ENT:Retour", "ESC/ENT:Back", "ESC/ENT:Indietro"},
  /* FTR_FILES_BROWSE */ {"m:Actions  Tab:SD/LFS", "m:Actions  Tab:SD/LFS", "m:Azioni  Tab:SD/LFS"},
  /* FTR_NOTES_LIST */   {"ENT:Edit  n:Nouv  DEL", "ENT:Edit  n:New  DEL", "ENT:Mod  n:Nuovo  DEL"},
  /* FTR_NOTES_EDIT */   {"ESC:Sauver  ^S:Sauver", "ESC:Save  ^S:Save", "ESC:Salva  ^S:Salva"},
  /* FTR_TODO */         {"n:Nouv  ENT:OK  DEL", "n:New  ENT:Done  DEL", "n:Nuovo  ENT:OK  DEL"},
  /* FTR_CONV */         {"<>:+/-1  H/B:+/-10  Tab", "<>:+/-1  U/D:+/-10  Tab", "<>:+/-1  S/G:+/-10  Tab"},
  /* FTR_STORE */        {"ENT:DL  Tab:Cat  r:Maj", "ENT:DL  Tab:Cat  r:Ref", "ENT:DL  Tab:Cat  r:Agg"},
  /* FTR_INSTALLER */    {"ENT:Inst  d:Suppr  ESC", "ENT:Inst  d:Del  ESC", "ENT:Inst  d:Elim  ESC"},
  /* FTR_APPS_MGR */     {"ENT:Lancer  d:Suppr", "ENT:Launch  d:Delete", "ENT:Avvia  d:Elimina"},
  /* FTR_STUDIO_LIST */  {"ENT:Creer  ESC:Quitter", "ENT:Create  ESC:Quit", "ENT:Crea  ESC:Esci"},
  /* FTR_STUDIO_EDIT */  {"ESC:Menu  ^R:Run  ^S:Sav", "ESC:Menu  ^R:Run  ^S:Sav", "ESC:Menu  ^R:Run  ^S:Sav"},
  /* FTR_BLE_SCAN */     {"ENT/r:Scan  Tab:Onglet", "ENT/r:Scan  Tab:Next", "ENT/r:Scan  Tab:Succ"},
  /* FTR_SEC_SCAN */     {"ENT:Nouv  DEL:Stop  Tab", "ENT:New  DEL:Stop  Tab", "ENT:Nuovo  DEL:Stop Tab"},
  /* FTR_IR_TX */        {"TX GPIO44  ENT:Envoyer", "TX GPIO44  ENT:Send", "TX GPIO44  ENT:Invia"},
  /* FTR_TORCH */        {"TORCHE - G0:Menu", "TORCH - G0:Menu", "TORCIA - G0:Menu"},

  // SubMenu
  /* SM_OK */            {"OK", "OK", "OK"},
  /* SM_PANE */          {"Volet", "Pane", "Pann."},
  /* SM_BACK */          {"Ret.", "Back", "Ind."},
  /* SM_CLOSE */         {"Ferm.", "Close", "Chiu."},
};

const char* trFor(Lang l, StrId id) {
  uint8_t li = (uint8_t)l;
  if (li >= (uint8_t)Lang::COUNT) li = 0;
  uint16_t idx = (uint16_t)id;
  if (idx >= (uint16_t)StrId::COUNT) return "";
  const TriStr& e = kStrings[idx];
  return (li == 0) ? e.fr : (li == 1 ? e.en : e.it);
}

const char* langCode(Lang l) {
  if (l == Lang::EN) return "EN";
  if (l == Lang::IT) return "IT";
  return "FR";
}

const char* langName(Lang l) {
  if (l == Lang::EN) return "English";
  if (l == Lang::IT) return "Italiano";
  return "Francais";
}

const char* appDisplayName(const char* id, const char* fallback) {
  if (!id) return fallback ? fallback : "";
  if (strcmp(id, "files") == 0)         return tr(StrId::APP_FILES);
  if (strcmp(id, "notes") == 0)         return tr(StrId::APP_NOTES);
  if (strcmp(id, "calc") == 0)          return tr(StrId::APP_CALC);
  if (strcmp(id, "clock") == 0)         return tr(StrId::APP_CLOCK);
  if (strcmp(id, "nettools") == 0)      return tr(StrId::APP_NETTOOLS);
  if (strcmp(id, "ble") == 0)           return tr(StrId::APP_BLE);
  if (strcmp(id, "security") == 0)      return tr(StrId::APP_SECURITY);
  if (strcmp(id, "ir") == 0)            return tr(StrId::APP_IR);
  if (strcmp(id, "audio") == 0)         return tr(StrId::APP_AUDIO);
  if (strcmp(id, "gpio") == 0)          return tr(StrId::APP_GPIO);
  if (strcmp(id, "ebook") == 0)         return tr(StrId::APP_EBOOK);
  if (strcmp(id, "snake") == 0)         return tr(StrId::APP_SNAKE);
  if (strcmp(id, "tetris") == 0)        return tr(StrId::APP_TETRIS);
  if (strcmp(id, "flappy") == 0)        return tr(StrId::APP_FLAPPY);
  if (strcmp(id, "geodash") == 0)       return tr(StrId::APP_GEODASH);
  if (strcmp(id, "game2048") == 0)      return tr(StrId::APP_2048);
  if (strcmp(id, "chip8") == 0)         return tr(StrId::APP_CHIP8);
  if (strcmp(id, "app-manager") == 0)   return tr(StrId::APP_APPS);
  if (strcmp(id, "app-installer") == 0) return tr(StrId::APP_INSTALLER);
  if (strcmp(id, "app-store") == 0)     return tr(StrId::APP_STORE);
  if (strcmp(id, "app-studio") == 0)    return tr(StrId::APP_STUDIO);
  if (strcmp(id, "terminal") == 0)      return tr(StrId::APP_TERMINAL);
  if (strcmp(id, "converter") == 0)     return tr(StrId::APP_CONVERTER);
  if (strcmp(id, "todo") == 0)          return tr(StrId::APP_TODO);
  if (strcmp(id, "secvault") == 0)      return L3("Coffre 2FA", "2FA Vault", "Cassaf. 2FA");
  if (strcmp(id, "audiolab") == 0)      return L3("Audio Lab", "Audio Lab", "Audio Lab");
  if (strcmp(id, "toolkit") == 0)       return L3("QR & Morse", "QR & Morse", "QR & Morse");
  if (strcmp(id, "netpro") == 0)        return L3("Net Pro", "Net Pro", "Net Pro");
  if (strcmp(id, "mines") == 0)         return L3("Demineur", "Mines", "Prato");
  if (strcmp(id, "breakout") == 0)      return L3("CasseBriques", "Breakout", "Breakout");
  if (strcmp(id, "scores") == 0)        return L3("Scores", "Scores", "Punteggi");
  if (strcmp(id, "cybernet") == 0)      return L3("Cyber Net", "Cyber Net", "Cyber Net");
  if (strcmp(id, "hwdeck") == 0)        return L3("HW Deck", "HW Deck", "HW Deck");
  if (strcmp(id, "cybersec") == 0)      return L3("CryptoHEX", "CryptoHEX", "CryptoHEX");
  if (strcmp(id, "codepad") == 0)       return L3("CodePad", "CodePad", "CodePad");
  if (strcmp(id, "deckinfo") == 0)      return L3("Cyberdeck", "Cyberdeck", "Cyberdeck");
  if (strcmp(id, "settings") == 0)      return tr(StrId::APP_SETTINGS);
  return fallback ? fallback : id;
}
