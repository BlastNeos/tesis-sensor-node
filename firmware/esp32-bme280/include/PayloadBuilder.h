#pragma once

#include <Arduino.h>

#include "SensorReading.h"
#include "RainSensor.h"

namespace PayloadBuilder {

String buildMeasurement(const SensorReading& reading,
                        const String& timestampIso8601);
String buildRain(const RainReading& reading, const String& timestampIso8601);
String buildBattery(float voltageV, const String& timestampIso8601);

String buildStatus(const char* status);

}  // namespace PayloadBuilder
