# 🌿 Proyectos IoT 2026 — Nodos ESP32 con Sensores

![Framework](https://img.shields.io/badge/Framework-Arduino-00979D?logo=arduino&logoColor=white)
![Platform](https://img.shields.io/badge/Platform-Espressif%20ESP32-E7352C?logo=espressif&logoColor=white)
![Build Tool](https://img.shields.io/badge/Build-PlatformIO-FF6600?logo=platformio&logoColor=white)
![Cloud](https://img.shields.io/badge/Cloud-EMQX%20MQTT%2FTLS-4DBEEF?logo=mqtt&logoColor=white)
![Estado](https://img.shields.io/badge/Estado-Activo-brightgreen)
![Licencia](https://img.shields.io/badge/Licencia-MIT-blue)

---

## 📋 Descripción

Colección de **dos nodos IoT** basados en el microcontrolador **ESP32 DevKit V1** que integran sensores de temperatura y humedad. El proyecto `ESP32_DHT22` implementa un nodo industrial-grade para un **Compostador Comunitario**: lee el sensor DHT22, evalúa umbrales de compostaje termofílico y publica telemetría + alertas vía **MQTT/TLS a EMQX Cloud**, usando ciclos de **Deep Sleep de 30 minutos** para ultra-bajo consumo. El proyecto `Nodo_Temperatura_DS18B20` implementa un nodo de **temperatura de precisión** con el sensor DS18B20 usando protocolo **1-Wire** y lecturas completamente no bloqueantes con `millis()`.

---

## 📁 Estructura del Workspace

```
Proyectos_IoT_2026/
├── ESP32_DHT22/                    ← Nodo Compostador (DHT22 + MQTT + Deep Sleep)
│   ├── src/
│   │   ├── main.cpp                ← Lógica principal (Deep Sleep + MQTT + Alertas)
│   │   └── config.h                ← Credenciales WiFi, MQTT y constantes
│   └── platformio.ini
│
├── Nodo_Temperatura_DS18B20/       ← Nodo de Temperatura Precisión (DS18B20 + 1-Wire)
│   ├── src/
│   │   └── main.cpp                ← Lectura no-bloqueante con validación de errores
│   ├── platformio.ini
│   └── REPORTE_TECNICO_DS18B20.md  ← Informe técnico completo del sensor
│
└── Mis_Skills_IA/                  ← Skills IA del proyecto
    ├── SKILL_README.md
    └── SKILL_SENSOR.md
```

---

## 🔩 Requisitos de Hardware (BOM)

### Proyecto 1 — `ESP32_DHT22` (Nodo Compostador)

| # | Componente | Especificación |
|---|---|---|
| 1 | Microcontrolador | ESP32 DevKit V1 (Dual-Core, 240 MHz) |
| 2 | Sensor | DHT22 (AM2302) — Temperatura y Humedad |
| 3 | Resistencia Pull-Up | 10 kΩ (entre DATA y 3.3V del DHT22) |
| 4 | Fuente de alimentación | USB 5V o LiPo con regulador |
| 5 | Cables Dupont | Macho-Macho / Macho-Hembra |
| 6 | Protoboard | Opcional para prototipado |

### Proyecto 2 — `Nodo_Temperatura_DS18B20`

| # | Componente | Especificación |
|---|---|---|
| 1 | Microcontrolador | ESP32 DevKit V1 (Dual-Core, 240 MHz) |
| 2 | Sensor | DS18B20 — Temperatura Digital Precisión (1-Wire) |
| 3 | Resistencia Pull-Up | **4.7 kΩ** (obligatoria — entre DATA y 3.3V) |
| 4 | Fuente de alimentación | USB 5V |
| 5 | Cables Dupont | Macho-Macho / Macho-Hembra |

---

## 🔌 Esquema de Conexiones

### Proyecto 1 — DHT22 → ESP32

| Sensor DHT22 | ESP32 | Función |
|:---:|:---:|:---|
| Pin 1 (VCC) | 3.3V | Alimentación |
| Pin 2 (DATA) | GPIO 4 | Señal digital (con R 10kΩ a 3.3V) |
| Pin 3 (NC) | — | No conectar |
| Pin 4 (GND) | GND | Tierra |

### Proyecto 2 — DS18B20 → ESP32

| Sensor DS18B20 | ESP32 | Función |
|:---:|:---:|:---|
| Pin 1 (GND) | GND | Tierra |
| Pin 2 (DATA) | GPIO 21 | Bus 1-Wire (con R 4.7kΩ a 3.3V) |
| Pin 3 (VDD) | 3.3V | Alimentación |

> ⚠️ **CRÍTICO:** La resistencia de 4.7 kΩ es **obligatoria** en el bus 1-Wire del DS18B20. Sin ella el sensor no responderá.

---

## 📦 Estructura de Datos (Payloads)

### Tópico de Telemetría — `compost/nodo-01/datos`

Publicado cada 30 minutos al despertar del Deep Sleep.

```json
{
  "device_id"    : "compost-nodo-01",
  "ubicacion"    : "Compostador_Zona1",
  "fw_version"   : "2.0.0",
  "ciclo"        : 42,
  "temperatura_c": 52.3,
  "humedad_pct"  : 61.8,
  "heat_index_c" : 55.1,
  "estado"       : "OK",
  "sensor_valido": true,
  "sleep_min"    : 30
}
```

### Tópico de Alertas — `compost/nodo-01/alertas`

Publicado **solo** cuando los umbrales de compostaje son superados. El mensaje es `retained = true`.

```json
{
  "device_id"    : "compost-nodo-01",
  "codigo"       : "TEMP_ALTA",
  "temperatura_c": 68.5,
  "humedad_pct"  : 55.0,
  "mensaje"      : "Temperatura excede 65°C. Airear la pila inmediatamente con el aireador.",
  "ciclo"        : 42,
  "severidad"    : "ALTA"
}
```

### Códigos de Alerta Definidos

| Código | Severidad | Condición |
|---|:---:|:---|
| `OK` | — | Compost en rango óptimo (40–65 °C, 40–70 %HR) |
| `TEMP_ALTA` | 🔴 ALTA | Temperatura > 65 °C |
| `TEMP_BAJA` | 🟡 MEDIA | Temperatura < 40 °C |
| `HUM_ALTA` | 🟢 BAJA | Humedad > 70 % |
| `HUM_BAJA` | 🟢 BAJA | Humedad < 40 % |
| `SENSOR_ERROR` | 🔴 ALTA | DHT22 no responde tras reintentos |

### Salida Serial — `Nodo_Temperatura_DS18B20`

```
========================================
  Nodo Temperatura DS18B20 - ESP32
  GPIO: 21 | Resolución: 12 bits
  Protocolo: 1-Wire | Framework: Arduino
========================================

✅ Sensores DS18B20 detectados en el bus: 1
✅ Resolución configurada: 12 bits (±0.0625°C)
✅ Sistema listo. Iniciando lecturas...

🌡️  Temperatura: 24.87 °C  |  76.77 °F
🌡️  Temperatura: 24.94 °C  |  76.89 °F
```

---

## 🚀 Instalación y Uso (PlatformIO)

### Prerrequisitos

- [Visual Studio Code](https://code.visualstudio.com/) instalado
- Extensión [PlatformIO IDE](https://platformio.org/install/ide?install=vscode) instalada
- Driver USB del ESP32 instalado ([CP210x](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers) o [CH340](https://www.wch-ic.com/downloads/CH341SER_EXE.html))

### Pasos

1. **Clonar o abrir el workspace**
   ```bash
   # Si tienes el workspace en D:\ANTIGRAVITY\Proyectos_IoT_2026
   # Abre el archivo: Entorno_Sensores.code-workspace en VS Code
   ```

2. **Configurar credenciales** *(solo para `ESP32_DHT22`)*

   Edita el archivo `ESP32_DHT22/src/config.h` con tus datos:
   ```cpp
   #define WIFI_SSID       "Tu_Red_WiFi"
   #define WIFI_PASSWORD   "Tu_Contraseña"
   #define MQTT_BROKER     "tu-cluster.emqx.cloud"
   #define MQTT_PORT       8883
   #define MQTT_USER       "tu_usuario"
   #define MQTT_PASSWORD   "tu_password"
   #define DEVICE_ID       "compost-nodo-01"
   ```

3. **Seleccionar el proyecto en PlatformIO**

   En la barra lateral de PlatformIO, selecciona el entorno correspondiente:
   - `ESP32_DHT22` → env: `esp32dev`
   - `Nodo_Temperatura_DS18B20` → env: `esp32dev`

4. **Compilar el proyecto**
   ```bash
   # Desde la terminal de PlatformIO o usando el botón ✓ Build
   pio run -e esp32dev
   ```

5. **Subir al ESP32** *(conectar el ESP32 por USB primero)*
   ```bash
   pio run -e esp32dev --target upload
   ```

6. **Monitorear el puerto serie**
   ```bash
   pio device monitor --baud 115200
   ```

---

## 🔮 Trabajo Futuro / TO-DO

- [ ] **Dashboard en Node-RED o Grafana**: Conectar el broker EMQX Cloud a un panel de visualización en tiempo real para monitorear los ciclos del compostador con gráficas históricas de temperatura y humedad.

- [ ] **OTA (Over-The-Air Updates)**: Implementar actualización remota del firmware en ambos nodos usando `ArduinoOTA` o `ESP-IDF OTA`, eliminando la necesidad de conexión física para desplegar nuevas versiones.

- [ ] **Expansión multi-sensor**: Aprovechar el bus 1-Wire del `Nodo_Temperatura_DS18B20` para conectar **múltiples sensores DS18B20** en paralelo (hasta 127) y mapear perfiles de temperatura en distintas zonas del compostador con un único GPIO.

---

## 📄 Licencia

Este proyecto está bajo la licencia **MIT**. Consulta el archivo `LICENSE` para más detalles.

---

*Generado con ❤️ por el Agente IA Antigravity — 2026-03-12*
