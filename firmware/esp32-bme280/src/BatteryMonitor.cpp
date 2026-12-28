#include "BatteryMonitor.h"

#include <cmath>

#include "AppConfig.h"

using namespace AppConfig;

void BatteryMonitor::begin() {
  if (!BATTERY_ENABLED) {
    return;
  }
  pinMode(BATTERY_ADC_PIN, INPUT);
  analogReadResolution(ADC_BITS);
  analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
}

std::optional<float> BatteryMonitor::readVoltageV() {
  if (!BATTERY_ENABLED) {
    return std::nullopt;
  }

  delay(BATTERY_SETTLE_MS);
  // El conversor calibrado puede aplicar un offset incluso con el ADC en cero.
  const uint16_t raw = analogRead(BATTERY_ADC_PIN);
  if (raw == 0 || raw >= ADC_MAX_RAW) {
    return std::nullopt;
  }
  uint32_t sumMv = 0;
  for (uint8_t i = 0; i < ADC_SAMPLES; ++i) {
    const uint32_t mv = analogReadMilliVolts(BATTERY_ADC_PIN);
    // Rango efectivo del ADC del ESP32 clásico con la atenuación máxima.
    if (mv < 150 || mv > 2450) {
      Serial.println("[Batería] Entrada fuera del rango útil del ADC.");
      return std::nullopt;
    }
    sumMv += mv;
    delay(ADC_SAMPLE_SPACING_MS);
  }

  const float meanMv = static_cast<float>(sumMv) / ADC_SAMPLES;
  const float divider = (BATTERY_R_TOP_OHM + BATTERY_R_BOTTOM_OHM) / BATTERY_R_BOTTOM_OHM;
  const float volts = meanMv * divider * BATTERY_CALIBRATION_FACTOR / 1000.0F;
  if (!std::isfinite(volts) || volts <= 0) {
    return std::nullopt;
  }
  return volts;
}
