#pragma once
#include <Arduino.h>

// =============================================================================
// CardOS ADV v2.1.0 — Abstraction modulaire Cap-Bus / Modules externes
// (CC1101 / LoRa SX1262 / GNSS UART). Detection non-bloquante au runtime.
// Mode strictement defensif / telemetrie / logging GPX (zero attaque RF).
// =============================================================================

enum class ExtModuleKind : uint8_t {
  None = 0,
  GnssUart = 1,
  I2cSensor = 2,
  LoRaSpi = 3,
  SubGhzCc1101 = 4
};

struct ExtRadioStatus {
  ExtModuleKind kind = ExtModuleKind::None;
  bool present = false;
  char name[24] = {0};
  int lastRssi = 0;
  uint32_t rxCount = 0;
};

class RadioIf {
public:
  virtual ~RadioIf() = default;
  virtual const char* driverName() const = 0;
  virtual bool probe() = 0;
  virtual void tick() {}
  virtual ExtRadioStatus status() const = 0;
};
