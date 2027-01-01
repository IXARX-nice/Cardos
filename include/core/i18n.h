#pragma once
#include <stdint.h>

// =============================================================================
// CardOS ADV — Moteur multilingue statique zero-allocation (FR / EN / IT)
// Compatible ESP32-S3 (C++11) et tests unitaires sur hote.
// =============================================================================

enum class Lang : uint8_t {
  FR = 0,
  EN = 1,
  IT = 2,
  COUNT = 3
};

enum class StrId : uint16_t {
  // Generiques
  OK = 0,
  BACK,
  CANCEL,
  DELETE_WORD,
  CLOSE,
  SAVE,
  OPEN,
  YES,
  NO,
  ON,
  OFF,
  ACTIVE,
  INACTIVE,
  EMPTY,
  LOADING,
  NONE,
  ADJUST_HINT,
  SEARCH_NONE,

  // Premier demarrage & SD
  LANG_PICK_TITLE,
  LANG_PICK_HINT,
  NO_SD_TITLE,
  NO_SD_LINE1,
  NO_SD_LINE2,
  NO_SD_RETRY,
  NO_SD_CHECKING,
  NO_SD_REBOOT,
  OFFLINE,
  WIFI_OK,

  // Launcher
  LAUNCHER_APPS,
  LAUNCHER_MOVE,
  LAUNCHER_REORDER_HINT,
  LAUNCHER_ORDER_SAVED,
  LAUNCHER_ORDER_RESET,

  // QuickMenu G0
  QM_QUICK,
  QM_TASKS,
  QM_TILE_WIFI,
  QM_TILE_BT,
  QM_TILE_SOUND,
  QM_TILE_MUTE,
  QM_TILE_TORCH,
  QM_TILE_LOCK,
  QM_TILE_SHOT,
  QM_TILE_HIDE,
  QM_TILE_SLEEP,
  QM_TILE_REBOOT,
  QM_TILE_DIM,
  QM_HINT_TASKS,
  QM_REORDER_APPS,
  QM_CLOSE_ALL,
  QM_ACTIVE_BADGE,
  QM_FOOTER_TASKS,

  // Parametres (noms + descriptions)
  SET_TITLE,
  SET_LANG,
  SET_LANG_DESC,
  SET_THEME,
  SET_THEME_DESC,
  SET_STYLE,
  SET_STYLE_DESC,
  SET_BRIGHT,
  SET_BRIGHT_DESC,
  SET_VOL,
  SET_VOL_DESC,
  SET_DIM,
  SET_DIM_DESC,
  SET_WALL,
  SET_WALL_DESC,
  SET_WALL_DYN,
  SET_WALL_DYN_DESC,
  SET_HUD,
  SET_HUD_DESC,
  SET_SILENT,
  SET_SILENT_DESC,
  SET_WIFI,
  SET_WIFI_DESC,
  SET_BT,
  SET_BT_DESC,
  SET_BT_DEV,
  SET_BT_DEV_DESC,
  SET_LOCK,
  SET_LOCK_DESC,
  SET_NTP,
  SET_NTP_DESC,
  SET_TIME,
  SET_TIME_DESC,
  SET_STORE,
  SET_STORE_DESC,
  SET_ABOUT,
  SET_ABOUT_DESC,
  SET_REBOOT,
  SET_REBOOT_DESC,
  SET_ABOUT_FOOTER,

  // Wi-Fi Hub dans Parametres
  WIFI_TAB_STATE,
  WIFI_TAB_SCAN,
  WIFI_TAB_SAVED,
  WIFI_ON_LBL,
  WIFI_OFF_LBL,
  WIFI_AUTOBOOT_LBL,
  WIFI_SCAN_BTN,
  WIFI_RECONN_BTN,
  WIFI_DISCONN_BTN,
  WIFI_SCANNING,
  WIFI_NONE_SCAN,
  WIFI_NONE_SAVED,
  WIFI_PASS_PROMPT,
  WIFI_FOOTER_STATE,
  WIFI_FOOTER_SCAN,
  WIFI_FOOTER_SAVED,

  // BT Sub-page
  BT_TITLE,
  BT_SCANNING,
  BT_EMPTY,
  BT_FOOTER,

  // Noms courts des 25 apps natives (Launcher & StatusBar)
  APP_FILES,
  APP_NOTES,
  APP_CALC,
  APP_CLOCK,
  APP_NETTOOLS,
  APP_BLE,
  APP_SECURITY,
  APP_IR,
  APP_AUDIO,
  APP_GPIO,
  APP_EBOOK,
  APP_SNAKE,
  APP_TETRIS,
  APP_FLAPPY,
  APP_GEODASH,
  APP_2048,
  APP_CHIP8,
  APP_APPS,
  APP_INSTALLER,
  APP_STORE,
  APP_STUDIO,
  APP_TERMINAL,
  APP_CONVERTER,
  APP_TODO,
  APP_SETTINGS,

  // Audio Studio
  AUD_TAB_REC,
  AUD_TAB_PIANO,
  AUD_TAB_DRUM,
  AUD_TAB_PLAY,
  AUD_READY,
  AUD_FLAT_WARN,
  AUD_CLIP_WARN,
  AUD_FOOTER_REC_IDLE,
  AUD_FOOTER_REC_ON,
  AUD_FOOTER_PIANO,
  AUD_FOOTER_DRUM,
  AUD_FOOTER_PLAY,

  // Footers communs
  FTR_BACK,
  FTR_ESC_ENT_BACK,
  FTR_FILES_BROWSE,
  FTR_NOTES_LIST,
  FTR_NOTES_EDIT,
  FTR_TODO,
  FTR_CONV,
  FTR_STORE,
  FTR_INSTALLER,
  FTR_APPS_MGR,
  FTR_STUDIO_LIST,
  FTR_STUDIO_EDIT,
  FTR_BLE_SCAN,
  FTR_SEC_SCAN,
  FTR_IR_TX,
  FTR_TORCH,

  // Badges / raccourcis SubMenu
  SM_OK,
  SM_PANE,
  SM_BACK,
  SM_CLOSE,

  COUNT
};

// Etat global courant (mis a jour via SYS.setLang)
extern Lang g_osLang;

const char* trFor(Lang l, StrId id);
inline const char* tr(StrId id) { return trFor(g_osLang, id); }
const char* langCode(Lang l);
const char* langName(Lang l);
const char* appDisplayName(const char* appId, const char* fallback);

// Selection directe zero-allocation FR / EN / IT pour libelles specifiques d'apps
inline const char* L3(const char* fr, const char* en, const char* it) {
  return (g_osLang == Lang::EN) ? en : ((g_osLang == Lang::IT) ? it : fr);
}
