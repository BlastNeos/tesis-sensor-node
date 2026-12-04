# Firmware ESP32 + BME280

Firmware del nodo ambiental real.

## Flujo

`BME280 -> I2C -> ESP32 -> Wi-Fi/MQTT -> Mosquitto`

## Contrato MQTT

Mediciones:

- Topico: `meteo/sensor/<node_id>`
- QoS: 1
- `source`: `real`
- `producer`: `bme280`

Estado/LWT:

- Topico: `meteo/status/<node_id>`
- Retained: si
- `source`: `real`
- `producer`: `bme280`
- `status`: `online` u `offline`

El mock BME280 utiliza el mismo esquema de mediciones, cambiando solamente
`source` de `real` a `mock`.

## Hardware esperado

- ESP32 / ESP-32S
- BME280 por I2C
- SDA: GPIO 21
- SCL: GPIO 22
- Direccion BME280: `0x76` o `0x77`

Los pines deben confirmarse contra la placa fisica antes de cablear.

## Configuracion

Copiar `include/Secrets.example.h` como `include/Secrets.h` y completar las
credenciales Wi-Fi/MQTT locales.

Configurar `Secrets::MQTT_HOST` en `include/Secrets.h`. El ejemplo usa
`raspberrypi.local`. También se puede indicar una IPv4 explícita. El puerto
MQTT es 1883.

Con un nombre `.local`, el ESP32 inicia mDNS después de conectarse a Wi-Fi y
vuelve a consultar la IPv4 antes de cada intento de conexión MQTT. Al perder Wi-Fi
cierra el socket y reinicia mDNS cuando vuelve a conectarse. Primero consulta
con ESPmDNS durante hasta 2 segundos. Si no obtiene una respuesta, usa el
resolvedor mDNS de lwIP, con el tiempo de espera de Arduino ESP32 (15 segundos)
y la caché sujeta al TTL de la respuesta. La apertura TCP tiene un límite de
2 segundos. Si falla la resolución, el acceso TCP o la conexión MQTT, el
siguiente intento usa la espera progresiva existente de 1 a 30 segundos más un
pequeño margen aleatorio.

## Compilacion

Desde la raiz del repositorio:

```bash
python -m platformio run -d firmware/esp32-bme280
```

En el monitor serie a 115200 baudios, verificar la conexión a Wi-Fi, el
resultado de mDNS, la conexión MQTT y una publicación del BME280. Una conexión
MQTT exitosa confirma que el ESP32 alcanzó la dirección anunciada por la
Raspberry Pi. Reiniciar el ESP32 y repetir la verificación.
