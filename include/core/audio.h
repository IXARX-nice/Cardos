#pragma once
#include <Arduino.h>
#include <stdint.h>

// Moteur d'effets sonores non-bloquant (tache Speaker de M5Unified sur I2S/ES8311).
// Formes d'onde generees en RAM : 0=sine 1=square 2=saw 3=noise
namespace AudioFX {
void init();
bool silent();
void click();
void navTick();     // tick ultra-court (navigation menu)
void paneSwitch();  // bascule de volet / sous-menu
void tabSwitch();   // changement d'onglet / page
void ok();
void err();
void back();
void notify();
void bootChime();
void lowBattery();
void toneMidi(int midi, uint16_t ms, int wave = 0);
void pianoNote(int midi, int wave = 0); // canal dedie 6, ~900 ms
void pianoStop();
void drum(int kind); // 0=kick 1=snare 2=hat 3=clap
float midiFreq(int midi);
}
