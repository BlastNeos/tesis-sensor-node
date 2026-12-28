#include "RainSensor.h"

#include "AppConfig.h"

using namespace AppConfig;

void RainSensor::setPower(bool enabled) {
  if (RAIN_POWER_CONTROL) {
    digitalWrite(RAIN_ENABLE_PIN, enabled ? RAIN_ENABLE_LEVEL : !RAIN_ENABLE_LEVEL);
  }
}

void RainSensor::begin() {
  if (!RAIN_ENABLED) {
    return;
  }
  if (RAIN_POWER_CONTROL) {
    setPower(false);
    pinMode(RAIN_ENABLE_PIN, OUTPUT);
  }
  if (RAIN_ANALOG_ENABLED) {
    pinMode(RAIN_ANALOG_PIN, INPUT);
    analogReadResolution(ADC_BITS);
    analogSetPinAttenuation(RAIN_ANALOG_PIN, ADC_11db);
  }
  if (RAIN_DIGITAL_ENABLED) {
    pinMode(RAIN_DIGITAL_PIN, RAIN_DIGITAL_MODE);
  }
}

static std::optional<uint16_t> readMeanRaw() {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < ADC_SAMPLES; ++i) {
    const uint16_t sample = analogRead(RAIN_ANALOG_PIN);
    if (sample > ADC_MAX_RAW) {
      return std::nullopt;
    }
    sum += sample;
    delay(ADC_SAMPLE_SPACING_MS);
  }
  return (sum + ADC_SAMPLES / 2) / ADC_SAMPLES;
}

RainReading RainSensor::read() {
  RainReading reading;
  if (!RAIN_ENABLED) {
    return reading;
  }

  if (RAIN_POWER_CONTROL) {
    setPower(true);
    delay(RAIN_SETTLE_MS);
  }

  if (RAIN_ANALOG_ENABLED) {
    reading.raw = readMeanRaw();
  }

  // El comparador tiene prioridad si se configuraron ambas formas de detección.
  if (RAIN_DIGITAL_ENABLED) {
    reading.detected = digitalRead(RAIN_DIGITAL_PIN) == RAIN_WET_LEVEL;
  } else if (reading.raw && RAIN_THRESHOLD_RAW) {
    reading.detected = RAIN_WET_BELOW_THRESHOLD
                           ? *reading.raw <= *RAIN_THRESHOLD_RAW
                           : *reading.raw >= *RAIN_THRESHOLD_RAW;
  }
  setPower(false);
  return reading;
}
