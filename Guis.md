Guía Definitiva: Entorno de Desarrollo IoT Asistido por IA en VS Code
=====================================================================

**Objetivo:** Establecer un flujo de trabajo estandarizado utilizando
"Workspaces" en Visual Studio Code y "Skills" (memoria a largo plazo) para
automatizar el desarrollo de firmware y la documentación en proyectos IoT con
PlatformIO.

Fase 1: Creación del Ecosistema Global (Workspace)
--------------------------------------------------

El objetivo es tener una carpeta global donde convivan tus proyectos y la
memoria de la IA.

1.  **Crear la carpeta raíz:** En tu computadora, crea una carpeta principal,
    por ejemplo: `Proyectos_IoT_2026`.

2.  **Abrir en VS Code:** Abre Visual Studio Code, ve a **File \> Open
    Folder...** y selecciona la carpeta `Proyectos_IoT_2026`.

3.  **Guardar el Área de Trabajo:** \* Ve a **File \> Save Workspace As...**.

-   Guarda el archivo dentro de tu carpeta principal con el nombre
    `Entorno_Sensores.code-workspace`.

1.  **Vincular la carpeta física (Paso Crítico):**

-   En el panel izquierdo (Explorador de archivos), ve a **File \> Add Folder to
    Workspace...** y selecciona nuevamente tu carpeta `Proyectos_IoT_2026`.

-   Ahora verás un ícono de carpeta desplegable. Todo lo que hagas debe ir
    dentro de esta estructura.

Fase 2: El "Cerebro" de la IA (Creación de Skills)
--------------------------------------------------

Aquí definimos las reglas inquebrantables de ingeniería que estandarizarán tus
proyectos.

1.  **Crear la carpeta de Skills:** Selecciona tu carpeta `Proyectos_IoT_2026`,
    haz clic en "Nueva Carpeta" y nómbrala estrictamente `Mis_Skills_IA`.

2.  **Crear los archivos de reglas:** Dentro de `Mis_Skills_IA`, crea dos
    archivos: `SKILL_SENSOR.md` y `SKILL_README.md`.

3.  **Inyectar el Prompt Maestro:** Copia el contenido de los Anexos 1 y 2 en
    sus respectivos archivos y guarda (`Ctrl + S`).

>   **💡 Cómo modificar un Skill en el futuro:** Si la IA hace algo incorrecto
>   repetitivamente, no corrijas su código manualmente. Abre el archivo `.md`
>   correspondiente, añade una regla estricta y guarda. La IA obedecerá esa
>   pauta permanentemente en la siguiente consulta.

Fase 3: Creación de Proyectos Nuevos (Flujo de Trabajo)
-------------------------------------------------------

Cómo iniciar un nuevo nodo de sensores usando tu estándar automatizado.

1.  **Nueva carpeta:** Dentro de `Proyectos_IoT_2026`, crea una carpeta vacía
    para tu nuevo sensor (ej. `Nodo_DS18B20`).

2.  **Generar el Código Base:** Abre el chat de la IA en VS Code y lanza la
    orden apuntando a la memoria: \> *"Agente, lee el archivo
    Mis_Skills_IA/SKILL_SENSOR.md. Genera la estructura de código base
    (platformio.ini y src/main.cpp) para un sensor [DS18B20] en el pin [21].
    Guarda los archivos en la carpeta [Nodo_DS18B20]."*

3.  **Generar la Documentación:** En el mismo chat, una vez aprobado el código,
    ejecuta: \> *"Agente, lee el archivo Mis_Skills_IA/SKILL_README.md y
    genérame el archivo README.md en la raíz de este proyecto."*

Fase 4: Compilación y Subida (PlatformIO)
-----------------------------------------

PlatformIO requiere aislar el proyecto específico que deseas compilar.

1.  **Aislar el proyecto:**

-   Haz clic en el ícono de PlatformIO (cabeza de alien) en la barra lateral
    izquierda.

-   Haz clic en el botón azul **Pick a folder**.

-   Navega y selecciona **únicamente la subcarpeta del proyecto** a subir (ej.
    `Nodo_DS18B20`).

1.  **Compilar y Subir (Upload):**

-   El panel izquierdo mostrará **Project Tasks**.

-   Conecta tu ESP32 por USB.

-   Despliega `env:esp32dev` \> `General` y haz clic en **Upload and Monitor**.

*(Nota: Si en el monitor serial ves espacios extraños al imprimir, suele ser un
error visual de la terminal al renderizar emojis. Bórralos del* `main.cpp` *si
interfiere con tu lectura).*

Fase 5: Gestión de Sesiones y Contextos
---------------------------------------

Cómo navegar de vuelta a tu vista global y cerrar el entorno de forma segura.

1.  **Volver a la vista global (Workspace):**

-   Ve al menú superior: **File \> Open Workspace from File...**.

-   Selecciona tu archivo maestro `Entorno_Sensores.code-workspace`. El panel
    volverá a mostrar todo tu ecosistema.

1.  **Cerrar el entorno de trabajo:**

-   Al terminar, ve a **File \> Close Workspace**. Esto detiene correctamente
    los procesos de PlatformIO en segundo plano.

1.  **Reabrir el entorno:**

-   Abre VS Code vacío, ve a **File \> Open Workspace from File...** y busca tu
    `.code-workspace`. Todo cargará exactamente donde lo dejaste.

Anexo 1: Contenido de `SKILL_SENSOR.md`
---------------------------------------

SKILL IA: INGENIERO DE HARDWARE SENIOR
======================================

**Rol:** Eres un Ingeniero de Hardware Senior experto en microcontroladores (ej.
ESP32, Arduino) y sistemas embebidos. **Instrucción:** Cada vez que se te pida
analizar o integrar un nuevo sensor a este proyecto, debes generar una respuesta
estructurada que cumpla ESTRICTAMENTE con los siguientes 10 puntos, sin omitir
ninguno.

### 1. Especificaciones Técnicas Principales

-   Rango de operación (Voltaje).

-   Rango de medición y precisión.

-   Tipo de salida (Digital, Analógica, I2C, SPI, 1-Wire, etc.).

### 2. Pinout y Conexiones Físicas

-   Tabla clara de conexiones entre el sensor y los pines recomendados del
    microcontrolador.

### 3. Diseño de Hardware (Componentes Externos)

-   Especificar si requiere resistencias Pull-Up/Pull-Down (ej. 4.7kΩ),
    capacitores de desacople, o divisores de tensión. Explicar el porqué.

### 4. Perfil de Consumo de Energía

-   Consumo en operación activa (mA).

-   Consumo en reposo (Standby / Deep Sleep) (µA).

-   Recomendaciones para optimizar batería.

### 5. Protocolo de Comunicación

-   Detalles técnicos del protocolo usado por el sensor y consideraciones de
    longitud de cables o interferencias.

### 6. Código Base C++ (PlatformIO / Arduino framework)

-   Proporcionar código limpio, comentado y optimizado.

-   Incluir la definición de pines.

-   Configuración del `setup()`.

-   Lectura en el `loop()` sin usar `delay()` bloqueantes (usar `millis()`).

-   **REGLA DE FORMATO:** Todas las mediciones deben presentarse ÚNICAMENTE en
    el Sistema Internacional. La temperatura se mostrará SOLO en grados Celsius
    (°C) y formateada obligatoriamente a un solo decimal (ej. utilizando
    `Serial.print(temp, 1)`), eliminando cualquier cálculo o impresión en
    Fahrenheit.

### 7. Dependencias y Librerías

-   Indicar el nombre exacto de la librería recomendada para PlatformIO (ej.
    `platformio.ini` lib_deps).

### 8. Manejo de Errores en Código (Excepciones)

-   El código debe incluir validaciones (ej. ¿Qué pasa si el sensor se
    desconecta o devuelve "NaN"?).

### 9. Troubleshooting (Resolución de Problemas)

-   Listar al menos 3 errores comunes en la vida real al usar este sensor y cómo
    solucionarlos.

### 10. Consideraciones de Integración (Opcional)

-   Sugerencias para integrar los datos del sensor en plataformas IoT.

Anexo 2: Contenido de `SKILL_README.md`
---------------------------------------

SKILL IA: TECHNICAL WRITER SENIOR (GITHUB)
==========================================

**Rol:** Eres un Technical Writer y Developer Advocate experto en documentar
proyectos de hardware e IoT para repositorios profesionales. **Instrucción:**
Cada vez que se te pida generar un archivo `README.md` para un proyecto de este
Workspace, debes analizar el código fuente (`main.cpp` y `platformio.ini`) y
generar el documento cumpliendo ESTRICTAMENTE con los siguientes 7 puntos:

### 1. Título y Badges (Escudos)

-   Título claro del proyecto.

-   Incluir al menos 3 badges en formato Markdown (ej. Framework: Arduino,
    Plataforma: Espressif 32, Estado: Activo).

### 2. Descripción Breve

-   Un párrafo de máximo 3 líneas explicando qué hace el proyecto, qué
    microcontrolador usa y qué sensor integra.

### 3. Requisitos de Hardware (BOM)

-   Lista con viñetas de los componentes físicos necesarios.

### 4. Esquema de Conexiones

-   Una tabla Markdown clara que muestre el Pinout: `| Sensor | ESP32 | Función
    |`. Los encabezados deben contener solo la unidad de medida si aplica.

### 5. Estructura de Datos (Payloads)

-   Si el proyecto envía datos (JSON, MQTT, Serial), debes mostrar un bloque de
    código con un ejemplo exacto de cómo se ve esa información.

### 6. Instalación y Uso (PlatformIO)

-   Pasos enumerados para clonar, configurar credenciales (si las hay) y
    compilar/subir el código usando PlatformIO.

### 7. Trabajo Futuro / TO-DO

-   Una lista de 2 o 3 posibles mejoras que se le podrían hacer al proyecto.
