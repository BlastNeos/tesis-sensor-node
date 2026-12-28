#include <Arduino.h>
#include <WiFi.h>
#include <esp_sleep.h>
#include <esp_timer.h>

#include <algorithm>
#include <array>

#include "AppConfig.h"
#include "BatteryMonitor.h"
#include "Bme280Sensor.h"
#include "MqttService.h"
#include "PayloadBuilder.h"
#include "RainSensor.h"
#include "TimeService.h"
#include "WifiService.h"

Bme280Sensor sensor;
RainSensor rainSensor;
BatteryMonitor battery;
WifiService wifiService;
TimeService timeService;
MqttService mqttService;

bool sensorReady = false;
uint32_t lastSampleAtMs = 0;
uint32_t lastSensorRetryAtMs = 0;

using Measurements = std::array<String, 3>;

Measurements sampleSensors() {
  Measurements messages;
  const String timestamp = timeService.nowIso8601();
  if (timestamp.isEmpty()) {
    return messages;
  }

  if (sensorReady) {
    const SensorReading reading = sensor.read();
    if (reading.valid) {
      messages[0] = PayloadBuilder::buildMeasurement(reading, timestamp);
    } else {
      Serial.println("[APP] Lectura BME280 inválida; se intentará reinicializar.");
      sensorReady = false;
      lastSensorRetryAtMs = millis();
    }
  }

  const RainReading rain = rainSensor.read();
  if (rain.valid()) {
    messages[1] = PayloadBuilder::buildRain(rain, timestamp);
  }
  const auto voltage = battery.readVoltageV();
  if (voltage.has_value()) {
    messages[2] = PayloadBuilder::buildBattery(*voltage, timestamp);
  }
  return messages;
}

// En un reintento se usa el mismo timestamp y se omiten los PUBACK ya recibidos.
bool publishPending(Measurements& messages) {
  for (auto it = messages.begin(); it != messages.end(); ++it) {
    String& payload = *it;
    if (payload.isEmpty()) {
      continue;
    }
    if (AppConfig::activityExpired()) {
      return false;
    }
    if (!mqttService.publishMeasurement(payload)) {
      // MQTT cierra la conexión al fallar. Dar turno a los demás al reconectar.
      std::rotate(it, it + 1, messages.end());
      return false;
    }
    payload.clear();
  }
  return true;
}

[[noreturn]] void sleepUntilNextCycle() {
  const int64_t intervalUs = AppConfig::SAMPLE_INTERVAL_MS * 1000LL;
  const int64_t remainingUs = intervalUs - esp_timer_get_time();
  // Evitar un desbordamiento si se supera el período durante el apagado.
  esp_deep_sleep(remainingUs > 0 ? remainingUs : 1'000'000LL);
}

void armSleepDeadline() {
  // También limita operaciones bloqueantes de terceros (I2C, lwIP, MQTT).
  esp_timer_handle_t timer;
  esp_timer_create_args_t args{};
  args.name = "sleep_deadline";
  args.callback = [](void*) { sleepUntilNextCycle(); };
  const int64_t remainingUs = AppConfig::MAX_AWAKE_MS * 1000LL - esp_timer_get_time();
  if (remainingUs <= 0 || esp_timer_create(&args, &timer) != ESP_OK ||
      esp_timer_start_once(timer, remainingUs) != ESP_OK) {
    sleepUntilNextCycle();
  }
}

[[noreturn]] void runSleepCycle() {
  Measurements messages;
  bool sampled = false;
  bool completed = false;
  while (!AppConfig::activityExpired()) {
    wifiService.loop();
    timeService.loop(wifiService.connected());
    if (wifiService.connected() && timeService.synchronized()) {
      mqttService.loop(true);
      if (mqttService.connected() && !AppConfig::activityExpired()) {
        if (!sampled) {
          messages = sampleSensors();
          sampled = true;
          if (messages[0].isEmpty() && messages[1].isEmpty() && messages[2].isEmpty()) {
            Serial.println("[APP] Sin mediciones válidas en este ciclo.");
          }
        }
        if (publishPending(messages)) {
          completed = true;
          break;
        }
      }
    } else {
      mqttService.loop(false);
    }
    delay(5);
  }

  if (!completed) {
    Serial.println("[APP] Presupuesto de actividad agotado; ciclo incompleto.");
  }
  mqttService.disconnectForSleep();
  WiFi.disconnect(true, false);
  sensor.sleep();
  Serial.printf("[APP] Reposo programado tras %lu ms de actividad.\n", millis());
  Serial.flush();
  sleepUntilNextCycle();
}

void setup() {
  if (AppConfig::DEEP_SLEEP_ENABLED) {
    armSleepDeadline();
  }
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== Nodo ambiental ESP32 + BME280 ===");
  randomSeed(esp_random());

  rainSensor.begin();
  battery.begin();
  sensorReady = sensor.begin();
  lastSensorRetryAtMs = millis();
  wifiService.begin();
  mqttService.begin(PayloadBuilder::buildStatus("offline"));

  if (AppConfig::DEEP_SLEEP_ENABLED) {
    runSleepCycle();
  }
  lastSampleAtMs = millis() - AppConfig::SAMPLE_INTERVAL_MS;
}

void loop() {
  wifiService.loop();
  timeService.loop(wifiService.connected());
  mqttService.loop(wifiService.connected());

  if (!sensorReady &&
      millis() - lastSensorRetryAtMs >= AppConfig::SENSOR_RETRY_INTERVAL_MS) {
    lastSensorRetryAtMs = millis();
    Serial.println("[APP] Reintentando inicialización del BME280...");
    sensorReady = sensor.begin();
    if (sensorReady) {
      Serial.println("[APP] BME280 recuperado.");
      // Recuperar el BME280 sin adelantar el muestreo de los otros sensores.
      if (!AppConfig::RAIN_ENABLED && !AppConfig::BATTERY_ENABLED) {
        lastSampleAtMs = millis() - AppConfig::SAMPLE_INTERVAL_MS;
      }
    }
  }

  if (millis() - lastSampleAtMs >= AppConfig::SAMPLE_INTERVAL_MS) {
    lastSampleAtMs = millis();
    if (!timeService.synchronized()) {
      Serial.println("[APP] Hora UTC todavía no sincronizada; se omite la publicación.");
    } else {
      Measurements messages = sampleSensors();
      publishPending(messages);
    }
  }
  delay(5);
}
