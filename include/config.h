#pragma once

// CardOS ADV — constantes materiel M5Stack Cardputer ADV (K132-Adv, Stamp-S3A)

#define CARDOS_VERSION "2.1.0"
#define CARDOS_API_VERSION 1
#define CARDOS_NAME "CardOS ADV"

#define DISP_W 240
#define DISP_H 135
#define STATUS_H 20
#define CONTENT_Y (STATUS_H + 2)
#define CONTENT_H (DISP_H - CONTENT_Y)

// Bouton G0 (tranche superieure) = BtnA = GPIO0 (aussi le strap BOOT/download)
#define PIN_BTN_G0 0

// microSD (SPI2 partage via Arduino SPI / FSPI)
#define PIN_SD_CS 12
#define PIN_SD_MOSI 14
#define PIN_SD_MISO 39
#define PIN_SD_SCK 40

// Emetteur IR TX uniquement (aucun recepteur sur l'ADV) — GPIO44
#define PIN_IR 44

// Batterie : ADC direct GPIO10 (VBAT/2)
#define PIN_BAT_ADC 10

// Port Grove (Ex_I2C) : SCL=GPIO1, SDA=GPIO2
#define PIN_GROVE_SCL 1
#define PIN_GROVE_SDA 2

// Bus EXT UART : TX=GPIO13, RX=GPIO15
#define PIN_EXT_UART_TX 13
#define PIN_EXT_UART_RX 15

// LED RGB integree (alimentation via GPIO38, partagee avec le backlight)
#define PIN_RGB_PWR 38

// Dossier racine UNIQUE cree au premier demarrage : toutes les donnees vivent ici
#define DIR_ROOT     "/cardos"
#define DIR_APPS     "/cardos/application"
#define DIR_DOWNLOAD "/cardos/download"
#define DIR_MUSIC    "/cardos/music"
#define DIR_IR       "/cardos/ir"
#define DIR_ROMS     "/cardos/roms"
#define DIR_NOTES    "/cardos/notes"
#define DIR_EBOOKS   "/cardos/ebooks"
#define DIR_SHOTS    "/cardos/screenshots"
#define DIR_WALLS    "/cardos/wallpapers"
#define DIR_PHOTOS   "/cardos/photos"
#define DIR_SYSTEM   "/cardos/system"
#define DIR_OTA      "/cardos/ota"
#define DIR_PCAP     "/cardos/pcap"
#define DIR_LOADOUTS "/cardos/system/loadouts"
#define OTA_API_URL  "https://api.github.com/repos/IXARX-nice/Cardos/releases/latest"
#define FILE_BOOTLOG "/cardos/system/boot.log"
#define FILE_BACKUP  "/cardos/system/backup.json"
#define FILE_PINHASH "/cardos/system/pin.hash"
#define FILE_SCORES  "/cardos/system/scores.json"
#define FILE_TOTP    "/cardos/system/totp.json"
#define FILE_WOL     "/cardos/system/wol.txt"
#define FILE_FAVS    "/cardos/system/favs.txt"
#define FILE_WEATHER  "/cardos/system/weather.txt"
#define FILE_DNSBLOCK "/cardos/system/dns_block.txt"
#define FILE_SECRETS  "/cardos/system/secrets.gcm"
#define FILE_SOCKS5   "/cardos/system/socks5.txt"
#define FILE_GPX      "/cardos/notes/track.gpx"

// URL par defaut du catalogue App Store (modifiable dans les Parametres)
#define STORE_DEFAULT_URL "https://raw.githubusercontent.com/IXARX-nice/Cardos/main/store/index.json"
