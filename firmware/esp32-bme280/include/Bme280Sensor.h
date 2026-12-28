#pragma once

#include <Adafruit_BME280.h>
#include "SensorReading.h"

class Bme280Sensor : private Adafruit_BME280 {
 public:
  bool begin();
  SensorReading read();
  void sleep();

 private:
  bool beginAt(uint8_t address);
  bool responds();
  uint8_t activeAddress_ = 0;
};
