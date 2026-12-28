# Firmware ESP32 + BME280

Firmware del nodo ambiental real.

## Flujo

`BME280 -> I2C -> ESP32 -> Wi-Fi/MQTT -> Mosquitto`

## Contrato MQTT

Mediciones:

- Topico: `meteo/sensor/<node_id>`
- QoS: 1
- `source`: `real`
- `producer`: `bme280`, `rain_sensor` o `battery_monitor`

Estado/LWT:

- Topico: `meteo/status/<node_id>`
- Retained: si
- `source`: `real`
- `producer`: `bme280`
- `status`: `online`, `offline` (LWT) o `sleeping` (reposo programado)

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
resolvedor mDNS de lwIP, con caché sujeta al TTL. En este core, `hostByName`
espera hasta 16 s si el resolvedor está ocupado y hasta 15 s por la respuesta.
En bajo consumo se omite esa segunda consulta si quedan 15 s o menos hasta
el corte de emergencia. La apertura TCP tiene un límite de
2 segundos. Si falla la resolución, el acceso TCP o la conexión MQTT, el
siguiente intento usa la espera progresiva existente de 1 a 30 segundos más un
pequeño margen aleatorio.

## Sensores opcionales

En `include/AppConfig.h` se habilita cada función por separado. De fábrica
solamente se mide con el BME280, en modo continuo. Aplicar primero la
[migración del consumer y la base](../../infrastructure/meteo-db/README.md#ampliación-de-env_metrics).

Cada ciclo comparte hora UTC, nodo, `source=real`, `schema_version=1.0` y tópico
de mediciones. Cada productor publica su propio JSON sin retención. La clave de
la base incluye `producer`, por lo que las filas pueden compartir timestamp.
Se omiten las métricas desconocidas y las lecturas inválidas. El consumer guarda
los campos ausentes como NULL y conserva tanto el cero como el booleano falso.

### Placa de lluvia

1. Confirmar el conexionado y los niveles de las salidas AO y DO antes de
   conectarlas al ESP32. Usar entradas compatibles con 3,3 V y masa común.
   Poner `RAIN_ENABLED = true` con los canales efectivamente cableados.
2. Con `RAIN_ANALOG_ENABLED` en GPIO34 se obtiene `rain_raw`, promedio redondeado
   de ocho muestras de 12 bits. Registrar valores en seco y mojado. Recién
   entonces asignar a `RAIN_THRESHOLD_RAW` un umbral observado y elegir
   `RAIN_WET_BELOW_THRESHOLD` según la polaridad. Con `std::nullopt` se conserva
   sólo la lectura cruda si no hay comparador.
3. Para usar DO del LM393P activar `RAIN_DIGITAL_ENABLED`, confirmar GPIO27,
   `RAIN_DIGITAL_MODE` y `RAIN_WET_LEVEL` con la placa real. El comparador
   determina `rain_detected` si está habilitado, incluso en modo sólo digital.
   La presencia de agua en la placa es independiente de la precipitación en mm.
4. Activar `RAIN_POWER_CONTROL` sólo con una etapa de conmutación externa.
   GPIO25 controla su entrada de habilitación. Definir `RAIN_ENABLE_LEVEL` y
   medir `RAIN_SETTLE_MS`. La etapa debe quedar apagada por hardware durante
   el arranque y el reposo, cuando el GPIO puede quedar en alta impedancia.

### Tensión de batería

Conectar el divisor de 100 kΩ arriba y 100 kΩ abajo, con 100 nF del punto
medio a masa, en GPIO35. Habilitar `BATTERY_ENABLED` sólo con la conexión
verificada. Una entrada flotante puede parecer válida y requiere detección
externa si se necesita reconocer la desconexión de la batería.

Se espera `BATTERY_SETTLE_MS`, se comprueban los extremos del ADC y se promedian
ocho lecturas de `analogReadMilliVolts`. El intervalo útil adoptado para el
ESP32 clásico es 150–2450 mV en el pin con atenuación máxima. Usar ADC1
para poder medir mientras funciona Wi-Fi.
[Referencia del ADC de Espressif](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/peripherals/adc.html)

`battery_voltage_v = promedio_mV / 1000 × (R_superior + R_inferior) / R_inferior × factor`.
Configurar las resistencias medidas en `BATTERY_R_TOP_OHM` y
`BATTERY_R_BOTTOM_OHM`. Con el factor en 1, comparar con un multímetro en
varios puntos. Ajustar `BATTERY_CALIBRATION_FACTOR` con la relación entre
tensión de referencia y tensión calculada. La magnitud publicada es tensión
en voltios. La capacidad disponible exige caracterización adicional.

### Ciclo de bajo consumo

Activar `DEEP_SLEEP_ENABLED` una vez comprobadas las lecturas en modo continuo.
El nodo inicializa los sensores, conecta Wi-Fi, inicia NTP, espera hora UTC
válida y resuelve el broker por mDNS. El RTC puede conservar la hora entre
despertares. Para calcular el reposo se resta de `SAMPLE_INTERVAL_MS` el tiempo
activo desde el arranque del temporizador del ESP32. Con 8 s activos duerme
aproximadamente 52 s. El arranque y la deriva del reloj introducen variación.

El ciclo deja de iniciar intentos a los 40 s (`ACTIVE_BUDGET_MS`). Un
temporizador independiente pide reposo a los 50 s (`MAX_AWAKE_MS`) si una
operación bloqueante impide salir del bucle. Se reutilizan los reintentos de
Wi-Fi y MQTT. Si falta un PUBACK, se reintentan en RAM sólo los mensajes
pendientes del ciclo, con su hora original. Si una publicación corta la sesión,
se la deja al final para que los otros productores puedan publicar al reconectar.
El broker confirma la recepción
MQTT. La persistencia se verifica por separado en TimescaleDB. Los pendientes
se pierden al dormir si se agotó el presupuesto.

En una sesión sana se confirma `sleeping` retenido con QoS 1 antes de enviar
DISCONNECT, apagar Wi-Fi y poner el BME280 en reposo. El LWT `offline` sigue
indicando pérdida inesperada de sesión. Un corte de emergencia puede activar
el LWT. Si un nodo dormido deja de despertar, el estado retenido puede quedar
en `sleeping`. Verificar también la antigüedad de la última medición.

## Compilacion

Desde la raiz del repositorio:

```bash
python -m platformio run -d firmware/esp32-bme280
```

En el monitor serie a 115200 baudios, verificar la conexión a Wi-Fi, el
resultado de mDNS, la conexión MQTT y una publicación del BME280. Una conexión
MQTT exitosa confirma que el ESP32 alcanzó la dirección anunciada por la
Raspberry Pi. Reiniciar el ESP32 y repetir la verificación.
