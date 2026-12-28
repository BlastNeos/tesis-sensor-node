#include "Bme280Sensor.h"

#include <Arduino.h>
#include <Wire.h>

#include "AppConfig.h"

bool Bme280Sensor::responds() {
  uint8_t reg = BME280_REGISTER_CHIPID;
  uint8_t id = 0;
  return i2c_dev && i2c_dev->write_then_read(&reg, 1, &id, 1) && id == 0x60;
}

bool Bme280Sensor::beginAt(uint8_t address) {
  // En Adafruit BME280 2.3.0, init() espera sin límite si el bit de
  // calibración queda activo. Acotar sólo esa espera y reutilizar el driver.
  delete i2c_dev;
  i2c_dev = new Adafruit_I2CDevice(address, &Wire);
  if (!i2c_dev->begin() || !responds()) {
    return false;
  }
  _sensorID = 0x60;
  const uint8_t reset[] = {BME280_REGISTER_SOFTRESET, 0xB6};
  if (!i2c_dev->write(reset, sizeof(reset))) {
    return false;
  }
  const uint32_t startedAt = millis();
  uint8_t reg = BME280_REGISTER_STATUS;
  uint8_t status;
  do {
    delay(10);
    if (millis() - startedAt >= 250 || !i2c_dev->write_then_read(&reg, 1, &status, 1)) {
      return false;
    }
  } while (status & 1);

  readCoefficients();
  setSampling();
  delay(100);
  return responds();
}

bool Bme280Sensor::begin() {
  activeAddress_ = 0;
  Wire.begin(AppConfig::I2C_SDA_PIN, AppConfig::I2C_SCL_PIN);

  if (beginAt(AppConfig::BME280_ADDRESS_PRIMARY)) {
    activeAddress_ = AppConfig::BME280_ADDRESS_PRIMARY;
  } else if (beginAt(AppConfig::BME280_ADDRESS_SECONDARY)) {
    activeAddress_ = AppConfig::BME280_ADDRESS_SECONDARY;
  } else {
    Serial.println("[BME280] No se encontró el sensor en 0x76 ni 0x77.");
    return false;
  }

  Serial.printf("[BME280] Sensor detectado en 0x%02X.\n", activeAddress_);
  return true;
}

void Bme280Sensor::sleep() {
  if (activeAddress_ != 0) {
    setSampling(MODE_SLEEP);
  }
}

SensorReading Bme280Sensor::read() {
  SensorReading reading;
  if (!activeAddress_ || !responds()) {
    return reading;
  }
  reading.temperatureC = readTemperature();
  reading.humidityPct = readHumidity();
  reading.pressureHpa = readPressure() / 100.0F;  // Pa -> hPa

  // El driver puede devolver valores numéricos ante una pérdida del bus.
  // Usar los mismos límites que el consumer y env_metrics.
  reading.valid = responds() && reading.temperatureC > -50 && reading.temperatureC < 80 &&
                  reading.humidityPct >= 0 && reading.humidityPct <= 100 &&
                  reading.pressureHpa > 800 && reading.pressureHpa < 1100;
  return reading;
}
