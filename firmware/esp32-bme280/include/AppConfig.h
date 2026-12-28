#pragma once

#include <Arduino.h>
#include <optional>

namespace AppConfig {

// Identifica la instalación completa, no solamente el sensor.
inline constexpr char NODE_ID[] = "lit-cordoba-01";

// Identifica este sensor físico dentro del nodo.
inline constexpr char SENSOR_UID[] = "bme280-01";

// Identifica al programa MQTT que corre en el ESP32.
inline constexpr char MQTT_CLIENT_ID[] = "esp32-bme280-lit-cordoba-01";

inline constexpr uint16_t MQTT_PORT = 1883;
inline constexpr uint32_t MDNS_QUERY_TIMEOUT_MS = 2'000;
inline constexpr int32_t MQTT_TCP_CONNECT_TIMEOUT_MS = 2'000;

// Contrato MQTT ambiental.
inline constexpr char SENSOR_TOPIC_PREFIX[] = "meteo/sensor/";
inline constexpr char STATUS_TOPIC_PREFIX[] = "meteo/status/";

// El SRS define 60 segundos por defecto.
inline constexpr uint32_t SAMPLE_INTERVAL_MS = 60'000;
inline constexpr uint32_t SENSOR_RETRY_INTERVAL_MS = 10'000;
inline constexpr uint32_t HEARTBEAT_INTERVAL_MS = 30'000;

inline constexpr bool DEEP_SLEEP_ENABLED = false;
// Se dejan 10 s para finalizar la sesión antes del corte de emergencia.
inline constexpr uint32_t ACTIVE_BUDGET_MS = 40'000;
inline constexpr uint32_t MAX_AWAKE_MS = 50'000;
static_assert(ACTIVE_BUDGET_MS < MAX_AWAKE_MS && MAX_AWAKE_MS < SAMPLE_INTERVAL_MS);

inline bool activityExpired() {
  return DEEP_SLEEP_ENABLED && millis() >= ACTIVE_BUDGET_MS;
}

// ADC1 del ESP32 clásico, compartido por las dos entradas analógicas.
inline constexpr uint8_t ADC_BITS = 12;
inline constexpr uint16_t ADC_MAX_RAW = (1U << ADC_BITS) - 1;
inline constexpr uint8_t ADC_SAMPLES = 8;
inline constexpr uint32_t ADC_SAMPLE_SPACING_MS = 2;
static_assert(ADC_SAMPLES > 0);

constexpr bool isAdc1Pin(int pin) {
  return (pin >= 32 && pin <= 36) || pin == 39;
}

inline constexpr bool RAIN_ENABLED = false;
inline constexpr bool RAIN_ANALOG_ENABLED = true;
inline constexpr int RAIN_ANALOG_PIN = 34;
inline constexpr std::optional<uint16_t> RAIN_THRESHOLD_RAW = std::nullopt;
inline constexpr bool RAIN_WET_BELOW_THRESHOLD = true;
inline constexpr bool RAIN_DIGITAL_ENABLED = false;
inline constexpr int RAIN_DIGITAL_PIN = 27;
inline constexpr uint8_t RAIN_DIGITAL_MODE = INPUT;
inline constexpr uint8_t RAIN_WET_LEVEL = LOW;
// Habilita la entrada de control de una etapa de potencia externa.
inline constexpr bool RAIN_POWER_CONTROL = false;
inline constexpr int RAIN_ENABLE_PIN = 25;
inline constexpr uint8_t RAIN_ENABLE_LEVEL = HIGH;
inline constexpr uint32_t RAIN_SETTLE_MS = 100;
static_assert(!RAIN_THRESHOLD_RAW || *RAIN_THRESHOLD_RAW <= ADC_MAX_RAW);
static_assert(!RAIN_ENABLED || RAIN_ANALOG_ENABLED || RAIN_DIGITAL_ENABLED);
static_assert(!RAIN_ENABLED || !RAIN_ANALOG_ENABLED || isAdc1Pin(RAIN_ANALOG_PIN));
static_assert(!RAIN_ENABLED || !RAIN_POWER_CONTROL || digitalPinCanOutput(RAIN_ENABLE_PIN));
static_assert(RAIN_DIGITAL_MODE == INPUT || RAIN_DIGITAL_MODE == INPUT_PULLUP ||
              RAIN_DIGITAL_MODE == INPUT_PULLDOWN);

inline constexpr bool BATTERY_ENABLED = false;
inline constexpr int BATTERY_ADC_PIN = 35;
inline constexpr float BATTERY_R_TOP_OHM = 100'000.0F;
inline constexpr float BATTERY_R_BOTTOM_OHM = 100'000.0F;
inline constexpr float BATTERY_CALIBRATION_FACTOR = 1.0F;
inline constexpr uint32_t BATTERY_SETTLE_MS = 30;
static_assert(!BATTERY_ENABLED || isAdc1Pin(BATTERY_ADC_PIN));
static_assert(!BATTERY_ENABLED || !RAIN_ENABLED || !RAIN_ANALOG_ENABLED ||
              BATTERY_ADC_PIN != RAIN_ANALOG_PIN);
static_assert(BATTERY_R_TOP_OHM > 0 && BATTERY_R_BOTTOM_OHM > 0 &&
              BATTERY_CALIBRATION_FACTOR > 0);

// Pines habituales en un ESP32 DevKit clásico. Confirmar para la placa real.
inline constexpr int I2C_SDA_PIN = 21;
inline constexpr int I2C_SCL_PIN = 22;
inline constexpr uint8_t BME280_ADDRESS_PRIMARY = 0x76;
inline constexpr uint8_t BME280_ADDRESS_SECONDARY = 0x77;

inline constexpr char NTP_SERVER[] = "pool.ntp.org";

// Backoff: 1, 2, 4, 8, 16 y luego máximo 30 segundos.
inline constexpr uint32_t BACKOFF_INITIAL_MS = 1'000;
inline constexpr uint32_t BACKOFF_MAX_MS = 30'000;
inline constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 15'000;

}  // namespace AppConfig
