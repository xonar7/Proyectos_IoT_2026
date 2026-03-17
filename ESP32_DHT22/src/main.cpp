/**
 * ============================================================
 * Proyecto    : Nodo IoT — Compostador Comunitario
 * Descripción : ESP32 + DHT22 con ciclo de Deep Sleep de 30 min.
 *               Al despertar: lee sensor → empaqueta JSON →
 *               conecta WiFi → publica MQTT en EMQX Cloud →
 *               procesa comandos de CONTROL REMOTO →
 *               vuelve a dormir.
 * Cloud       : EMQX Cloud (MQTT sobre TLS, puerto 8883)
 * Versión     : 3.0.0 (con Control Remoto MQTT)
 * Autor       : Antigravity IoT Assistant
 * Fecha       : 2026-03-17
 * ============================================================
 *
 * ARQUITECTURA DE CICLO (Deep Sleep + Control Remoto):
 *
 *   [ Despertar / Boot ]
 *          │
 *          ▼
 *   [ Leer DHT22 ]  ──── FALLO ──► [ alerta sensor_error ] ─┐
 *          │                                                  │
 *          ▼                                                  │
 *   [ Evaluar umbrales compost ]                              │
 *          │                                                  │
 *          ▼                                                  │
 *   [ Conectar WiFi + MQTT ]                                  │
 *          │                                                  │
 *          ▼                                                  │
 *   [ Suscribir tópico CMD ]                                  │
 *          │                                                  │
 *          ▼                                                  │
 *   [ Poll MQTT ~3s ] ──► [ Ejecutar comando remoto ]         │
 *          │                                                  │
 *          ▼                                                  │
 *   [ Publicar datos + alertas ]  ◄───────────────────────────┘
 *          │
 *          ▼
 *   [ Deep Sleep (intervalo ajustable remotamente) ]
 *
 * CONTROL REMOTO — comandos JSON con retain=true en:
 *   Tópico : compost/nodo-01/cmd
 *   Ack    : compost/nodo-01/cmd/ack
 *
 *   {"cmd":"set_sleep","minutos":15}
 *   {"cmd":"set_umbrales","temp_min":40,"temp_max":65,"hum_min":40,"hum_max":70}
 *   {"cmd":"reset_ciclos"}
 *   {"cmd":"status"}
 * ============================================================
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <esp_sleep.h>
#include "config.h"

// ─────────────────────────────────────────────────────────────
// Instancias globales
// ─────────────────────────────────────────────────────────────
DHT              dht(DHT_PIN, DHT_TYPE);
WiFiClientSecure wifiClient;
PubSubClient     mqttClient(wifiClient);

// ─────────────────────────────────────────────────────────────
// RTC Memory — sobreviven al Deep Sleep
// ─────────────────────────────────────────────────────────────

/** @brief Contador de ciclos de 30 min (persiste entre sleeps). */
RTC_DATA_ATTR uint32_t cicloContador = 0;

/** @brief Intervalo de Deep Sleep en minutos (ajustable remotamente). */
RTC_DATA_ATTR uint64_t sleepMinutos = SLEEP_MINUTOS_DEFAULT;

/** @brief Umbral máximo de temperatura para alertas (ajustable remotamente). */
RTC_DATA_ATTR float rtcTempMax = COMPOST_TEMP_OPTIMA_MAX_DEFAULT;

/** @brief Umbral mínimo de temperatura para alertas (ajustable remotamente). */
RTC_DATA_ATTR float rtcTempMin = COMPOST_TEMP_OPTIMA_MIN_DEFAULT;

/** @brief Umbral máximo de humedad para alertas (ajustable remotamente). */
RTC_DATA_ATTR float rtcHumMax  = COMPOST_HUM_OPTIMA_MAX_DEFAULT;

/** @brief Umbral mínimo de humedad para alertas (ajustable remotamente). */
RTC_DATA_ATTR float rtcHumMin  = COMPOST_HUM_OPTIMA_MIN_DEFAULT;

// ─────────────────────────────────────────────────────────────
// Variables de control remoto (no persisten — se procesan en cada ciclo)
// ─────────────────────────────────────────────────────────────

/** @brief true cuando el callback recibió un comando pendiente de procesar. */
static volatile bool   cmdPendiente     = false;

/** @brief Buffer con el payload JSON del comando recibido. */
static char            cmdBuffer[256]   = {};

// ─────────────────────────────────────────────────────────────
// Estructura de datos del compostador
// ─────────────────────────────────────────────────────────────
struct DatosCompost {
    float  temperatura;
    float  humedad;
    float  heatIndex;
    bool   sensorValido;
    String codigoAlerta;    // "OK" | "TEMP_ALTA" | "TEMP_BAJA" | "HUM_ALTA" | "HUM_BAJA" | "SENSOR_ERROR"
    String mensajeAlerta;
};

// ─────────────────────────────────────────────────────────────
// Prototipos
// ─────────────────────────────────────────────────────────────
DatosCompost leerSensor();
void         evaluarUmbralesCompost(DatosCompost &datos);
bool         conectarWiFi();
bool         conectarMQTT();
void         procesarComandosRemotos();
void         procesarComando(const char* payload, unsigned int length);
void         publicarAckComando(const char* cmd, const char* resultado, const char* detalle);
void         publicarDatos(const DatosCompost &datos);
void         publicarAlerta(const DatosCompost &datos);
void         irADormirProfundo();
void         logSerial(const char* nivel, const char* msg);
void         mqttCallback(char* topic, byte* payload, unsigned int length);

// ============================================================
// SETUP — Punto de entrada único (arquitectura Deep Sleep)
//         setup() se ejecuta en CADA ciclo al despertar.
//         loop() nunca llega a correr en condiciones normales.
// ============================================================
void setup() {
    Serial.begin(115200);
    delay(100);

    cicloContador++;

    Serial.println(F("\n╔═══════════════════════════════════════════════╗"));
    Serial.println(F("║  🌿 NODO COMPOSTADOR COMUNITARIO v3.0        ║"));
    Serial.println(F("║     + Control Remoto MQTT                    ║"));
    Serial.println(F("╚═══════════════════════════════════════════════╝"));
    Serial.printf("[INFO] Ciclo #%lu | Sleep: %llu min | Umbrales T:[%.0f-%.0f°C] H:[%.0f-%.0f%%]\n",
                  cicloContador, sleepMinutos,
                  rtcTempMin, rtcTempMax, rtcHumMin, rtcHumMax);

    // ── PASO 1: Leer sensor DHT22 ─────────────────────────
    dht.begin();
    delay(2000);

    DatosCompost datos = leerSensor();

    // ── PASO 2: Evaluar umbrales de compostaje ─────────────
    evaluarUmbralesCompost(datos);

    // ── PASO 3: Conectar WiFi ─────────────────────────────
    if (!conectarWiFi()) {
        logSerial("ERROR", "WiFi fallido. Entrando en Deep Sleep sin publicar.");
        irADormirProfundo();
        return;
    }

    // ── PASO 4: Conectar a EMQX Cloud (MQTT/TLS) ──────────
    wifiClient.setInsecure();
    mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
    mqttClient.setKeepAlive(15);
    mqttClient.setCallback(mqttCallback);
    mqttClient.setBufferSize(512);

    if (!conectarMQTT()) {
        logSerial("ERROR", "MQTT fallido. Entrando en Deep Sleep sin publicar.");
        WiFi.disconnect(true);
        irADormirProfundo();
        return;
    }

    // ── PASO 5: Procesar comandos de control remoto ────────
    procesarComandosRemotos();

    // ── PASO 6: Publicar datos y alertas ──────────────────
    publicarDatos(datos);

    if (datos.codigoAlerta != "OK") {
        publicarAlerta(datos);
    }

    // ── PASO 7: Desconectar limpiamente y dormir ───────────
    mqttClient.disconnect();
    WiFi.disconnect(true);
    delay(200);

    logSerial("INFO", "Publicación completa. Iniciando Deep Sleep...");
    irADormirProfundo();
}

// loop() no se usa en esta arquitectura — el ESP32 siempre duerme
void loop() {}

// ============================================================
// FUNCIÓN: mqttCallback
// Se invoca por PubSubClient cuando llega un mensaje en un
// tópico suscrito. Copia el payload a cmdBuffer y activa la
// bandera cmdPendiente para procesarlo después.
// ============================================================
void mqttCallback(char* topic, byte* payload, unsigned int length) {
    if (strcmp(topic, MQTT_TOPIC_CMD) != 0) return;
    if (length == 0) {
        // Mensaje vacío — es la limpieza del retained, ignorar
        cmdPendiente = false;
        return;
    }

    size_t copyLen = (length < sizeof(cmdBuffer) - 1) ? length : sizeof(cmdBuffer) - 1;
    memcpy(cmdBuffer, payload, copyLen);
    cmdBuffer[copyLen] = '\0';
    cmdPendiente = true;

    Serial.printf("[CMD] Comando recibido (%d bytes): %s\n", length, cmdBuffer);
}

// ============================================================
// FUNCIÓN: procesarComandosRemotos
// Suscribe al tópico de comandos y llama a mqttClient.loop()
// durante MQTT_CMD_POLL_MS para recibir mensajes retenidos.
// Si hay un comando pendiente, lo ejecuta y publica el ACK.
// ============================================================
void procesarComandosRemotos() {
    Serial.println(F("[CMD] Suscribiendo al tópico de control remoto..."));

    if (!mqttClient.subscribe(MQTT_TOPIC_CMD, 1)) {
        logSerial("WARN", "No se pudo suscribir al tópico de comandos");
        return;
    }

    // Pollear MQTT para recibir mensajes retenidos
    uint32_t inicio = millis();
    while (millis() - inicio < MQTT_CMD_POLL_MS) {
        mqttClient.loop();
        delay(50);
    }

    if (!cmdPendiente) {
        Serial.println(F("[CMD] Sin comandos pendientes."));
        return;
    }

    // Procesar el comando recibido
    procesarComando(cmdBuffer, strlen(cmdBuffer));
    cmdPendiente = false;

    // Limpiar el mensaje retenido publicando un payload vacío con retain=true
    mqttClient.publish(MQTT_TOPIC_CMD, "", true);
    Serial.println(F("[CMD] Mensaje retenido eliminado del broker."));
}

// ============================================================
// FUNCIÓN: procesarComando
// Parsea el JSON del comando y ejecuta la acción correspondiente.
//
// Comandos soportados:
//   {"cmd":"set_sleep","minutos":15}
//   {"cmd":"set_umbrales","temp_min":40,"temp_max":65,"hum_min":40,"hum_max":70}
//   {"cmd":"reset_ciclos"}
//   {"cmd":"status"}
// ============================================================
void procesarComando(const char* payload, unsigned int length) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, payload, length);

    if (err) {
        Serial.printf("[CMD] Error parseando JSON: %s\n", err.c_str());
        publicarAckComando("unknown", "ERROR", err.c_str());
        return;
    }

    const char* cmd = doc["cmd"] | "";

    // ── Comando: set_sleep ────────────────────────────────
    if (strcmp(cmd, "set_sleep") == 0) {
        uint64_t nuevoMin = doc["minutos"] | 0ULL;

        if (nuevoMin < SLEEP_MIN_PERMITIDO || nuevoMin > SLEEP_MAX_PERMITIDO) {
            char detalle[64];
            snprintf(detalle, sizeof(detalle),
                     "Rango invalido. Permitido: %llu-%llu min",
                     SLEEP_MIN_PERMITIDO, SLEEP_MAX_PERMITIDO);
            Serial.printf("[CMD] set_sleep rechazado: %s\n", detalle);
            publicarAckComando(cmd, "ERROR", detalle);
            return;
        }

        uint64_t anterior = sleepMinutos;
        sleepMinutos = nuevoMin;
        char detalle[64];
        snprintf(detalle, sizeof(detalle), "Sleep cambiado de %llu a %llu min", anterior, sleepMinutos);
        Serial.printf("[CMD] %s\n", detalle);
        publicarAckComando(cmd, "OK", detalle);
    }

    // ── Comando: set_umbrales ─────────────────────────────
    else if (strcmp(cmd, "set_umbrales") == 0) {
        float newTempMin = doc["temp_min"] | rtcTempMin;
        float newTempMax = doc["temp_max"] | rtcTempMax;
        float newHumMin  = doc["hum_min"]  | rtcHumMin;
        float newHumMax  = doc["hum_max"]  | rtcHumMax;

        if (newTempMin >= newTempMax || newHumMin >= newHumMax) {
            publicarAckComando(cmd, "ERROR", "temp_min/hum_min deben ser menores que temp_max/hum_max");
            return;
        }

        rtcTempMin = newTempMin;
        rtcTempMax = newTempMax;
        rtcHumMin  = newHumMin;
        rtcHumMax  = newHumMax;

        char detalle[128];
        snprintf(detalle, sizeof(detalle),
                 "T:[%.1f-%.1f C] H:[%.1f-%.1f%%]",
                 rtcTempMin, rtcTempMax, rtcHumMin, rtcHumMax);
        Serial.printf("[CMD] set_umbrales aplicado: %s\n", detalle);
        publicarAckComando(cmd, "OK", detalle);
    }

    // ── Comando: reset_ciclos ─────────────────────────────
    else if (strcmp(cmd, "reset_ciclos") == 0) {
        char detalle[48];
        snprintf(detalle, sizeof(detalle), "Ciclos reseteados desde %lu a 0", cicloContador);
        cicloContador = 0;
        Serial.printf("[CMD] %s\n", detalle);
        publicarAckComando(cmd, "OK", detalle);
    }

    // ── Comando: status (solo acuse de recibo) ────────────
    else if (strcmp(cmd, "status") == 0) {
        char detalle[128];
        snprintf(detalle, sizeof(detalle),
                 "ciclo=%lu sleep=%llum T:[%.0f-%.0f] H:[%.0f-%.0f]",
                 cicloContador, sleepMinutos,
                 rtcTempMin, rtcTempMax, rtcHumMin, rtcHumMax);
        Serial.printf("[CMD] status: %s\n", detalle);
        publicarAckComando(cmd, "OK", detalle);
    }

    // ── Comando desconocido ───────────────────────────────
    else {
        char detalle[64];
        snprintf(detalle, sizeof(detalle), "Comando desconocido: '%s'", cmd);
        Serial.printf("[CMD] %s\n", detalle);
        publicarAckComando(cmd, "ERROR", detalle);
    }
}

// ============================================================
// FUNCIÓN: publicarAckComando
// Publica una respuesta JSON al tópico CMD_ACK para confirmar
// la ejecución de un comando de control remoto.
// ============================================================
void publicarAckComando(const char* cmd, const char* resultado, const char* detalle) {
    JsonDocument ack;
    ack["device_id"] = DEVICE_ID;
    ack["cmd"]       = cmd;
    ack["resultado"] = resultado;
    ack["detalle"]   = detalle;
    ack["ciclo"]     = cicloContador;

    char buffer[256];
    serializeJson(ack, buffer, sizeof(buffer));

    Serial.printf("[CMD] ACK → %s\n", buffer);
    mqttClient.publish(MQTT_TOPIC_CMD_ACK, buffer, false);
}

// ============================================================
// FUNCIÓN: leerSensor
// Lee el DHT22 con hasta MAX_REINTENTOS_DHT intentos.
// ============================================================
DatosCompost leerSensor() {
    DatosCompost datos = {NAN, NAN, NAN, false, "SENSOR_ERROR", "Sensor DHT22 no responde"};

    for (uint8_t intento = 1; intento <= MAX_REINTENTOS_DHT; intento++) {
        float hum  = dht.readHumidity();
        float temp = dht.readTemperature();

        if (isnan(hum) || isnan(temp)) {
            Serial.printf("[WARN] Lectura NaN en intento %d/%d\n", intento, MAX_REINTENTOS_DHT);
            delay(500);
            continue;
        }

        if (temp < -40.0f || temp > 80.0f || hum < 0.0f || hum > 100.0f) {
            Serial.printf("[WARN] Rango inválido — Temp: %.1f, Hum: %.1f\n", temp, hum);
            delay(500);
            continue;
        }

        datos.temperatura  = temp;
        datos.humedad      = hum;
        datos.heatIndex    = dht.computeHeatIndex(temp, hum, false);
        datos.sensorValido = true;
        datos.codigoAlerta = "OK";
        datos.mensajeAlerta = "";

        Serial.printf("[DHT22] Temp: %.1f°C | Hum: %.1f%% | HeatIdx: %.1f°C\n",
                      temp, hum, datos.heatIndex);
        return datos;
    }

    logSerial("CRITICO", "DHT22 no responde tras todos los intentos");
    return datos;
}

// ============================================================
// FUNCIÓN: evaluarUmbralesCompost
// Compara temperatura y humedad contra los umbrales almacenados
// en RTC memory (ajustables remotamente).
// ============================================================
void evaluarUmbralesCompost(DatosCompost &datos) {
    if (!datos.sensorValido) return;

    if (datos.temperatura > rtcTempMax) {
        datos.codigoAlerta  = "TEMP_ALTA";
        datos.mensajeAlerta = "Temperatura excede " + String(rtcTempMax, 0) + "°C. Airear la pila inmediatamente.";
        Serial.printf("[ALERTA] %s (%.1f°C)\n", datos.mensajeAlerta.c_str(), datos.temperatura);

    } else if (datos.temperatura < rtcTempMin) {
        datos.codigoAlerta  = "TEMP_BAJA";
        datos.mensajeAlerta = "Temperatura bajo " + String(rtcTempMin, 0) + "°C. Agregar material nitrogenado.";
        Serial.printf("[ALERTA] %s (%.1f°C)\n", datos.mensajeAlerta.c_str(), datos.temperatura);

    } else if (datos.humedad > rtcHumMax) {
        datos.codigoAlerta  = "HUM_ALTA";
        datos.mensajeAlerta = "Humedad excede " + String(rtcHumMax, 0) + "%. Agregar material seco.";
        Serial.printf("[ALERTA] %s (%.1f%%)\n", datos.mensajeAlerta.c_str(), datos.humedad);

    } else if (datos.humedad < rtcHumMin) {
        datos.codigoAlerta  = "HUM_BAJA";
        datos.mensajeAlerta = "Humedad bajo " + String(rtcHumMin, 0) + "%. Regar la pila de compost.";
        Serial.printf("[ALERTA] %s (%.1f%%)\n", datos.mensajeAlerta.c_str(), datos.humedad);

    } else {
        Serial.println(F("[OK] Compost en rango óptimo ✅"));
    }
}

// ============================================================
// FUNCIÓN: conectarWiFi
// ============================================================
bool conectarWiFi() {
    Serial.printf("[WiFi] Conectando a '%s'", WIFI_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    uint32_t inicio = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - inicio > WIFI_TIMEOUT_MS) {
            Serial.println(F(" ✗ TIMEOUT"));
            return false;
        }
        delay(500);
        Serial.print(".");
    }
    Serial.printf(" ✓ IP: %s\n", WiFi.localIP().toString().c_str());
    return true;
}

// ============================================================
// FUNCIÓN: conectarMQTT
// Conecta al broker EMQX Cloud con autenticación y LWT.
// ============================================================
bool conectarMQTT() {
    Serial.printf("[MQTT] Conectando a %s:%d\n", MQTT_BROKER, MQTT_PORT);

    const char* lwt_payload = "{\"status\":\"offline\",\"device_id\":\"" DEVICE_ID "\"}";

    uint32_t inicio = millis();
    while (!mqttClient.connected()) {
        if (millis() - inicio > MQTT_TIMEOUT_MS) {
            Serial.printf("[MQTT] Error: código %d\n", mqttClient.state());
            return false;
        }

        bool conectado = mqttClient.connect(
            MQTT_CLIENT_ID,
            MQTT_USER,
            MQTT_PASSWORD,
            MQTT_TOPIC_STATUS,
            1,
            true,
            lwt_payload
        );

        if (conectado) {
            const char* online_payload = "{\"status\":\"online\",\"device_id\":\"" DEVICE_ID "\"}";
            mqttClient.publish(MQTT_TOPIC_STATUS, online_payload, true);
            Serial.println(F("[MQTT] ✓ Conectado a EMQX Cloud"));
            return true;
        }
        delay(1000);
    }
    return false;
}

// ============================================================
// FUNCIÓN: publicarDatos
// Construye y publica el payload JSON de telemetría.
// Incluye los parámetros actuales de control remoto.
// ============================================================
void publicarDatos(const DatosCompost &datos) {
    JsonDocument doc;

    doc["device_id"]     = DEVICE_ID;
    doc["ubicacion"]     = DEVICE_UBICACION;
    doc["fw_version"]    = FW_VERSION;
    doc["ciclo"]         = cicloContador;
    doc["sleep_min"]     = sleepMinutos;
    doc["sensor_valido"] = datos.sensorValido;
    doc["estado"]        = datos.codigoAlerta;

    if (datos.sensorValido) {
        doc["temperatura_c"] = serialized(String(datos.temperatura, 1));
        doc["humedad_pct"]   = serialized(String(datos.humedad, 1));
        doc["heat_index_c"]  = serialized(String(datos.heatIndex, 1));
    } else {
        doc["temperatura_c"] = nullptr;
        doc["humedad_pct"]   = nullptr;
        doc["heat_index_c"]  = nullptr;
    }

    // Incluir umbrales vigentes para trazabilidad en el dashboard
    JsonObject umbrales = doc["umbrales"].to<JsonObject>();
    umbrales["temp_min"] = rtcTempMin;
    umbrales["temp_max"] = rtcTempMax;
    umbrales["hum_min"]  = rtcHumMin;
    umbrales["hum_max"]  = rtcHumMax;

    char buffer[640];
    size_t n = serializeJson(doc, buffer, sizeof(buffer));

    Serial.printf("[MQTT] Publicando datos (%d bytes) → %s\n", n, MQTT_TOPIC_DATOS);
    Serial.printf("[JSON] %s\n", buffer);

    bool ok = mqttClient.publish(MQTT_TOPIC_DATOS, buffer, false);
    Serial.println(ok ? "[MQTT] ✓ Datos publicados" : "[MQTT] ✗ Fallo al publicar datos");
}

// ============================================================
// FUNCIÓN: publicarAlerta
// ============================================================
void publicarAlerta(const DatosCompost &datos) {
    JsonDocument alerta;

    alerta["device_id"]  = DEVICE_ID;
    alerta["codigo"]     = datos.codigoAlerta;
    alerta["mensaje"]    = datos.mensajeAlerta;
    alerta["ciclo"]      = cicloContador;

    if (datos.codigoAlerta == "TEMP_ALTA" || datos.codigoAlerta == "SENSOR_ERROR") {
        alerta["severidad"] = "ALTA";
    } else if (datos.codigoAlerta == "TEMP_BAJA") {
        alerta["severidad"] = "MEDIA";
    } else {
        alerta["severidad"] = "BAJA";
    }

    if (datos.sensorValido) {
        alerta["temperatura_c"] = serialized(String(datos.temperatura, 1));
        alerta["humedad_pct"]   = serialized(String(datos.humedad, 1));
    }

    char buffer[512];
    size_t n = serializeJson(alerta, buffer, sizeof(buffer));

    Serial.printf("[MQTT] Publicando alerta (%d bytes) → %s\n", n, MQTT_TOPIC_ALERTA);
    bool ok = mqttClient.publish(MQTT_TOPIC_ALERTA, buffer, true);
    Serial.println(ok ? "[MQTT] ✓ Alerta publicada" : "[MQTT] ✗ Fallo al publicar alerta");
}

// ============================================================
// FUNCIÓN: irADormirProfundo
// Usa sleepMinutos de RTC memory (puede ser modificado remotamente).
// ============================================================
void irADormirProfundo() {
    Serial.printf("[SLEEP] Durmiendo por %llu minutos. Hasta la próxima 🌙\n", sleepMinutos);
    Serial.flush();

    esp_sleep_enable_timer_wakeup(MINUTOS_A_US(sleepMinutos));
    esp_deep_sleep_start();
}

// ============================================================
// FUNCIÓN: logSerial
// ============================================================
void logSerial(const char* nivel, const char* msg) {
    Serial.printf("[%s] %s\n", nivel, msg);
}
