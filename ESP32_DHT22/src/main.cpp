/**
 * ============================================================
 * Proyecto    : Nodo IoT — Compostador Comunitario
 * Descripción : ESP32 + DHT22 con ciclo de Deep Sleep de 30 min.
 *               Al despertar: lee sensor → empaqueta JSON →
 *               conecta WiFi → publica MQTT en EMQX Cloud →
 *               vuelve a dormir.
 * Cloud       : EMQX Cloud (MQTT sobre TLS, puerto 8883)
 * Versión     : 2.0.0
 * Autor       : Antigravity IoT Assistant
 * Fecha       : 2026-03-12
 * ============================================================
 *
 * ARQUITECTURA DE CICLO (Deep Sleep):
 *
 *   [ Despertar / Boot ]
 *          │
 *          ▼
 *   [ Leer DHT22 ]  ──── FALLO ──► [ Publicar alerta "sensor_error" ] ─┐
 *          │                                                             │
 *          ▼                                                             │
 *   [ Evaluar umbrales compost ]                                         │
 *          │                                                             │
 *          ▼                                                             │
 *   [ Conectar WiFi ]                                                    │
 *          │                                                             │
 *          ▼                                                             │
 *   [ Conectar EMQX Cloud ]                                             │
 *          │                                                             │
 *          ▼                                                             │
 *   [ Publicar JSON → MQTT ]  ◄──────────────────────────────────────────┘
 *          │
 *          ▼
 *   [ Deep Sleep 30 min ]
 *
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
DHT             dht(DHT_PIN, DHT_TYPE);
WiFiClientSecure wifiClient;
PubSubClient     mqttClient(wifiClient);

// ─────────────────────────────────────────────────────────────
// RTC Memory: sobrevive al Deep Sleep (counter de ciclos)
// ─────────────────────────────────────────────────────────────
RTC_DATA_ATTR uint32_t cicloContador = 0;   // Incrementa en cada ciclo de 30 min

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
// Prototipos de funciones
// ─────────────────────────────────────────────────────────────
DatosCompost leerSensor();
void         evaluarUmbralesCompost(DatosCompost &datos);
bool         conectarWiFi();
bool         conectarMQTT();
void         publicarDatos(const DatosCompost &datos);
void         publicarAlerta(const DatosCompost &datos);
void         irADormirProfundo();
void         logSerial(const char* nivel, const char* msg);

// ============================================================
// SETUP — Punto de entrada único (arquitectura Deep Sleep)
//         En Deep Sleep, setup() se ejecuta en CADA ciclo.
//         loop() nunca llega a correr en condiciones normales.
// ============================================================
void setup() {
    Serial.begin(115200);
    delay(100);   // Estabilización del UART

    cicloContador++;

    Serial.println(F("\n╔══════════════════════════════════════════╗"));
    Serial.println(F("║  🌿 NODO COMPOSTADOR COMUNITARIO v2.0  ║"));
    Serial.println(F("╚══════════════════════════════════════════╝"));
    Serial.printf("[INFO] Ciclo #%lu — Despertando del Deep Sleep\n", cicloContador);

    // ── PASO 1: Leer sensor DHT22 ─────────────────────────
    dht.begin();
    delay(2000);    // Estabilización obligatoria del DHT22 tras encendido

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
    // Usamos setInsecure() para no cargar certificado raíz en flash.
    // Para producción, cargar el certificado CA de EMQX Cloud.
    wifiClient.setInsecure();
    mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
    mqttClient.setKeepAlive(15);

    if (!conectarMQTT()) {
        logSerial("ERROR", "MQTT fallido. Entrando en Deep Sleep sin publicar.");
        WiFi.disconnect(true);
        irADormirProfundo();
        return;
    }

    // ── PASO 5: Publicar datos y alertas ──────────────────
    publicarDatos(datos);

    if (datos.codigoAlerta != "OK") {
        publicarAlerta(datos);
    }

    // ── PASO 6: Desconectar limpiamente y dormir ───────────
    mqttClient.disconnect();
    WiFi.disconnect(true);
    delay(200);    // Flush de buffers de red

    logSerial("INFO", "Publicación completa. Iniciando Deep Sleep...");
    irADormirProfundo();
}

// loop() no se usa en esta arquitectura — el ESP32 siempre duerme
void loop() {}

// ============================================================
// FUNCIÓN: leerSensor
// Lee el DHT22 con hasta MAX_REINTENTOS_DHT intentos.
// Retorna una estructura DatosCompost con sensorValido = false
// si todos los intentos fallan.
// ============================================================
DatosCompost leerSensor() {
    DatosCompost datos = {NAN, NAN, NAN, false, "SENSOR_ERROR", "Sensor DHT22 no responde"};

    for (uint8_t intento = 1; intento <= MAX_REINTENTOS_DHT; intento++) {
        float hum  = dht.readHumidity();
        float temp = dht.readTemperature();

        // ── Validación NaN (sensor desconectado / cable cortado)
        if (isnan(hum) || isnan(temp)) {
            Serial.printf("[WARN] Lectura NaN en intento %d/%d\n", intento, MAX_REINTENTOS_DHT);
            delay(500);
            continue;
        }

        // ── Validación de rango físico del DHT22
        if (temp < -40.0f || temp > 80.0f || hum < 0.0f || hum > 100.0f) {
            Serial.printf("[WARN] Rango inválido — Temp: %.1f, Hum: %.1f\n", temp, hum);
            delay(500);
            continue;
        }

        // ── Lectura exitosa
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
// Analiza si la temperatura y humedad están en el rango
// óptimo para la descomposición termofílica (40–65°C, 40–70%HR)
// y establece el código de alerta correspondiente.
// ============================================================
void evaluarUmbralesCompost(DatosCompost &datos) {
    if (!datos.sensorValido) return;   // Ya tiene "SENSOR_ERROR"

    // Temperatura — tiene prioridad sobre humedad en las alertas
    if (datos.temperatura > COMPOST_TEMP_OPTIMA_MAX) {
        datos.codigoAlerta  = "TEMP_ALTA";
        datos.mensajeAlerta = "Temperatura excede 65°C. Airear la pila inmediatamente con el aireador.";
        Serial.printf("[ALERTA] %s (%.1f°C)\n", datos.mensajeAlerta.c_str(), datos.temperatura);

    } else if (datos.temperatura < COMPOST_TEMP_OPTIMA_MIN) {
        datos.codigoAlerta  = "TEMP_BAJA";
        datos.mensajeAlerta = "Temperatura bajo 40°C. Agregar material nitrogenado (restos de cocina) y remover.";
        Serial.printf("[ALERTA] %s (%.1f°C)\n", datos.mensajeAlerta.c_str(), datos.temperatura);

    } else if (datos.humedad > COMPOST_HUM_OPTIMA_MAX) {
        datos.codigoAlerta  = "HUM_ALTA";
        datos.mensajeAlerta = "Humedad excede 70%. Agregar material seco (cartón, ramas) y airear.";
        Serial.printf("[ALERTA] %s (%.1f%%)\n", datos.mensajeAlerta.c_str(), datos.humedad);

    } else if (datos.humedad < COMPOST_HUM_OPTIMA_MIN) {
        datos.codigoAlerta  = "HUM_BAJA";
        datos.mensajeAlerta = "Humedad bajo 40%. Regar ligeramente la pila de compost.";
        Serial.printf("[ALERTA] %s (%.1f%%)\n", datos.mensajeAlerta.c_str(), datos.humedad);

    } else {
        Serial.println(F("[OK] Compost en rango óptimo ✅"));
    }
}

// ============================================================
// FUNCIÓN: conectarWiFi
// Intenta conectar al AP con timeout definido en config.h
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
// Conecta al broker EMQX Cloud con autenticación y LWT (Last Will)
// ============================================================
bool conectarMQTT() {
    Serial.printf("[MQTT] Conectando a %s:%d\n", MQTT_BROKER, MQTT_PORT);

    // Last Will and Testament: al desconectarse inesperadamente, el broker
    // publicará este mensaje en el tópico de status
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
            MQTT_TOPIC_STATUS,   // Tópico LWT
            1,                   // QoS LWT
            true,                // Retain LWT
            lwt_payload          // Payload LWT
        );

        if (conectado) {
            // Publicar estado "online" al conectar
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
// Construye y publica el payload JSON de telemetría principal
// en el tópico MQTT_TOPIC_DATOS.
//
// PAYLOAD JSON de ejemplo:
// {
//   "device_id"    : "compost-nodo-01",
//   "ubicacion"    : "Compostador_Zona1",
//   "fw_version"   : "2.0.0",
//   "ciclo"        : 42,
//   "temperatura_c": 52.3,
//   "humedad_pct"  : 61.8,
//   "heat_index_c" : 55.1,
//   "estado"       : "OK",
//   "sensor_valido": true,
//   "sleep_min"    : 30
// }
// ============================================================
void publicarDatos(const DatosCompost &datos) {
    // ArduinoJson 7.x — StaticJsonDocument reemplazado por JsonDocument
    JsonDocument doc;

    doc["device_id"]     = DEVICE_ID;
    doc["ubicacion"]     = DEVICE_UBICACION;
    doc["fw_version"]    = FW_VERSION;
    doc["ciclo"]         = cicloContador;
    doc["sleep_min"]     = SLEEP_MINUTOS;
    doc["sensor_valido"] = datos.sensorValido;
    doc["estado"]        = datos.codigoAlerta;

    if (datos.sensorValido) {
        // Redondear a 1 decimal para ahorrar bytes en payload
        doc["temperatura_c"] = serialized(String(datos.temperatura, 1));
        doc["humedad_pct"]   = serialized(String(datos.humedad, 1));
        doc["heat_index_c"]  = serialized(String(datos.heatIndex, 1));
    } else {
        doc["temperatura_c"] = nullptr;
        doc["humedad_pct"]   = nullptr;
        doc["heat_index_c"]  = nullptr;
    }

    // Serializar a buffer de char
    char buffer[512];
    size_t n = serializeJson(doc, buffer, sizeof(buffer));

    Serial.printf("[MQTT] Publicando datos (%d bytes) → %s\n", n, MQTT_TOPIC_DATOS);
    Serial.printf("[JSON] %s\n", buffer);

    bool ok = mqttClient.publish(MQTT_TOPIC_DATOS, buffer, false);   // retain = false
    Serial.println(ok ? "[MQTT] ✓ Datos publicados" : "[MQTT] ✗ Fallo al publicar datos");
}

// ============================================================
// FUNCIÓN: publicarAlerta
// Construye y publica el payload JSON de alerta en el tópico
// MQTT_TOPIC_ALERTA cuando hay desequilibrio en el compostador.
//
// PAYLOAD JSON de ejemplo:
// {
//   "device_id"   : "compost-nodo-01",
//   "codigo"      : "TEMP_ALTA",
//   "temperatura_c": 68.5,
//   "humedad_pct" : 55.0,
//   "mensaje"     : "Temperatura excede 65°C. Airear la pila...",
//   "ciclo"       : 42,
//   "severidad"   : "ALTA"
// }
// ============================================================
void publicarAlerta(const DatosCompost &datos) {
    JsonDocument alerta;

    alerta["device_id"]    = DEVICE_ID;
    alerta["codigo"]       = datos.codigoAlerta;
    alerta["mensaje"]      = datos.mensajeAlerta;
    alerta["ciclo"]        = cicloContador;

    // Determinar severidad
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
    bool ok = mqttClient.publish(MQTT_TOPIC_ALERTA, buffer, true);   // retain = true → persistente
    Serial.println(ok ? "[MQTT] ✓ Alerta publicada" : "[MQTT] ✗ Fallo al publicar alerta");
}

// ============================================================
// FUNCIÓN: irADormirProfundo
// Configura el temporizador de Wake-Up y ejecuta Deep Sleep.
// ESP32 consumirá ~10–20 µA durante el sueño.
// ============================================================
void irADormirProfundo() {
    Serial.printf("[SLEEP] Durmiendo por %llu minutos. Hasta la próxima 🌙\n", SLEEP_MINUTOS);
    Serial.flush();   // Asegurar que el UART termina de enviar

    esp_sleep_enable_timer_wakeup(SLEEP_US);
    esp_deep_sleep_start();
    // ← El código nunca llega más allá de esta línea
}

// ============================================================
// FUNCIÓN: logSerial (utilitaria)
// ============================================================
void logSerial(const char* nivel, const char* msg) {
    Serial.printf("[%s] %s\n", nivel, msg);
}
