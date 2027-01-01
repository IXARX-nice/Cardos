#pragma once
#include <Arduino.h>

// Moteur audio ES8311 (Cardputer ADV) — gestion mutuellement exclusive
// propre entre Speaker (I2S TX) et Mic (I2S RX / GPIO46 ASDOUT fix).
namespace AudioFX {
  void init();
  bool silent();
  void ensureSpeaker();
  bool beginMic(uint32_t sampleRate = 16000);
  void endMic();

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

  float midiFreq(int midi);
  void toneMidi(int midi, uint16_t ms, int wave = 0);
  void pianoNote(int midi, int wave = 0, uint16_t ms = 320);
  void pianoStop();
  void drum(int kind); // 0=kick 1=snare 2=hat 3=clap
} // namespace AudioFX
