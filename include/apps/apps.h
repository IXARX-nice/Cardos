#pragma once
#include "core/app.h"

// Fabriques des applications (instanciation propre a chaque lancement,
// liberation complete des buffers dans le destructeur / onExit).
AppBase* createFilesApp();
AppBase* createNotesApp();
AppBase* createCalcApp();
AppBase* createClockApp();
AppBase* createWifiApp();
AppBase* createNetToolsApp();
AppBase* createBleApp();
AppBase* createPentestApp();
AppBase* createIrApp();
AppBase* createAudioApp();
AppBase* createGpioApp();
AppBase* createSnakeApp();
AppBase* createTetrisApp();
AppBase* createFlappyApp();
AppBase* createGeoDashApp();
AppBase* createGame2048App();
AppBase* createChip8App();
AppBase* createEbookApp();
AppBase* createSettingsApp();
