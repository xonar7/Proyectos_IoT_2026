# REPORTE TÉCNICO: Integración Sensor DS18B20 con ESP32
**Rol:** Ingeniero de Hardware Senior  
**Proyecto:** Nodo_Temperatura_DS18B20  
**Microcontrolador:** ESP32 DevKit V1  
**Fecha:** 2026-03-12  
**Revisión:** 1.0  

---

## 1. Especificaciones Técnicas Principales

| Parámetro                   | Valor                                      |
|-----------------------------|--------------------------------------------|
| **Voltaje de operación**    | 3.0 V – 5.5 V (modo estándar) / 3.3 V (modo parásito con ESP32) |
| **Rango de medición**       | -55 °C a +125 °C                           |
| **Precisión**               | ±0.5 °C (en el rango -10 °C a +85 °C)     |
| **Resolución configurable** | 9 bits (0.5 °C) | 10 bits (0.25 °C) | 11 bits (0.125 °C) | **12 bits (0.0625 °C)** — predeterminada |
| **Tipo de salida**          | **Digital — Protocolo 1-Wire (Single Wire)** |
| **Tiempo de conversión**    | 750 ms (a resolución de 12 bits)           |
| **Encapsulado**             | TO-92 (3 pines) / impermeable DS18B20 en sonda de acero |

> **Nota del Ingeniero:** El DS18B20 es un sensor de alta precisión con salida digital, lo que lo hace immune al ruido analógico y elimina la necesidad de un ADC. Es ideal para entornos industriales y aplicaciones de monitoreo remoto.

---

## 2. Pinout y Conexiones Físicas

### Diagrama de pines del DS18B20 (TO-92, vista frontal plana):
```
         DS18B20 (TO-92)
         ┌─────────────┐
    GND  │  1   2   3  │  VDD
      └──┘             └──┐
         └──── DATA ───┘
                │
           → Pin 21 (GPIO21) del ESP32
```

### Tabla de conexiones:

| Pin DS18B20 | Descripción | Conexión en ESP32        |
|-------------|-------------|--------------------------|
| **Pin 1 GND**  | Tierra      | **GND** del ESP32        |
| **Pin 2 DATA** | Datos 1-Wire | **GPIO 21** del ESP32  |
| **Pin 3 VDD**  | Alimentación | **3.3 V** del ESP32     |

> **Importante:** Aunque el DS18B20 soporta hasta 5.5 V, se alimenta con **3.3 V** para ser compatible con los niveles lógicos del ESP32 (que **NO** es tolerante a 5 V en sus GPIOs).

---

## 3. Diseño de Hardware (Componentes Externos)

### Resistencia Pull-Up (OBLIGATORIA)

| Componente         | Valor     | Función                                                                 |
|--------------------|-----------|-------------------------------------------------------------------------|
| **R1 (Pull-Up)**   | **4.7 kΩ** | Conectada entre la línea DATA (GPIO 21) y VDD (3.3 V)               |
| C1 (Opcional)      | 100 nF    | Capacitor de desacople en paralelo con VDD–GND del sensor              |

### ¿Por qué la resistencia de 4.7 kΩ?

El protocolo **1-Wire** es de **colector abierto (open-drain)**. Esto significa que los dispositivos en el bus solo pueden **tirar la línea a GND** (nivel bajo), pero **no pueden forzarla a VDD (nivel alto)**. La resistencia Pull-Up es la encargada de **mantener la línea en estado HIGH** en reposo. Sin ella, la línea flotaría, corrompiéndose toda comunicación.

- **< 4.7 kΩ:** Corriente excesiva → calentamiento, errores de timing.  
- **> 4.7 kΩ:** Señal demasiado débil → errores de lectura, especialmente con cables largos.
- **Con cables > 10 m:** Reducir a **2.2 kΩ** para compensar la capacitancia del cable.

### Esquemático ASCII:

```
 3.3V ──────────┬─────────────────── VDD (Pin 3)
                │
               R1
              4.7kΩ
                │
                ├─────────────────── DATA (Pin 2) ──── GPIO 21 (ESP32)
                │
              (Bus 1-Wire)
 GND  ──────────┴─────────────────── GND (Pin 1)
```

---

## 4. Perfil de Consumo de Energía

| Modo                          | Corriente Típica |
|-------------------------------|------------------|
| **Conversión activa (12 bits)** | **1.5 mA** (durante los 750 ms de conversión) |
| **Reposo (Idle, bus en HIGH)** | **1 µA**          |
| **Modo parásito (sin VDD)**    | Max. 1.5 mA desde la línea DATA |

### Recomendaciones para optimización de batería:

1. **Usar `millis()` en lugar de `delay()`**: El microcontrolador puede realizar otras tareas o entrar en sleep ligero durante los 750 ms de conversión.
2. **Iniciar conversión y leer después**: Usar `sensors.requestTemperatures()` de forma no bloqueante y leer el resultado 750 ms más tarde.
3. **Deep Sleep del ESP32**: Si la tasa de muestreo es baja (ej. 1 lectura/minuto), poner el ESP32 en `esp_deep_sleep()`. El DS18B20 consume solo 1 µA en reposo, así que el consumo total estará dominado por el ESP32.
4. **Reducir resolución**: Bajar de 12 a 9 bits reduce el tiempo de conversión a 94 ms (8x más rápido), ahorrando energía si la precisión de ±0.5 °C es aceptable.

---

## 5. Protocolo de Comunicación

### 1-Wire Protocol

| Característica            | Detalle                                              |
|---------------------------|------------------------------------------------------|
| **Tipo**                  | Half-duplex, serie, síncrono maestro-esclavo        |
| **Velocidad**             | Modo estándar: ~16.3 kbps / Modo sobrevelocidad: ~142 kbps |
| **Topología**             | Bus (múltiples sensores en un solo pin, cada uno con ROM code único de 64 bits) |
| **Alimentación**          | Estándar (3 hilos) o modo parásito (2 hilos, sin VDD externo) |
| **Detección de errores**  | CRC-8 (Dallas/Maxim) para verificar integridad de datos |

### Secuencia de comunicación:
1. **Reset pulse**: El maestro (ESP32) tira el bus a LOW por ≥480 µs.
2. **Presence pulse**: El sensor responde con un pulso LOW de 60–240 µs.
3. **ROM Commands**: Identificar sensor (si hay múltiples) o usar `SKIP ROM` (0xCC) si solo hay uno.
4. **Function Commands**: Iniciar conversión (`0x44`) o leer registro de temperatura (`0xBE`).
5. **Read scratchpad**: 9 bytes de datos con CRC.

### Longitud de cable y interferencias:
- **Hasta 10 m**: Usar 4.7 kΩ Pull-Up, cable blindado CAT5/UTP.
- **10–100 m**: Reducir Pull-Up a 2.2 kΩ, usar par trenzado blindado y ferrite en el cable.
- **Interferencias EMI**: Alejar el cable 1-Wire de cables de potencia (AC, motores). En entornos industriales, usar el DS18B20 en sonda de acero inoxidable con cable blindado.

---

## 6. Código Base C++ (PlatformIO / Arduino framework)

Ver archivo: `src/main.cpp`

Características del código:
- Lectura **no bloqueante** usando `millis()`.
- Manejo de errores completo (sensor desconectado, NaN, valores fuera de rango).
- Impresión por Serial Monitor a 115200 baudios.
- Resolución configurable (12 bits por defecto).
- Preparado para múltiples sensores en el mismo bus.

---

## 7. Dependencias y Librerías

Añadir en `platformio.ini` → sección `lib_deps`:

| Librería                            | Propósito                                      | Repositorio                              |
|-------------------------------------|------------------------------------------------|------------------------------------------|
| `paulstoffregen/OneWire @ ^2.3.7`   | Capa de protocolo físico 1-Wire                | https://github.com/PaulStoffregen/OneWire |
| `milesburton/DallasTemperature @ ^3.11.0` | Driver de alto nivel para el DS18B20   | https://github.com/milesburton/Arduino-Temperature-Control-Library |

> **Advertencia:** La librería `DallasTemperature` **depende** de `OneWire`. Ambas deben declararse en `lib_deps` para garantizar resolución correcta de dependencias en PlatformIO.

---

## 8. Manejo de Errores en Código (Excepciones)

El código en `src/main.cpp` implementa las siguientes validaciones:

| Condición de error               | Causa probable                                  | Respuesta del sistema                         |
|----------------------------------|-------------------------------------------------|-----------------------------------------------|
| `DEVICE_DISCONNECTED_C (-127°C)` | Sensor físicamente desconectado o sin VDD       | Imprime mensaje de error, no actualiza datos  |
| `isnan(temperatura)`             | Fallo en lectura del scratchpad, CRC incorrecto | Imprime advertencia de lectura inválida       |
| `temperatura > 125.0`            | Valor fuera del rango físico del sensor         | Imprime advertencia de valor fuera de rango   |
| `temperatura < -55.0`            | Valor fuera del rango físico del sensor         | Imprime advertencia de valor fuera de rango   |
| Sin sensor detectado en bus      | Pull-Up ausente, cable roto, sensor defectuoso  | Imprime error crítico y cuenta sensores = 0   |

---

## 9. Troubleshooting (Resolución de Problemas)

### Error 1: El sensor devuelve siempre -127°C (DEVICE_DISCONNECTED)
**Causa:** Es el valor de error que retorna la librería DallasTemperature cuando el sensor no responde en el bus 1-Wire.  
**Soluciones:**
- ✅ Verificar que la resistencia Pull-Up de **4.7 kΩ** está instalada entre DATA y 3.3 V.
- ✅ Confirmar que el pin definido en el código (`PIN_ONE_WIRE = 21`) coincide con la conexión física.
- ✅ Medir con multímetro: la línea DATA debe estar en ~3.3 V en reposo. Si está en 0 V, la Pull-Up falta o está cortocircuitada.
- ✅ Probar con otro sensor DS18B20 (pueden dañarse por inversión de polaridad).

### Error 2: El sensor devuelve 85°C al arrancar
**Causa:** 85°C es el valor de **reset por defecto** del registro de temperatura del DS18B20. Ocurre cuando la conversión se lee **antes de completarse** (< 750 ms a 12 bits).  
**Soluciones:**
- ✅ Asegurar que el código espera **al menos 750 ms** entre `requestTemperatures()` y `getTempCByIndex()`. El código provisto usa `millis()` con intervalo de 2000 ms, por lo que este error no debe ocurrir.
- ✅ Verificar que la alimentación del sensor es estable (no en modo parásito con corriente insuficiente).

### Error 3: Lecturas inconsistentes o ruidosas con cable largo
**Causa:** La capacitancia del cable degrada los flancos de la señal 1-Wire, causando errores de CRC.  
**Soluciones:**
- ✅ Reducir la resistencia Pull-Up de 4.7 kΩ a **2.2 kΩ** para cables de 10–50 m.
- ✅ Usar **cable par trenzado blindado** (STP) y conectar el blindaje a GND en un solo extremo.
- ✅ Reducir la resolución del sensor a 9 o 10 bits para disminuir el tiempo de conversión y la susceptibilidad al ruido.
- ✅ Agregar un capacitor de desacople de **100 nF** entre VDD y GND del sensor.

### Error 4: Compilación falla con "No such file or directory" para OneWire.h
**Causa:** Las librerías no están declaradas en `platformio.ini` o no se han descargado.  
**Soluciones:**
- ✅ Verificar que `lib_deps` en `platformio.ini` contiene tanto `paulstoffregen/OneWire` como `milesburton/DallasTemperature`.
- ✅ Ejecutar `pio lib install` o limpiar el proyecto y recompilar (`pio run --target clean`).

### Error 5: Múltiples sensores en el bus, todos devuelven el mismo valor
**Causa:** Se está usando `getTempCByIndex(0)` para todos, o los sensores tienen el mismo ROM address (imposible, pero puede ocurrir con sensores falsificados).  
**Soluciones:**
- ✅ Usar `sensors.getDeviceCount()` para verificar cuántos sensores se detectan.
- ✅ Iterar por dirección ROM única usando `sensors.getAddress()` y `sensors.getTempC(address)`.

---

## 10. Consideraciones de Integración

### A. Escalabilidad del bus 1-Wire
El protocolo 1-Wire permite conectar **múltiples sensores DS18B20 en paralelo usando un solo pin GPIO**. Cada sensor tiene una dirección ROM única de 64 bits grabada en fábrica. Para escalar:
- Usar `sensors.getDeviceCount()` para detectar automáticamente cuántos sensores hay.
- Almacenar las direcciones ROM en un array y realizar lecturas individuales.

### B. Transmisión de datos a plataformas IoT
Los datos de temperatura pueden integrarse fácilmente con:
| Plataforma    | Protocolo recomendado | Librería PlatformIO           |
|---------------|-----------------------|-------------------------------|
| **MQTT Broker** (Mosquitto, HiveMQ) | MQTT | `knolleary/pubsubclient` |
| **ThingsBoard / InfluxDB** | HTTP REST API | `ESP32 HTTPClient (nativo)` |
| **Home Assistant** | MQTT + Autodiscovery | `knolleary/pubsubclient` |
| **AWS IoT / Azure IoT** | MQTT over TLS | `256dpi/arduino-mqtt` |

### C. Almacenamiento local
Para aplicaciones sin conectividad, los datos pueden guardarse en:
- **SPIFFS/LittleFS** del ESP32 (filesystem interno, hasta 3 MB).
- **Tarjeta SD** vía SPI (para aplicaciones de data logging a largo plazo).

### D. Calibración en campo
Si se requiere mayor precisión, implementar un offset de calibración:
```cpp
const float OFFSET_CALIBRACION = 0.0f; // Ajustar tras comparar con termómetro de referencia
float tempCalibrada = tempRaw + OFFSET_CALIBRACION;
```
