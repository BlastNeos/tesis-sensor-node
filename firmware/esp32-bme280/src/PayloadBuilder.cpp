#include "PayloadBuilder.h"

#include <ArduinoJson.h>

#include "AppConfig.h"

namespace PayloadBuilder {

static JsonObject measurementMetrics(JsonDocument& doc, const char* producer,
                                     const String& timestampIso8601) {
  doc["node_id"] = AppConfig::NODE_ID;
  doc["timestamp"] = timestampIso8601;
  doc["source"] = "real";
  doc["producer"] = producer;
  doc["schema_version"] = "1.0";
  return doc["metrics"].to<JsonObject>();
}

String buildMeasurement(const SensorReading& reading,
                        const String& timestampIso8601) {
  JsonDocument doc;
  JsonObject metrics = measurementMetrics(doc, "bme280", timestampIso8601);
  metrics["temperature_c"] = reading.temperatureC;
  metrics["humidity_pct"] = reading.humidityPct;
  metrics["pressure_hpa"] = reading.pressureHpa;
  metrics["sensor_uid"] = AppConfig::SENSOR_UID;

  String payload;
  serializeJson(doc, payload);
  return payload;
}

String buildRain(const RainReading& reading, const String& timestampIso8601) {
  JsonDocument doc;
  JsonObject metrics = measurementMetrics(doc, "rain_sensor", timestampIso8601);
  if (reading.raw.has_value()) {
    metrics["rain_raw"] = *reading.raw;
  }
  if (reading.detected.has_value()) {
    metrics["rain_detected"] = *reading.detected;
  }
  String payload;
  serializeJson(doc, payload);
  return payload;
}

String buildBattery(float voltageV, const String& timestampIso8601) {
  JsonDocument doc;
  JsonObject metrics = measurementMetrics(doc, "battery_monitor", timestampIso8601);
  metrics["battery_voltage_v"] = voltageV;
  String payload;
  serializeJson(doc, payload);
  return payload;
}

String buildStatus(const char* status) {
  JsonDocument doc;
  doc["node_id"] = AppConfig::NODE_ID;
  doc["source"] = "real";
  doc["producer"] = "bme280";
  doc["status"] = status;

  String payload;
  serializeJson(doc, payload);
  return payload;
}

}  // namespace PayloadBuilder
