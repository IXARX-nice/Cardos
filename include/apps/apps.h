#pragma once
#include "core/app.h"
#include "core/capp.h"

// Fabriques des applications (instanciation propre a chaque lancement,
// liberation complete des buffers dans le destructeur / onExit).
AppBase* createFilesApp();
AppBase* createNotesApp();
AppBase* createCalcApp();
AppBase* createClockApp();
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

// Ecosysteme .capp (v1.2.0)
AppBase* createAppManagerApp();
AppBase* createAppInstallerApp();
AppBase* createAppStoreApp();
AppBase* createAppStudioApp();
AppBase* createScriptApp(const String& appDir, const CardApp::AppManifest& manifest);
AppBase* createScriptAppFromSource(const String& appName, const String& source,
                                   uint32_t perms = CardApp::PERM_STORAGE | CardApp::PERM_AUDIO);

// Productivite NucleoOS-class (v1.4.0)
AppBase* createTerminalApp();
AppBase* createConverterApp();
AppBase* createTodoApp();
AppBase* createSecVaultApp();
AppBase* createAudioLabApp();
AppBase* createToolkitApp();
AppBase* createNetProApp();
AppBase* createMinesweeperApp();
AppBase* createBreakoutApp();
AppBase* createScoresApp();
AppBase* createCyberNetApp();
AppBase* createHwDeckApp();
AppBase* createCyberSecApp();
AppBase* createCodePadApp();
AppBase* createDeckInfoApp();
