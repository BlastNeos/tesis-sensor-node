#pragma once

#include <optional>

class BatteryMonitor {
 public:
  void begin();
  std::optional<float> readVoltageV();
};
