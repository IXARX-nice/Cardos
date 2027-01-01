#pragma once
#include <Arduino.h>
#include <stdint.h>

// Moteur d'effets sonores non-bloquant (codec I2S/ES8311 partage micro/HP).
// Formes d'onde generees proprement : 0=sine 1=square 2=saw 3=noise
namespace AudioFX {
void init();
void ensureSpeaker(); // libere Mic si actif + reactive Speaker + restaure le volume
bool silent();
void click();
void navTick();
void paneSwitch();
void tabSwitch();
void ok();
void err();
void back();
void notify();
void bootChime();
void lowBattery();
void toneMidi(int midi, uint16_t ms, int wave = 0);
void pianoNote(int midi, int wave = 0, uint16_t ms = 320); // canal dedie 6
void pianoStop();
void drum(int kind); // 0=kick 1=snare 2=hat 3=clap (canaux separes 1..4)
float midiFreq(int midi);
}
