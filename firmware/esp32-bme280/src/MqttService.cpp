#include "MqttService.h"

#include <ESPmDNS.h>

#include <cstring>

#include "AppConfig.h"
#include "PayloadBuilder.h"
#include "Secrets.h"

void MqttService::begin(const String& lastWillPayload) {
  sensorTopic_ = String(AppConfig::SENSOR_TOPIC_PREFIX) + AppConfig::NODE_ID;
  statusTopic_ = String(AppConfig::STATUS_TOPIC_PREFIX) + AppConfig::NODE_ID;

  mqttClient_.begin(networkClient_);
  mqttClient_.setOptions(30, false, 2'000);  // keepalive, sesión persistente, timeout

  // El broker publicará este mensaje si el ESP32 desaparece sin desconectarse bien.
  mqttClient_.setWill(statusTopic_.c_str(), lastWillPayload.c_str(), true, 1);

  resetBackoff();
}

void MqttService::loop(bool networkAvailable) {
  if (!networkAvailable) {
    // Cerrar el socket sin enviar MQTT DISCONNECT para conservar el LWT.
    networkClient_.stop();
    if (mdnsStarted_) {
      MDNS.end();
      mdnsStarted_ = false;
    }
    resetBackoff();
    return;
  }

  mqttClient_.loop();
  if (AppConfig::activityExpired()) {
    return;
  }

  if (!mqttClient_.connected()) {
    if (static_cast<int32_t>(millis() - nextAttemptAtMs_) >= 0) {
      attemptConnection();
    }
    return;
  }

  resetBackoff();

  if (millis() - lastHeartbeatAtMs_ >= AppConfig::HEARTBEAT_INTERVAL_MS) {
    if (!publishStatus("online")) {
      scheduleNextAttempt();
    }
    lastHeartbeatAtMs_ = millis();
  }
}

bool MqttService::connected() {
  return mqttClient_.connected();
}

bool MqttService::publishMeasurement(const String& payload) {
  if (!connected()) {
    Serial.println("[MQTT] No se publicó: el cliente no está conectado.");
    return false;
  }

  // retained=false: una medición histórica no debe quedar como estado permanente.
  // MQTT 2.5.3 espera un PUBACK con el mismo identificador de paquete (QoS 1).
  const bool published =
      mqttClient_.publish(sensorTopic_, payload, false, 1);

  if (published) {
    Serial.printf("[MQTT] Publicado en %s: %s\n", sensorTopic_.c_str(),
                  payload.c_str());
  } else {
    Serial.printf("[MQTT] Falló la publicación. Error=%d\n",
                  static_cast<int>(mqttClient_.lastError()));
    scheduleNextAttempt();
  }

  return published;
}

bool MqttService::resolveBroker(IPAddress& brokerIp) {
  if (brokerIp.fromString(Secrets::MQTT_HOST) && !(brokerIp == IPAddress())) {
    return true;
  }

  String host = Secrets::MQTT_HOST;
  host.toLowerCase();
  if (host.length() <= 6 || !host.endsWith(".local")) {
    Serial.println("[MQTT] MQTT_HOST debe ser un nombre .local o una IPv4 válida.");
    return false;
  }

  if (!mdnsStarted_) {
    if (!MDNS.begin(AppConfig::MQTT_CLIENT_ID)) {
      MDNS.end();
      Serial.println("[mDNS] Falló la inicialización.");
      return false;
    }
    mdnsStarted_ = true;
    Serial.println("[mDNS] Inicializado.");
  }

  Serial.printf("[mDNS] Resolviendo %s...\n", Secrets::MQTT_HOST);
  host.remove(host.length() - 6);  // ESPmDNS espera el nombre sin ".local".
  brokerIp = MDNS.queryHost(host, AppConfig::MDNS_QUERY_TIMEOUT_MS);
  if (brokerIp == IPAddress()) {
    // WiFiGeneric::hostByName puede bloquear 15 s esperando la respuesta.
    // Reservar ese tiempo antes del corte, incluso si queryHost terminó tarde.
    constexpr uint32_t dnsWaitMs = 15'000;
    if (AppConfig::DEEP_SLEEP_ENABLED &&
        (AppConfig::activityExpired() || millis() + dnsWaitMs >= AppConfig::MAX_AWAKE_MS)) {
      return false;
    }
    // lwIP consulta .local desde un puerto UDP efímero y recibe la respuesta por unicast.
    Serial.println("[mDNS] ESPmDNS sin respuesta; consultando con lwIP.");
    host += ".local";
    if (!WiFi.hostByName(host.c_str(), brokerIp)) {
      Serial.printf("[mDNS] No se encontró una IPv4 para %s.\n", Secrets::MQTT_HOST);
      return false;
    }
  }
  Serial.printf("[mDNS] %s -> %s\n", Secrets::MQTT_HOST,
                brokerIp.toString().c_str());
  return true;
}

void MqttService::attemptConnection() {
  IPAddress brokerIp;
  if (!resolveBroker(brokerIp) || AppConfig::activityExpired()) {
    scheduleNextAttempt();
    return;
  }

  Serial.printf("[MQTT] %s a %s:%u...\n",
                hasConnected_ ? "Reconectando" : "Conectando",
                brokerIp.toString().c_str(), AppConfig::MQTT_PORT);
  networkClient_.stop();
  if (!networkClient_.connect(brokerIp, AppConfig::MQTT_PORT,
                              AppConfig::MQTT_TCP_CONNECT_TIMEOUT_MS)) {
    Serial.println("[MQTT] Falló la conexión TCP al broker.");
    scheduleNextAttempt();
    return;
  }

  if (AppConfig::activityExpired()) {
    networkClient_.stop();
    return;
  }

  // El último argumento indica que MQTT reutiliza el socket TCP abierto.
  bool connectedNow = false;
  if (std::strlen(Secrets::MQTT_USERNAME) == 0) {
    connectedNow = mqttClient_.connect(AppConfig::MQTT_CLIENT_ID, true);
  } else {
    connectedNow = mqttClient_.connect(AppConfig::MQTT_CLIENT_ID,
                                       Secrets::MQTT_USERNAME,
                                       Secrets::MQTT_PASSWORD, true);
  }

  if (connectedNow) {
    Serial.println("[MQTT] Conectado al broker Mosquitto.");
    hasConnected_ = true;
    if (!publishStatus("online")) {
      scheduleNextAttempt();
      return;
    }
    resetBackoff();
    lastHeartbeatAtMs_ = millis();
  } else {
    Serial.printf("[MQTT] Conexión fallida. Error=%d, retorno=%d\n",
                  static_cast<int>(mqttClient_.lastError()),
                  static_cast<int>(mqttClient_.returnCode()));
    scheduleNextAttempt();
  }
}

bool MqttService::publishStatus(const char* status) {
  const String payload = PayloadBuilder::buildStatus(status);

  // retained=true: un nuevo suscriptor puede conocer inmediatamente el último estado.
  return mqttClient_.publish(statusTopic_, payload, true, 1);
}

void MqttService::disconnectForSleep() {
  if (connected()) {
    if (publishStatus("sleeping")) {
      if (!mqttClient_.disconnect()) {
        Serial.println("[MQTT] Falló DISCONNECT.");
      }
    } else {
      Serial.println("[MQTT] No se confirmó el estado sleeping.");
    }
  }
  networkClient_.stop();
  if (mdnsStarted_) {
    MDNS.end();
    mdnsStarted_ = false;
  }
}

void MqttService::scheduleNextAttempt() {
  const uint32_t jitterMs = static_cast<uint32_t>(random(0, 500));
  nextAttemptAtMs_ = millis() + backoffMs_ + jitterMs;
  backoffMs_ = min(backoffMs_ * 2, AppConfig::BACKOFF_MAX_MS);
}

void MqttService::resetBackoff() {
  backoffMs_ = AppConfig::BACKOFF_INITIAL_MS;
  nextAttemptAtMs_ = millis();
}
