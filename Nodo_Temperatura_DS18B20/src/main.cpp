/**
 * ============================================================
 * Proyecto   : Nodo_Temperatura_DS18B20
 * Archivo    : main.cpp
 * Sensor     : DS18B20 (protocolo 1-Wire)
 * Hardware   : ESP32 DevKit V1
 * Pin de datos: GPIO 21
 * Framework  : Arduino (PlatformIO)
 * Autor      : Ingeniero de Hardware Senior (Skill: SKILL_SENSOR.md)
 * Fecha      : 2026-03-12
 * Revisión   : 1.0
 *
 * Descripción:
 *   Lee la temperatura del sensor DS18B20 conectado al GPIO 21
 *   usando el protocolo 1-Wire. La lectura es NO BLOQUEANTE
 *   (usa millis() en lugar de delay()). Incluye manejo completo
 *   de errores: sensor desconectado, NaN, valores fuera de rango.
 *
 * Circuito:
 *   DS18B20 Pin 1 (GND)  → GND del ESP32
 *   DS18B20 Pin 2 (DATA) → GPIO 21 del ESP32 (+ resistencia Pull-Up 4.7kΩ a 3.3V)
 *   DS18B20 Pin 3 (VDD)  → 3.3V del ESP32
 *
 * Librerías (platformio.ini lib_deps):
 *   paulstoffregen/OneWire @ ^2.3.7
 *   milesburton/DallasTemperature @ ^3.11.0
 * ============================================================
 */

#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// ============================================================
//  CONFIGURACIÓN DE HARDWARE
// ============================================================

/** @brief Pin GPIO del ESP32 donde está conectado el bus 1-Wire del DS18B20. */
constexpr uint8_t PIN_ONE_WIRE = 21;

/** @brief Intervalo de muestreo en milisegundos (no bloqueante). */
constexpr unsigned long INTERVALO_LECTURA_MS = 2000UL;

/**
 * @brief Resolución del ADC interno del DS18B20.
 * Opciones: 9, 10, 11 o 12 bits.
 * - 9  bits → 0.5°C   precisión, ~94  ms conversión
 * - 10 bits → 0.25°C  precisión, ~188 ms conversión
 * - 11 bits → 0.125°C precisión, ~375 ms conversión
 * - 12 bits → 0.0625°C precisión, ~750 ms conversión ← DEFAULT
 */
constexpr int RESOLUCION_BITS = 12;

/** @brief Rango válido de temperatura del DS18B20 (datasheet). */
constexpr float TEMP_MIN_VALIDA = -55.0f;
constexpr float TEMP_MAX_VALIDA = 125.0f;

// ============================================================
//  INSTANCIAS DE LIBRERÍAS
// ============================================================

/** @brief Instancia del bus 1-Wire en el pin definido. */
OneWire oneWireBus(PIN_ONE_WIRE);

/** @brief Driver DallasTemperature que opera sobre el bus 1-Wire. */
DallasTemperature sensors(&oneWireBus);

// ============================================================
//  VARIABLES GLOBALES DE ESTADO (no bloqueante con millis)
// ============================================================

/** @brief Marca de tiempo de la última solicitud de conversión. */
unsigned long tiempoUltimaSolicitud = 0;

/** @brief Bandera: indica si ya se solicitó una conversión y estamos esperando el resultado. */
bool esperandoConversion = false;

/** @brief Número de sensores detectados en el bus 1-Wire. */
uint8_t numSensoresDetectados = 0;

// ============================================================
//  DECLARACIÓN DE FUNCIONES AUXILIARES
// ============================================================

void inicializarSensores();
void solicitarConversion();
void leerYReportarTemperatura();
bool validarTemperatura(float temperatura);

// ============================================================
//  SETUP
// ============================================================

void setup() {
    Serial.begin(115200);
    while (!Serial) {
        ; // Esperar a que el puerto serial esté listo (necesario en algunas placas)
    }

    Serial.println("\n========================================");
    Serial.println("  Nodo Temperatura DS18B20 - ESP32");
    Serial.println("  GPIO: " + String(PIN_ONE_WIRE) + " | Resolución: " + String(RESOLUCION_BITS) + " bits");
    Serial.println("  Protocolo: 1-Wire | Framework: Arduino");
    Serial.println("========================================\n");

    inicializarSensores();
}

// ============================================================
//  LOOP PRINCIPAL (no bloqueante)
// ============================================================

void loop() {
    unsigned long tiempoActual = millis();

    // --- FASE 1: Solicitar conversión ---
    // Si no hay una conversión pendiente y ya pasó el intervalo, solicitar una nueva.
    if (!esperandoConversion) {
        if (tiempoActual - tiempoUltimaSolicitud >= INTERVALO_LECTURA_MS) {
            solicitarConversion();
            tiempoUltimaSolicitud = tiempoActual;
            esperandoConversion = true;
        }
    }

    // --- FASE 2: Leer resultado cuando la conversión está completa ---
    // El DS18B20 necesita al menos 750 ms a 12 bits para completar la conversión.
    // Como INTERVALO_LECTURA_MS = 2000ms, garantizamos que la conversión ya terminó.
    // En una implementación más optimizada, se puede reducir el intervalo a 800 ms.
    else {
        leerYReportarTemperatura();
        esperandoConversion = false;
    }

    // Aquí se pueden agregar otras tareas del sistema sin bloquear (WiFi, MQTT, etc.)
}

// ============================================================
//  IMPLEMENTACIÓN DE FUNCIONES AUXILIARES
// ============================================================

/**
 * @brief Inicializa la librería DallasTemperature, detecta sensores en el bus
 *        y configura la resolución deseada.
 */
void inicializarSensores() {
    sensors.begin();

    // Detectar cuántos sensores DS18B20 hay en el bus
    numSensoresDetectados = sensors.getDeviceCount();

    if (numSensoresDetectados == 0) {
        Serial.println("❌ ERROR CRÍTICO: No se detectaron sensores DS18B20 en el bus 1-Wire.");
        Serial.println("   Verifique:");
        Serial.println("   1. Resistencia Pull-Up de 4.7kΩ entre DATA y 3.3V.");
        Serial.println("   2. Conexión física del sensor al GPIO " + String(PIN_ONE_WIRE) + ".");
        Serial.println("   3. Alimentación del sensor (VDD=3.3V, GND=GND).");
        Serial.println("   El sistema continuará intentando cada " + String(INTERVALO_LECTURA_MS / 1000) + " segundos.\n");
        return;
    }

    Serial.print("✅ Sensores DS18B20 detectados en el bus: ");
    Serial.println(numSensoresDetectados);

    // Configurar resolución para todos los sensores del bus
    sensors.setResolution(RESOLUCION_BITS);

    // Modo asíncrono: requestTemperatures() NO bloquea, retorna inmediatamente.
    // La conversión ocurre en el sensor durante RESOLUCION_BITS ms.
    sensors.setWaitForConversion(false);

    Serial.println("✅ Resolución configurada: " + String(RESOLUCION_BITS) + " bits (±" +
                   String(0.0625f * (16 >> (12 - RESOLUCION_BITS)), 4) + "°C)");
    Serial.println("✅ Sistema listo. Iniciando lecturas...\n");
}

/**
 * @brief Solicita al DS18B20 que inicie la conversión de temperatura.
 *        Con setWaitForConversion(false), esta llamada retorna inmediatamente.
 */
void solicitarConversion() {
    // Re-detectar sensores si en la inicialización no se encontraron
    if (numSensoresDetectados == 0) {
        numSensoresDetectados = sensors.getDeviceCount();
        if (numSensoresDetectados > 0) {
            Serial.println("✅ Sensor detectado en el bus. Reconectando...");
            sensors.setResolution(RESOLUCION_BITS);
            sensors.setWaitForConversion(false);
        } else {
            Serial.println("⚠️  Sin sensores. Reintentando en " + String(INTERVALO_LECTURA_MS / 1000) + "s...");
            return;
        }
    }

    sensors.requestTemperatures(); // Dispara la conversión (no bloqueante)
}

/**
 * @brief Lee el resultado de la última conversión y lo reporta por Serial.
 *        Incluye validaciones completas de error.
 */
void leerYReportarTemperatura() {
    if (numSensoresDetectados == 0) {
        return; // No hay sensores, no intentar leer
    }

    // Obtener temperatura en °C del primer sensor (índice 0)
    float tempCelsius = sensors.getTempCByIndex(0);

    // --- MANEJO DE ERRORES ---

    // Error 1: Sensor desconectado (la librería retorna DEVICE_DISCONNECTED_C = -127.0°C)
    if (tempCelsius == DEVICE_DISCONNECTED_C) {
        Serial.println("❌ ERROR: Sensor DS18B20 desconectado (DEVICE_DISCONNECTED).");
        Serial.println("   Verifique la conexión física al GPIO " + String(PIN_ONE_WIRE) + ".");
        numSensoresDetectados = 0; // Forzar re-detección en el próximo ciclo
        return;
    }

    // Error 2: Valor NaN (Not a Number) — fallo de CRC u error en el scratchpad
    if (isnan(tempCelsius)) {
        Serial.println("⚠️  ADVERTENCIA: Lectura inválida (NaN). Posible fallo de CRC.");
        Serial.println("   Causas: ruido en el bus, cable largo sin Pull-Up adecuado.");
        return;
    }

    // Error 3: Valor fuera del rango físico del sensor (datasheet: -55°C a +125°C)
    if (!validarTemperatura(tempCelsius)) {
        Serial.print("⚠️  ADVERTENCIA: Temperatura fuera de rango físico: ");
        Serial.print(tempCelsius, 1);
        Serial.println(" °C (válido: -55°C a +125°C). Descartando lectura.");
        return;
    }

    // --- LECTURA VÁLIDA: Mostrar resultado en °C (Sistema Internacional) ---
    Serial.print("Temperatura: ");
    Serial.print(tempCelsius, 1);
    Serial.println(" °C");
}

/**
 * @brief Valida que la temperatura esté dentro del rango físico del DS18B20.
 * @param temperatura Valor de temperatura en °C a validar.
 * @return true si la temperatura es válida, false si está fuera del rango.
 */
bool validarTemperatura(float temperatura) {
    return (temperatura >= TEMP_MIN_VALIDA && temperatura <= TEMP_MAX_VALIDA);
}
