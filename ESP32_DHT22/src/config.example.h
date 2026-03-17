/**
 * ============================================================
 * Archivo     : config.h
 * Proyecto    : Nodo IoT — Compostador Comunitario
 * Descripción : Configuración centralizada: credenciales WiFi,
 *               MQTT, constantes de hardware y umbrales de
 *               compostaje. EDITAR este archivo con tus datos.
 * Versión     : 3.0.0 (con Control Remoto MQTT)
 * ============================================================
 *
 * CONTROL REMOTO vía MQTT:
 *   Publica un JSON con retain=true en el tópico de comandos:
 *
 *   Tópico : compost/nodo-01/cmd
 *
 *   Comandos disponibles:
 *
 *   1) Cambiar intervalo de Deep Sleep:
 *      {"cmd":"set_sleep","minutos":15}
 *      Rango válido: 1–120 minutos
 *
 *   2) Ajustar umbrales de compostaje:
 *      {"cmd":"set_umbrales","temp_min":40,"temp_max":65,"hum_min":40,"hum_max":70}
 *
 *   3) Resetear contador de ciclos:
 *      {"cmd":"reset_ciclos"}
 *
 *   4) Solicitar reporte de estado inmediato (ya ocurre en cada ciclo):
 *      {"cmd":"status"}
 *
 *   El dispositivo responde en el tópico: compost/nodo-01/cmd/ack
 *   {"device_id":"compost-nodo-01","cmd":"<cmd>","resultado":"OK|ERROR","detalle":"...","ciclo":N}
 *
 *   NOTA: El comando debe publicarse con retain=true para que el
 *   dispositivo lo reciba al despertar del Deep Sleep.
 *   Tras ejecutarlo, el nodo borra automáticamente el mensaje retenido.
 * ============================================================
 */

#pragma once

// ─────────────────────────────────────────────────────────────
// HARDWARE
// ─────────────────────────────────────────────────────────────

/** @brief Pin GPIO del ESP32 conectado al DATA del DHT22. */
#define DHT_PIN     4

/** @brief Tipo de sensor DHT (DHT22 = AM2302). */
#define DHT_TYPE    DHT22

/** @brief Número máximo de reintentos de lectura del DHT22. */
#define MAX_REINTENTOS_DHT  3

// ─────────────────────────────────────────────────────────────
// WIFI
// ─────────────────────────────────────────────────────────────

/** @brief SSID de la red WiFi. */
#define WIFI_SSID       "Tu_Red_WiFi"

/** @brief Contraseña de la red WiFi. */
#define WIFI_PASSWORD   "Tu_Contraseña"

/** @brief Timeout de conexión WiFi en milisegundos (15 s). */
#define WIFI_TIMEOUT_MS 15000UL

// ─────────────────────────────────────────────────────────────
// MQTT — EMQX Cloud
// ─────────────────────────────────────────────────────────────

/** @brief Dirección del broker MQTT (EMQX Cloud). */
#define MQTT_BROKER     "tu-cluster.emqx.cloud"

/** @brief Puerto MQTT con TLS. */
#define MQTT_PORT       8883

/** @brief Usuario MQTT. */
#define MQTT_USER       "tu_usuario"

/** @brief Contraseña MQTT. */
#define MQTT_PASSWORD   "tu_password"

/** @brief Client-ID único del dispositivo en el broker. */
#define MQTT_CLIENT_ID  "compost-nodo-01-esp32"

/** @brief Timeout de conexión MQTT en milisegundos (10 s). */
#define MQTT_TIMEOUT_MS 10000UL

// ─────────────────────────────────────────────────────────────
// DISPOSITIVO
// ─────────────────────────────────────────────────────────────

/** @brief Identificador único del nodo. */
#define DEVICE_ID       "compost-nodo-01"

/** @brief Ubicación física del nodo. */
#define DEVICE_UBICACION "Compostador_Zona1"

/** @brief Versión del firmware. */
#define FW_VERSION      "3.0.0"

// ─────────────────────────────────────────────────────────────
// TÓPICOS MQTT
// ─────────────────────────────────────────────────────────────

/** @brief Tópico de telemetría principal (publicar datos cada ciclo). */
#define MQTT_TOPIC_DATOS    "compost/nodo-01/datos"

/** @brief Tópico de alertas (retain=true, solo cuando hay desequilibrio). */
#define MQTT_TOPIC_ALERTA   "compost/nodo-01/alertas"

/** @brief Tópico de estado online/offline (LWT). */
#define MQTT_TOPIC_STATUS   "compost/nodo-01/status"

/** @brief Tópico de comandos de control remoto (suscripción). */
#define MQTT_TOPIC_CMD      "compost/nodo-01/cmd"

/** @brief Tópico de acuse de recibo de comandos (publicación). */
#define MQTT_TOPIC_CMD_ACK  "compost/nodo-01/cmd/ack"

// ─────────────────────────────────────────────────────────────
// DEEP SLEEP
// ─────────────────────────────────────────────────────────────

/** @brief Intervalo de Deep Sleep por defecto en minutos. */
#define SLEEP_MINUTOS_DEFAULT   30ULL

/** @brief Intervalo mínimo permitido de Deep Sleep (minutos). */
#define SLEEP_MIN_PERMITIDO     1ULL

/** @brief Intervalo máximo permitido de Deep Sleep (minutos). */
#define SLEEP_MAX_PERMITIDO     120ULL

// Macro para convertir minutos a microsegundos (usado en esp_sleep_enable_timer_wakeup)
#define MINUTOS_A_US(m)     ((uint64_t)(m) * 60ULL * 1000000ULL)

// SLEEP_US y SLEEP_MINUTOS se definen en main.cpp usando la variable RTC
// que puede ser modificada remotamente. Estos defines son los valores por defecto.
#define SLEEP_US        MINUTOS_A_US(SLEEP_MINUTOS_DEFAULT)
#define SLEEP_MINUTOS   SLEEP_MINUTOS_DEFAULT

/** @brief Tiempo máximo de espera de mensajes MQTT tras suscripción (ms). */
#define MQTT_CMD_POLL_MS    3000UL

// ─────────────────────────────────────────────────────────────
// UMBRALES DE COMPOSTAJE TERMOFÍLICO (valores por defecto)
// Ajustables remotamente vía comando set_umbrales
// ─────────────────────────────────────────────────────────────

/** @brief Temperatura máxima óptima del compost (°C). */
#define COMPOST_TEMP_OPTIMA_MAX_DEFAULT  65.0f

/** @brief Temperatura mínima óptima del compost (°C). */
#define COMPOST_TEMP_OPTIMA_MIN_DEFAULT  40.0f

/** @brief Humedad máxima óptima del compost (%). */
#define COMPOST_HUM_OPTIMA_MAX_DEFAULT   70.0f

/** @brief Humedad mínima óptima del compost (%). */
#define COMPOST_HUM_OPTIMA_MIN_DEFAULT   40.0f

// Macros de compatibilidad (usan los valores por defecto cuando no hay RTC override)
#define COMPOST_TEMP_OPTIMA_MAX  COMPOST_TEMP_OPTIMA_MAX_DEFAULT
#define COMPOST_TEMP_OPTIMA_MIN  COMPOST_TEMP_OPTIMA_MIN_DEFAULT
#define COMPOST_HUM_OPTIMA_MAX   COMPOST_HUM_OPTIMA_MAX_DEFAULT
#define COMPOST_HUM_OPTIMA_MIN   COMPOST_HUM_OPTIMA_MIN_DEFAULT
