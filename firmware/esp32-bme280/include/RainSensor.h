#pragma once

#include <Arduino.h>
#include <optional>

struct RainReading {
  std::optional<uint16_t> raw;
  std::optional<bool> detected;

  bool valid() const { return raw.has_value() || detected.has_value(); }
};

class RainSensor {
 public:
  void begin();
  RainReading read();

 private:
  void setPower(bool enabled);
};
