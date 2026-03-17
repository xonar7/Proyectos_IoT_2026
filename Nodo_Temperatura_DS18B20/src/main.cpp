/**
 * ============================================================
 * Proyecto   : Nodo_Temperatura_DS18B20
 * Archivo    : main.cpp
 * Sensor     : DS18B20 (protocolo 1-Wire)
 * Hardware   : ESP32 DevKit V1
 * Pin de datos: GPIO 21
 * Framework  : Arduino (PlatformIO)
 * Versión    : 2.0.0 (con WiFi + MQTT + Control Remoto)
 * Autor      : Antigravity IoT Assistant
 * Fecha      : 2026-03-17
 *
 * Descripción:
 *   Lee la temperatura del sensor DS18B20 conectado al GPIO 21
 *   usando el protocolo 1-Wire (lectura NO BLOQUEANTE con millis).
 *   Publica telemetría vía MQTT a EMQX Cloud y suscribe a un
 *   tópico de control remoto para ajustar parámetros en caliente.
 *
 * Circuito:
 *   DS18B20 Pin 1 (GND)  → GND del ESP32
 *   DS18B20 Pin 2 (DATA) → GPIO 21 del ESP32 (+ R Pull-Up 4.7kΩ a 3.3V)
 *   DS18B20 Pin 3 (VDD)  → 3.3V del ESP32
 *
 * ── CONTROL REMOTO ──────────────────────────────────────────
 *   Broker   : EMQX Cloud (MQTT/TLS, puerto 8883)
 *   CMD topic: ds18b20/nodo-01/cmd
 *   ACK topic: ds18b20/nodo-01/cmd/ack
 *   DATA topic: ds18b20/nodo-01/datos
 *   STATUS topic: ds18b20/nodo-01/status
 *
 *   Comandos JSON disponibles:
 *
 *   1) Cambiar intervalo de muestreo:
 *      {"cmd":"set_interval","segundos":5}  (rango: 1–3600 s)
 *
 *   2) Cambiar resolución del sensor:
 *      {"cmd":"set_resolution","bits":12}   (9 | 10 | 11 | 12)
 *
 *   3) Activar/desactivar publicación MQTT:
 *      {"cmd":"set_publish","activo":true}
 *
 *   4) Solicitar lectura inmediata:
 *      {"cmd":"read_now"}
 *
 *   5) Solicitar estado del sistema:
 *      {"cmd":"status"}
 *
 * Librerías (platformio.ini lib_deps):
 *   paulstoffregen/OneWire @ ^2.3.7
 *   milesburton/DallasTemperature @ ^3.11.0
 *   knolleary/PubSubClient @ ^2.8.0
 *   bblanchon/ArduinoJson @ ^7.2.0
 * ============================================================
 */

#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// ============================================================
//  CONFIGURACIÓN — Editar con tus datos antes de subir
// ============================================================

// ── WiFi ─────────────────────────────────────────────────────
#define WIFI_SSID           "Tu_Red_WiFi"
#define WIFI_PASSWORD       "Tu_Contraseña"
#define WIFI_TIMEOUT_MS     15000UL

// ── MQTT / EMQX Cloud ────────────────────────────────────────
#define MQTT_BROKER         "tu-cluster.emqx.cloud"
#define MQTT_PORT           8883
#define MQTT_USER           "tu_usuario"
#define MQTT_PASSWORD_STR   "tu_password"
#define MQTT_CLIENT_ID      "ds18b20-nodo-01-esp32"
#define MQTT_KEEPALIVE_S    60
#define MQTT_TIMEOUT_MS     10000UL

// ── Tópicos ───────────────────────────────────────────────────
#define DEVICE_ID           "ds18b20-nodo-01"
#define MQTT_TOPIC_DATOS    "ds18b20/nodo-01/datos"
#define MQTT_TOPIC_STATUS   "ds18b20/nodo-01/status"
#define MQTT_TOPIC_CMD      "ds18b20/nodo-01/cmd"
#define MQTT_TOPIC_CMD_ACK  "ds18b20/nodo-01/cmd/ack"
#define FW_VERSION          "2.0.0"

// ── Hardware ─────────────────────────────────────────────────
constexpr uint8_t PIN_ONE_WIRE = 21;

// ── Valores por defecto ───────────────────────────────────────
constexpr unsigned long INTERVALO_DEFAULT_MS    = 2000UL;    // 2 segundos
constexpr unsigned long INTERVALO_MIN_MS        = 1000UL;    // 1 segundo
constexpr unsigned long INTERVALO_MAX_MS        = 3600000UL; // 1 hora
constexpr int           RESOLUCION_DEFAULT_BITS = 12;

/** @brief Rango válido de temperatura del DS18B20 (datasheet). */
constexpr float TEMP_MIN_VALIDA = -55.0f;
constexpr float TEMP_MAX_VALIDA = 125.0f;

// ============================================================
//  INSTANCIAS
// ============================================================
OneWire           oneWireBus(PIN_ONE_WIRE);
DallasTemperature sensors(&oneWireBus);
WiFiClientSecure  wifiClient;
PubSubClient      mqttClient(wifiClient);

// ============================================================
//  ESTADO DEL SISTEMA (ajustable remotamente)
// ============================================================

/** @brief Intervalo de muestreo actual en ms (ajustable con set_interval). */
unsigned long intervaloLecturaMs = INTERVALO_DEFAULT_MS;

/** @brief Resolución del sensor en bits (ajustable con set_resolution). */
int resolucionBits = RESOLUCION_DEFAULT_BITS;

/** @brief Publicar lecturas por MQTT (toggle con set_publish). */
bool mqttPublishActivo = true;

/** @brief Número de sensores detectados en el bus. */
uint8_t numSensoresDetectados = 0;

// ── Temporización no bloqueante ───────────────────────────────
unsigned long tiempoUltimaSolicitud  = 0;
bool          esperandoConversion    = false;

// ── Reconexión MQTT no bloqueante ────────────────────────────
unsigned long tiempoUltimaReconexion = 0;
constexpr unsigned long MQTT_RECONEXION_INTERVALO_MS = 5000UL;

// ── Contador de lecturas ─────────────────────────────────────
static uint32_t lecturaContador = 0;

// ============================================================
//  DECLARACIÓN DE FUNCIONES
// ============================================================
void inicializarSensores();
void conectarWiFi();
bool conectarMQTT();
void mantenerConexiones();
void solicitarConversion();
void leerYPublicarTemperatura();
bool validarTemperatura(float temperatura);
void publicarEstado(const char* status);
void mqttCallback(char* topic, byte* payload, unsigned int length);
void procesarComando(const char* payload, unsigned int length);
void publicarAck(const char* cmd, const char* resultado, const char* detalle);
void publicarLectura(float tempC);

// ============================================================
//  SETUP
// ============================================================
void setup() {
    Serial.begin(115200);
    while (!Serial) { ; }

    Serial.println("\n========================================================");
    Serial.println("  Nodo Temperatura DS18B20 v2.0 - ESP32");
    Serial.println("  GPIO: " + String(PIN_ONE_WIRE) + " | Res: " + String(resolucionBits) + " bits");
    Serial.println("  MQTT Control Remoto activo");
    Serial.println("========================================================\n");

    inicializarSensores();
    conectarWiFi();

    wifiClient.setInsecure();
    mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
    mqttClient.setKeepAlive(MQTT_KEEPALIVE_S);
    mqttClient.setCallback(mqttCallback);
    mqttClient.setBufferSize(512);

    conectarMQTT();
}

// ============================================================
//  LOOP PRINCIPAL (no bloqueante)
// ============================================================
void loop() {
    // Mantener conexiones WiFi y MQTT activas
    mantenerConexiones();

    unsigned long tiempoActual = millis();

    // ── Fase 1: Solicitar conversión ──────────────────────
    if (!esperandoConversion) {
        if (tiempoActual - tiempoUltimaSolicitud >= intervaloLecturaMs) {
            solicitarConversion();
            tiempoUltimaSolicitud = tiempoActual;
            esperandoConversion   = true;
        }
    }
    // ── Fase 2: Leer resultado cuando la conversión terminó ─
    else {
        leerYPublicarTemperatura();
        esperandoConversion = false;
    }

    // Procesar mensajes MQTT entrantes (comandos)
    mqttClient.loop();
}

// ============================================================
//  FUNCIÓN: mqttCallback
//  Recibe mensajes del broker. Filtra el tópico CMD y
//  delega a procesarComando().
// ============================================================
void mqttCallback(char* topic, byte* payload, unsigned int length) {
    if (strcmp(topic, MQTT_TOPIC_CMD) != 0) return;
    if (length == 0) return;

    char buf[256] = {};
    size_t copyLen = (length < sizeof(buf) - 1) ? length : sizeof(buf) - 1;
    memcpy(buf, payload, copyLen);
    buf[copyLen] = '\0';

    Serial.printf("[CMD] Recibido (%d bytes): %s\n", length, buf);
    procesarComando(buf, copyLen);
}

// ============================================================
//  FUNCIÓN: procesarComando
//  Parsea JSON y ejecuta el comando de control remoto.
// ============================================================
void procesarComando(const char* payload, unsigned int length) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload, length);
    if (err) {
        Serial.printf("[CMD] Error JSON: %s\n", err.c_str());
        publicarAck("unknown", "ERROR", err.c_str());
        return;
    }

    const char* cmd = doc["cmd"] | "";

    // ── set_interval ─────────────────────────────────────
    if (strcmp(cmd, "set_interval") == 0) {
        unsigned long nuevoSeg = doc["segundos"] | 0UL;
        unsigned long nuevoMs  = nuevoSeg * 1000UL;

        if (nuevoMs < INTERVALO_MIN_MS || nuevoMs > INTERVALO_MAX_MS) {
            publicarAck(cmd, "ERROR", "Rango valido: 1-3600 segundos");
            return;
        }

        char detalle[64];
        snprintf(detalle, sizeof(detalle),
                 "Intervalo: %lus → %lus",
                 intervaloLecturaMs / 1000, nuevoSeg);
        intervaloLecturaMs = nuevoMs;
        Serial.printf("[CMD] %s\n", detalle);
        publicarAck(cmd, "OK", detalle);
    }

    // ── set_resolution ───────────────────────────────────
    else if (strcmp(cmd, "set_resolution") == 0) {
        int nuevaBits = doc["bits"] | 0;

        if (nuevaBits < 9 || nuevaBits > 12) {
            publicarAck(cmd, "ERROR", "Valores validos: 9, 10, 11 o 12 bits");
            return;
        }

        resolucionBits = nuevaBits;
        sensors.setResolution(resolucionBits);

        char detalle[48];
        snprintf(detalle, sizeof(detalle), "Resolucion: %d bits", resolucionBits);
        Serial.printf("[CMD] %s\n", detalle);
        publicarAck(cmd, "OK", detalle);
    }

    // ── set_publish ──────────────────────────────────────
    else if (strcmp(cmd, "set_publish") == 0) {
        mqttPublishActivo = doc["activo"] | mqttPublishActivo;

        char detalle[48];
        snprintf(detalle, sizeof(detalle),
                 "Publicacion MQTT: %s", mqttPublishActivo ? "ACTIVA" : "PAUSADA");
        Serial.printf("[CMD] %s\n", detalle);
        publicarAck(cmd, "OK", detalle);
    }

    // ── read_now ─────────────────────────────────────────
    else if (strcmp(cmd, "read_now") == 0) {
        publicarAck(cmd, "OK", "Lectura inmediata en curso");
        tiempoUltimaSolicitud = 0;
        esperandoConversion   = false;
    }

    // ── status ───────────────────────────────────────────
    else if (strcmp(cmd, "status") == 0) {
        char detalle[128];
        snprintf(detalle, sizeof(detalle),
                 "sensores=%d res=%dbits intervalo=%lus publish=%s lecturas=%lu",
                 numSensoresDetectados, resolucionBits,
                 intervaloLecturaMs / 1000,
                 mqttPublishActivo ? "si" : "no",
                 lecturaContador);
        publicarAck(cmd, "OK", detalle);
    }

    // ── desconocido ──────────────────────────────────────
    else {
        char detalle[64];
        snprintf(detalle, sizeof(detalle), "Comando desconocido: '%s'", cmd);
        Serial.printf("[CMD] %s\n", detalle);
        publicarAck(cmd, "ERROR", detalle);
    }
}

// ============================================================
//  FUNCIÓN: publicarAck
// ============================================================
void publicarAck(const char* cmd, const char* resultado, const char* detalle) {
    if (!mqttClient.connected()) return;

    JsonDocument ack;
    ack["device_id"] = DEVICE_ID;
    ack["cmd"]       = cmd;
    ack["resultado"] = resultado;
    ack["detalle"]   = detalle;
    ack["lecturas"]  = lecturaContador;

    char buffer[256];
    serializeJson(ack, buffer, sizeof(buffer));

    Serial.printf("[CMD] ACK → %s\n", buffer);
    mqttClient.publish(MQTT_TOPIC_CMD_ACK, buffer, false);
}

// ============================================================
//  FUNCIÓN: publicarLectura
// ============================================================
void publicarLectura(float tempC) {
    if (!mqttClient.connected() || !mqttPublishActivo) return;

    JsonDocument doc;
    doc["device_id"]     = DEVICE_ID;
    doc["fw_version"]    = FW_VERSION;
    doc["temperatura_c"] = serialized(String(tempC, 4));
    doc["temperatura_f"] = serialized(String(tempC * 9.0f / 5.0f + 32.0f, 4));
    doc["resolucion"]    = resolucionBits;
    doc["lectura"]       = lecturaContador;

    char buffer[256];
    size_t n = serializeJson(doc, buffer, sizeof(buffer));

    bool ok = mqttClient.publish(MQTT_TOPIC_DATOS, buffer, false);
    if (!ok) {
        Serial.println(F("[MQTT] ✗ Fallo al publicar temperatura"));
    }
    (void)n;
}

// ============================================================
//  FUNCIÓN: publicarEstado
// ============================================================
void publicarEstado(const char* status) {
    if (!mqttClient.connected()) return;
    char payload[96];
    snprintf(payload, sizeof(payload),
             "{\"status\":\"%s\",\"device_id\":\"%s\",\"fw\":\"%s\"}",
             status, DEVICE_ID, FW_VERSION);
    mqttClient.publish(MQTT_TOPIC_STATUS, payload, true);
}

// ============================================================
//  FUNCIÓN: inicializarSensores
// ============================================================
void inicializarSensores() {
    sensors.begin();
    numSensoresDetectados = sensors.getDeviceCount();

    if (numSensoresDetectados == 0) {
        Serial.println("❌ ERROR: No se detectaron sensores DS18B20.");
        Serial.println("   Verifique Pull-Up 4.7kΩ y conexión al GPIO " + String(PIN_ONE_WIRE));
        return;
    }

    Serial.print("✅ Sensores DS18B20 detectados: ");
    Serial.println(numSensoresDetectados);

    sensors.setResolution(resolucionBits);
    sensors.setWaitForConversion(false);   // Modo asíncrono (no bloqueante)

    Serial.println("✅ Resolución: " + String(resolucionBits) + " bits");
    Serial.println("✅ Intervalo de muestreo: " + String(intervaloLecturaMs / 1000) + " s");
    Serial.println("✅ Sistema listo. Iniciando lecturas + MQTT...\n");
}

// ============================================================
//  FUNCIÓN: conectarWiFi (bloqueante — solo en setup)
// ============================================================
void conectarWiFi() {
    Serial.printf("[WiFi] Conectando a '%s'", WIFI_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    uint32_t inicio = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - inicio > WIFI_TIMEOUT_MS) {
            Serial.println(F(" ✗ TIMEOUT — operando sin WiFi"));
            return;
        }
        delay(500);
        Serial.print(".");
    }
    Serial.printf(" ✓ IP: %s\n", WiFi.localIP().toString().c_str());
}

// ============================================================
//  FUNCIÓN: conectarMQTT
// ============================================================
bool conectarMQTT() {
    if (WiFi.status() != WL_CONNECTED) return false;
    Serial.printf("[MQTT] Conectando a %s:%d\n", MQTT_BROKER, MQTT_PORT);

    const char* lwt = "{\"status\":\"offline\",\"device_id\":\"" DEVICE_ID "\"}";

    uint32_t inicio = millis();
    while (!mqttClient.connected()) {
        if (millis() - inicio > MQTT_TIMEOUT_MS) {
            Serial.printf("[MQTT] Timeout. Estado: %d\n", mqttClient.state());
            return false;
        }
        if (mqttClient.connect(MQTT_CLIENT_ID, MQTT_USER, MQTT_PASSWORD_STR,
                               MQTT_TOPIC_STATUS, 1, true, lwt)) {
            publicarEstado("online");
            mqttClient.subscribe(MQTT_TOPIC_CMD, 1);
            Serial.println(F("[MQTT] ✓ Conectado. Suscrito al tópico CMD."));
            return true;
        }
        delay(1000);
    }
    return false;
}

// ============================================================
//  FUNCIÓN: mantenerConexiones (no bloqueante)
// ============================================================
void mantenerConexiones() {
    if (WiFi.status() != WL_CONNECTED) {
        WiFi.reconnect();
        return;
    }

    if (!mqttClient.connected()) {
        unsigned long ahora = millis();
        if (ahora - tiempoUltimaReconexion >= MQTT_RECONEXION_INTERVALO_MS) {
            tiempoUltimaReconexion = ahora;
            const char* lwt = "{\"status\":\"offline\",\"device_id\":\"" DEVICE_ID "\"}";
            if (mqttClient.connect(MQTT_CLIENT_ID, MQTT_USER, MQTT_PASSWORD_STR,
                                   MQTT_TOPIC_STATUS, 1, true, lwt)) {
                publicarEstado("online");
                mqttClient.subscribe(MQTT_TOPIC_CMD, 1);
                Serial.println(F("[MQTT] ✓ Reconectado."));
            } else {
                Serial.printf("[MQTT] Fallo reconexión. Estado: %d\n", mqttClient.state());
            }
        }
    }
}

// ============================================================
//  FUNCIÓN: solicitarConversion
// ============================================================
void solicitarConversion() {
    if (numSensoresDetectados == 0) {
        numSensoresDetectados = sensors.getDeviceCount();
        if (numSensoresDetectados > 0) {
            sensors.setResolution(resolucionBits);
            sensors.setWaitForConversion(false);
            Serial.println("✅ Sensor recuperado.");
        } else {
            Serial.println("⚠️  Sin sensores. Reintentando...");
            return;
        }
    }
    sensors.requestTemperatures();
}

// ============================================================
//  FUNCIÓN: leerYPublicarTemperatura
// ============================================================
void leerYPublicarTemperatura() {
    if (numSensoresDetectados == 0) return;

    float tempC = sensors.getTempCByIndex(0);

    if (tempC == DEVICE_DISCONNECTED_C) {
        Serial.println("❌ ERROR: Sensor DS18B20 desconectado.");
        numSensoresDetectados = 0;
        return;
    }

    if (isnan(tempC)) {
        Serial.println("⚠️  Lectura inválida (NaN). Fallo de CRC.");
        return;
    }

    if (!validarTemperatura(tempC)) {
        Serial.printf("⚠️  Temperatura fuera de rango: %.1f °C\n", tempC);
        return;
    }

    lecturaContador++;
    float tempF = tempC * 9.0f / 5.0f + 32.0f;

    Serial.printf("🌡️  Temp: %.4f °C  |  %.4f °F  |  lectura #%lu\n",
                  tempC, tempF, lecturaContador);

    publicarLectura(tempC);
}

// ============================================================
//  FUNCIÓN: validarTemperatura
// ============================================================
bool validarTemperatura(float temperatura) {
    return (temperatura >= TEMP_MIN_VALIDA && temperatura <= TEMP_MAX_VALIDA);
}
