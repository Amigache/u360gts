# Auditoría de código — u360gts ESP32-P4 (Guition JC4880P443)

| | |
|---|---|
| **Fecha** | 16–17 de diciembre de 2026 |
| **Proyecto** | u360gts — Antenna Tracker FPV para ESP32-P4 (placa Guition JC4880P443) |
| **Entorno** | PlatformIO, plataforma pioarduino `platform-espressif32` 55.03.37, framework Arduino core 3.3.7 (ESP-IDF 5.5), toolchain RISC-V GCC 14.2.0 |
| **Estado del repo auditado** | rama con commits hasta `8f4f3e1`; cambios sin commitear en `src/lcd/st7701_lcd.cpp`; fichero sin trackear `src/idf_component.yml` |
| **Alcance** | Solo análisis — **no se ha modificado código** como parte de esta auditoría |

---

## 1. Resumen ejecutivo

El proyecto es un port a ESP32-P4 del firmware open source **u360gts** (amv-open360tracker-32bits, GPL), a su vez derivado de **Cleanflight/Betaflight**. En realidad son **dos sistemas paralelos** que conviven (§2.3): el RX/tracker original (`src/u360gts/tracker/`) y el framework TX de Cleanflight (`telemetry/`, `flight/`, `io/`, `sensors/`, `config/`…). La capa de port (aplicación, drivers ESP32-P4, LCD táctil ST7701, táctil GT911, audio, Wi-Fi) está bien escrita en líneas generales, pero el firmware arrastra una masa de código heredado (229.474 líneas en `src/u360gts/`) con problemas estructurales serios. **El firmware enlaza hoy únicamente gracias a `-fcommon` + `--gc-sections` + nueve flags `-Wno-*`.**

**Bugs funcionales activos (afectan al vuelo):**

- **Parser GPS (TinyGPS) con cuatro bugs**: los centinelas `GPS_INVALID_F_*` valen 0.0f (inicializadores comentados), `f_hdop()` no tiene `return` (UB), `f_get_position()` comprueba `lat` donde debe comprobar `lon`, y las funciones de navegación (`sin/cos/sqrt/atan2`) se llaman sin `<math.h>` → resultados basura (§5.10).
- **Lazo auto-referencial RX↔TX en MFD**: `azimuth`/`distance` están fusionados por `-fcommon` entre el parser RX y el emisor TX; el TX sobrescribe el estado RX cada 125 ms (§5.11).
- **`failureMode` congela el dispositivo** en bucle infinito sin watchdog (ninguna estrategia de watchdog en todo `src/`), alcanzable tras un fallo de escritura NVS en pleno vuelo (§5.7).
- **`Serial0` sin timeout de TX** puede bloquear el lazo principal si el host UART0 no drena (§5.8).
- **Monitorización de batería inerte en silencio**: `vbat` siempre 0 (stub ADC + `adcInit` nunca ejecutado) y `delay(40)` bloqueante en cada iteración del lazo de control (§5.14).
- **Telemetría MSP solo-TX pese a `SERIAL_RX` activo**: la ruta RX está deshabilitada por código comentado y ~75 % de `serial_msp.c` está muerto (§5.15).

**Problemas estructurales:**

- **Definiciones de globales en cabeceras** — `config/config.h` (6), `tracker/TinyGPS.h` (36, sin guarda), `tracker/gps_estimation.h` (3, sin guarda) — más enums "colgantes" que declaran variables (`flight/mixer.h`, `io/gps.c`). Sin `-fcommon`, el enlace falla con errores de definición múltiple (§5.1, §5.2).
- **Símbolos huérfanos** que solo sobreviven por `--gc-sections`: PPM (`rx.c`), `mwDisarm`/`mwArm` y compañía (`mw.h`), externos de calibración de acelerómetro (`acceleration.c`), `imuUpdate`, `calcTargetDistanceAndHeading`/`setHome` (§5.3, §5.12).
- **~107.900 líneas de MAVLink vendorizado que nunca se compilan** (17 dialectos, test suites, XML) — 52 % del vendor, 47 % de `src/u360gts/` (§5.4).
- **521 warnings de compilación**, en su mayoría ocultados por 9 flags `-Wno-*` en `platformio.ini`; 107 de ellos son puro ruido de flags inválidos en C++ (§4).
- **Código muerto verificable en todas las capas**: stubs que nadie llama, ruta LCD RGB inalcanzable, ficheros vacíos, módulos `flight/` muertos (gtune, altitudehold), y en I/O/sensores/RX ~4.600-5.100 líneas muertas (blackbox 100 %, ledstrip, 1-Wire, flashFS, sonar, barómetro, pipeline RX serial completo) — ~30 % de esa área (§6.1).
- **Configuración contradictoria**: pines del LCD hardcoded que contradicen `pins_config.h`, brújula RM3100 fijada a 50 kHz cuando el target pide 400 kHz, dos stacks I2C con parámetros repartidos en 4 ficheros (§5.6, §5.9).

**Veredicto**: el código del port es decente; el problema es la herencia Cleanflight/u360gts con su estilo de globals en cabeceras y su build tolerante. Las correcciones P0 (§7) son pequeñas y de alto impacto: mover definiciones a `.c`, corregir TinyGPS, separar `azimuth`/`distance`, definir símbolos huérfanos, sustituir `failureMode`, y decidir el destino de batería y MSP-RX (hoy inerte y solo-TX respectivamente, sin ningún aviso).

---

## 2. Alcance y metodología

### 2.1 Áreas analizadas

| Área | Contenido | Líneas |
|---|---|---|
| Capa de aplicación | `src/main.cpp`, `hud.{cpp,h}`, `audio_ui.{cpp,h}`, `wifi_manager.{cpp,h}`, `u360gts_init.c`, `hud_bridge.c` | 1.593 |
| Config. de destino | `include/pins_config.h`, `include/platform.h`, `include/target/GUITION_JC4880P443/target.h` | 106 |
| Drivers hardware | `src/drivers_esp32p4/` (8 ficheros) | 776 |
| LCD | `src/lcd/` (7 ficheros, componente Espressif ST7701 vendored + wrapper) | 1.225 |
| Táctil | `src/touch/` (6 ficheros, componente esp_lcd_touch vendored + GT911 + wrapper) | 875 |
| Núcleo u360gts | `src/u360gts/` (696 ficheros) | 229.474 |

### 2.2 Metodología

- **Lectura directa** de todos los ficheros de la capa de aplicación, configuración y drivers; verificación cruzada de llamadas con `grep` en todo `src/`.
- **Evidencia de build**: análisis del log completo de compilación (`%TEMP%\u360gts_build3.log`, 521 warnings), de la tabla de símbolos del objeto real (`riscv32-esp-elf-nm` sobre `hud_bridge.c.o`) y del binario enlazado (`firmware.elf` / `firmware.map`).
- **Experimentos de compiler**: se reprodujo el origen de los warnings "multiple common" con un caso mínimo (`enum { A, B } foo_e;` + `-fcommon`), confirmando que elicolador emite un símbolo COMMON para la "etiqueta" de un enum anónimo con nombre postfijo — es decir, el código declara una *variable*, no un tipo.
- **Contaje de líneas** por subdirectorio y análisis de qué cabeceras MAVLink se incluyen realmente (cadena de includes `telemetry/mavlink.c → common/mavlink.h → common.h`).
- Cada hallazgo cita `archivo:línea` verificado y lleva severidad: **ALTA** (riesgo funcional/robustez), **MEDIA** (mantenibilidad/fragilidad), **BAJA** (limpieza/estilo).

### 2.3 Arquitectura: dos sistemas paralelos compilados a la vez

El firmware contiene **dos sistemas de origen distinto** que conviven y se acoplan mediante variables globales sin namespace:

| Sistema | Origen | Qué hace |
|---|---|---|
| `src/u360gts/tracker/*` | amv-open360tracker-32bits (Raúl Ortega) / open360tracker (Samuel Brucksch) — créditos en `tracker/defines.h:5-6` | **RX**: parsea la telemetría del objetivo recibida por `trackerSerial` (MFD, FrSky-D, FrSky-X, RVOSD, LTM, Crossfire, PITLab, MAVLink), decodifica NMEA (`TinyGPS.c`), estima posición/EPS (`gps_estimation.c`, `interpolation.c`, `math.c`), detecta protocolo (`protocol_detection.c`), bucle de control + menús + calibración (`main.c`), servo PWM |
| `src/u360gts/{telemetry,flight,io,sensors,rx,config,drivers,blackbox,common}/*` | Cleanflight 1.5-era (cabeceras GPL Cleanflight; `version.h:18-26`: FC 11.5.0, MW 231) | **TX + framework**: `telemetry/*` envía telemetría estilo Cleanflight por puertos (frsky, hott, ltm, mavlink, msp, nmea, smartport, mfd, scheduler, reenvío `forward.c`, log EPS); `flight/*` = imu/pid/mixer/navigation/altitudehold/failsafe/gtune/lowpass; `io/*` = serial/CLI/GPS/display/rc_controls; `config/*` = master/profile + EEPROM; `common/*` = utilidades |

Cadena de entrada: `src/main.cpp` (Arduino `setup()`/`loop()`) → `u360gts_init()` (`src/u360gts_init.c`) → `tracker_setup()` (`tracker/main.c:326`); el loop de Arduino llama a `tracker_loop()` (ciclo de control de antena).

Puntos de acoplamiento verificados (no son capas independientes):

- `io/gps.c` (bajo `#ifdef GPS`) provee `GPS_coord/GPS_numSat/GPS_altitude` que usa la lógica de home de `tracker/main.c`; `tracker/gps.c` está **vacío** (solo licencia).
- `flight/imu.c:137-167` (`imuCalculateHeading`) es el cálculo de rumbo real que invoca `getHeading()` de `tracker/main.c:707`; usa `magneticDeclination` + `OFFSET*10` (`imu.c:166`).
- `telemetry/*.c` incluyen `tracker/defines.h` y `tracker/telemetry.h` (`telemetry/mavlink.c:42-43`, `telemetry/mfd.c:81`, `telemetry/ltm.c:77-78`, `telemetry/nmea.c:44-45`, `telemetry/position_estimation_log.c:63-66`): el TX Cleanflight consume estado del RX tracker (`targetPosition`, `trackingStarted`, `homeSet`).
- El estado compartido son **variables globales tentativas fusionadas por `-fcommon`** — la raíz de los problemas de §5.1 y §6.3.

Ficheros raíz del core: `build_config.c/h` solo contiene dos comprobaciones `#if` de consistencia (`build_config.c:30-36`; ambas pasan) → **TU que compila a vacío**; `debug.c:23-26` define `debug[4]`/`sectionTimes[2][4]` pero las macros `TIME_SECTION_*` (`debug.h:26-35`) nunca se usan (§6.1).

---

## 3. Métricas del proyecto

### 3.1 Distribución de líneas

| Ubicación | Archivos | Líneas | Observaciones |
|---|---:|---:|---|
| `src/u360gts/telemetry/` | 513 | 209.526 | de las cuales 205.974 son MAVLink vendorizado |
| `src/u360gts/telemetry/mavlink/` | 491 | 205.974 | **96.347 líneas nunca se incluyen** (§5.4) |
| `src/u360gts/io/` | 26 | 10.163 | incluye `serial_cli.c` de 109 KB |
| `src/u360gts/tracker/` | 31 | 4.921 | firmware original del antenna tracker |
| `src/u360gts/drivers/` | 58 | 3.344 | drivers multi-MCU heredados |
| `src/u360gts/flight/` | 18 | 3.315 | |
| `src/u360gts/common/` | 17 | 3.206 | |
| `src/u360gts/sensors/` | 17 | 2.450 | |
| `src/u360gts/blackbox/` | 5 | 2.013 | |
| `src/u360gts/rx/` | 16 | 1.767 | |
| `src/u360gts/config/` | 6 | 1.459 | |
| `src/lcd/` | 7 | 1.225 | |
| `src/touch/` | 6 | 875 | |
| `src/drivers_esp32p4/` | 8 | 776 | |
| `src/` (raíz) | 9 | 1.593 | capa de aplicación del port |
| `include/` | 3 | 106 | |
| **Total `src/` + `include/`** | **~735** | **~241.500** | 751 ficheros trackeados en git |

### 3.2 Uso de recursos del binario (build del 16/12/2026)

- RAM: 16,8 % (54.972 / 327.680 B)
- Flash: **89,4 %** (1.171.690 / 1.310.720 B) — margen de crecimiento limitado
- La placa detecta 16 MB de flash física; la partición de firmware usada es de 1,25 MB.

### 3.3 Higiene del repositorio

- **No existe `README`, `LICENSE` ni `COPYING`** en la raíz, pese a que 172 ficheros llevan cabecera GPL de Cleanflight y 31 de u360gts/amv-open360tracker (GPL-3.0). Un trabajo derivado debe incluir la licencia. **[MEDIA]**
- 513 ficheros sin ninguna cabecera de licencia (mayormente MAVLink vendorizado y ficheros del port). **[BAJA]**
- `.gitignore` mínimo (`.pio/`, `.vscode/`, `.DS_Store`, `*.bak`); correcto para un proyecto Arduino/PlatformIO.
- `src/idf_component.yml` (sin trackear) solo declara `idf: '>=5.1'` — fichero estándar de componente ESP-IDF; conviene hacer commit de él o eliminarlo si no se usa el sistema de componentes.
- Los ficheros de `docs/` son solo diagramas de conexionado (`wiring_jc4880p443.html/.svg`).

---

## 4. Sistema de compilación (`platformio.ini`)

```ini
build_flags =
    -D BOARD_HAS_PSRAM
    -D ARDUINO_USB_CDC_ON_BOOT=1
    -D ARDUINO_USB_MODE=1
    -D ESP32P4
    -D GUITION_JC4880P443
    -D __TARGET__=\"GUITION_JC4880P443\"
    -D __REVISION__=\"esp32p4\"
    -D USE_SERVOS
    -D GPS
    -D TELEMETRY
    -D SERIAL_RX
    -I src/u360gts
    -I include/target/GUITION_JC4880P443
    -fcommon
    -Wno-unused-variable
    -Wno-unused-but-set-variable
    -Wno-sign-compare
    -Wno-format
    -Wno-implicit-function-declaration
    -Wno-pointer-sign
    -Wno-return-type
    -Wno-incompatible-pointer-types
    -Wno-int-conversion
```

### Hallazgos

1. **[ALTA] `-fcommon` enmascara definiciones múltiples reales.** GCC ≥ 10 usa `-fno-common` por defecto. El proyecto lo fuerza a `-fcommon` porque hay definiciones tentativas duplicadas en cabeceras y enums colgantes (§5.1, §5.2). Sin ese flag, el enlace falla con "multiple definition". No es una solución: es parchar el síntoma.
2. **[ALTA] Nueve flags `-Wno-*` suppressan las clases de warning que detectarían bugs reales**: `-Wno-implicit-function-declaration` (oculta llamadas a funciones no declaradas — §5.5), `-Wno-incompatible-pointer-types` e `-Wno-int-conversion` (ocultan el shim de punteros GPIO falsos de `platform.h`), `-Wno-format` (oculta desajustes de formato en `printf` con tipos erróneos — peligroso en código que imprime enteros/floats de sensores).
3. **[BAJA] 107 de los 521 warnings del build son puro ruido**: `command-line option '-Wno-...' is valid for C/ObjC but not for C++` — los flags de supresión se aplican también a losTranslation units C++ (`main.cpp`, `hud.cpp`, `audio_ui.cpp`, `wifi_manager.cpp`, `usb_cdc_bridge.cpp`, wrappers LCD/táctil), donde no tienen efecto.
4. **[MEDIA] Defines de destino duplicados/fragiles**: `ESP32P4` y `GUITION_JC4880P443` se pasan por `-D` en `platformio.ini` *y* existen como ficheros `include/target/GUITION_JC4880P443/target.h`; el mecanismo de selección de target del core heredado (`targets/`) no se usa. Funciona, pero hay dos sistemas de configuración de placa conviviendo.
5. **[INFO] Entorno de build reparado durante esta auditoría** (no es defecto del código): la plataforma pioarduino pide el core Arduino 3.3.7 por URL; el registro oficial había instalado otra versión incompatible. Resuelto instalando el framework correcto; ver §7 (reproducibilidad).

---

## 5. Hallazgos críticos verificados

Estos hallazgos han sido verificados con evidencia de compilador/enlazador (no solo lectura):

### 5.1 Definiciones de globales dentro de cabeceras [ALTA] — tres focos

**a) `config/config.h:45-51`** (framework Cleanflight):

```c
uint8_t pwmPanPin;                 // ¡definición, no declaración!
uint16_t pwmPan0;
uint16_t pwmPanCalibrationPulse;
int16_t OFFSET;
int8_t OFFSET_TRIM;
float DECLINATION;
```

Son **definiciones tentativas** en un header, no `extern`. **47 unidades de traducción** incluyen `config/config.h` directamente (y 10 ficheros de `tracker/` que hacen `#include "config.h"` reciben en su lugar el `tracker/config.h` vacío — §6.2). Evidencia: `riscv32-esp-elf-nm` sobre `hud_bridge.c.o` muestra los 6 símbolos como tipo `C` (COMMON); el linker emite **32 avisos "multiple common" por cada uno** (192 avisos en total). `hud.cpp:78` contiene un comentario admitiendo que "`config.h` no es C++-safe: define globals", y `hud_bridge.c:35-36` redeclara `extern` dos de esas variables (redundante).

**b) `tracker/TinyGPS.h:45-78`** — el mayor foco de commons: **36 definiciones tentativas** (declaraciones a nivel fichero sin `extern` y **sin guarda de inclusión**): pares old/new `_time,_new_time`, `_date,_new_date`, `_latitude,_new_latitude`, `_longitude,_new_longitude`, `_fixtype,_new_fixtype`, `_altitude,_new_altitude`, `_speed,_new_speed`, `_course,_new_course`, `_hdop,_new_hdop`, `_numsats,_new_numsats`, `_last_time_fix,_new_time_fix`, `_last_position_fix,_new_position_fix` (24 símbolos); parseo/estado `_parity`, `_is_checksum_term`, `_term[15]`, `_sentence_type`, `_term_number`, `_term_offset`, `_gps_data_good`, `_fix_type` (8); estadísticas `_encoded_characters`, `_good_sentences`, `_failed_checksum`, `_passed_checksum` (4). La incluyen 4 TUs: `tracker/main.c:102`, `telemetry/position_estimation_log.c:65`, `tracker/telemetry.c:25`, `tracker/TinyGPS.c:25`. Esto explica **todos** los avisos "multiple common" de las variables `_course/_altitude/_speed/_latitude/...` del Apéndice A.

**c) `tracker/gps_estimation.h:58-60`** — y además **sin guarda de inclusión** (verificado líneas 1-70):

```c
epsVector_t targetLast;      // 48 bytes c/u (0x30 en el map)
epsVector_t targetCurrent;
epsVector_t targetEstimated;
```

La incluyen **8 TUs** (`config/config.c:69`, `io/serial_msp.c:76`, `io/serial_cli.c:80`, `telemetry/smartport.c:55`, `telemetry/ltm.c:80`, `telemetry/position_estimation_log.c:66`, `tracker/gps_estimation.c:20`, `tracker/math.c:81`, `tracker/main.c:104` — que además re-declara `extern` en `:290-292`, redundante).

**Consecuencia global**: el firmware **solo enlaza porque `platformio.ini:22` pasa `-fcommon`**. Sin ese flag, cada grupo sería un error de enlace ("multiple definition"). Además `hud.cpp:79-82` duplica a mano los bits de `features_e` (`config.h:38-40`) como `#define HUD_FEAT_*` por miedo a incluir la cabecera en C++.

**Recomendación**: en las tres cabeceras, dejar solo `extern` y mover las definiciones a un único `.c` (`config.c`, `TinyGPS.c`, `gps_estimation.c`). Añadir guardas a `TinyGPS.h` y `gps_estimation.h`. Entonces puede retirarse `-fcommon`.

### 5.2 Enums "colgantes" que declaran variables globales [ALTA]

En C, `enum { ... } nombre;` **sin `typedef`** declara una *variable* de tipo enum anónimo — no un tipo con ese nombre. Tres localizaciones:

| Fichero:línea | "Nombre" | Efecto |
|---|---|---|
| `flight/mixer.h:98-115` | `inputSource_e` | Variable global en cada TU que incluye `mixer.h` → **19 avisos "multiple common"**; verificado con experimento mínimo y `nm` |
| `io/gps.c:789-806` | `ubx_protocol_bytes` | Variable global BSS en `gps.c.o` |
| `io/gps.c:808-815` | `ubs_nav_fix_type` | Idem + **typo** (`ubs` en vez de `ubx`) |
| `io/gps.c:817-819` | `ubx_nav_status_bits` | Idem |

- Además, estos nombres (`FIX_2D`, `FIX_3D`, `CLASS_NAV`, `PREAMBLE1`…) contaminan el namespace global con identificadores genéricos, con riesgo de colisión entre módulos.
- Y en `tracker/main.c:203-210` y `275-280` hay dos `typedef enum { ... };` **sin nombre de tipo** (typedef anónimo inservible; el compilador avisa "useless storage class specifier in empty declaration").
- **Recomendación**: escribir `typedef enum { ... } inputSource_e;` (o `enum inputSource_e { ... };`) en los cuatro casos, y nombrar los dos typedef anónimos de `tracker/main.c`. Verificado que ningún código usa esos nombres como tipo, así que el cambio es seguro.

### 5.3 Símbolos referenciados pero nunca definidos — sobreviven por `--gc-sections` [ALTA, latente]

`src/u360gts/rx/rx.c:348` y `:352` llaman a `isPPMDataBeingReceived()` y `resetPPMDataReceivedState()`, que **no están definidas en ningún fichero del proyecto** (solo declaradas en `pwm_rx.h:35-36`). El enlace funciona hoy únicamente porque `updateRx()` no se llama nunca y `--gc-sections` descarta la sección. El primer día que alguien reactive el RX PPM, el enlace fallará.
**Recomendación**: añadir stubs en `pwm_esp32p4.c` o eliminar el bloque.

### 5.4 MAVLink vendorizado: ~107.900 líneas que nunca se compilan [MEDIA]

`src/u360gts/telemetry/mavlink/` contiene 491 ficheros / 205.974 líneas de la librería MAVLink generada. Cadena de inclusión real del firmware: `telemetry/mavlink.c:41 → common/mavlink.h → common.h → 221 cabeceras mavlink_msg_*.h` (mensajes common).

| Contenido | Ficheros | Líneas | ¿Se compila? |
|---|---:|---:|---|
| `common/` (mensajes comunes + helpers) | 225 | 109.627 | Sí (vía `telemetry/mavlink.c`) |
| 17 dialectos (ardupilotmega 28.862, matrixpilot 13.271, ASLUAV 9.803, development 8.017, storm32 3.917, cubepilot, csAirLink, AVSSUAS, paparazzi, uAvionix, ualberta, minimal, icarous, standard…) | 220 | 76.946 | **No** — ningún `.c` incluye un dialecto; solo `all/all.h` los incluye, y nadie incluye `all.h` |
| `message_definitions/` (XML 12.880), `python_array_test/` (3.166), `all/` (169), `test/` (988) | 39 | 17.203 | **No** |
| `testsuite.h` (18 ficheros: 1 en `common/` con 13.783 líneas + 17 en dialectos con ~11.020) | 18 | 24.803 | **No** — código de tests del generador MAVLink (los 17 de dialecto ya están contados arriba) |

- **Total peso muerto: ~107.900 líneas en 260 ficheros (52 % del MAVLink vendorizado; 47 % de todo `src/u360gts/`).** Las 7 cabeceras raíz de `mavlink/` (~2.247 líneas: `mavlink_helpers.h`, `mavlink_types.h`, `protocol.h`…) sí se compilan vía `common.h`.
- Adicionalmente, dentro de lo que sí se compila, `--gc-sections` descarta las funciones de empaquetado/desempaquetado de mensajes que nadie usa; y los headers generados producen 30 warnings "taking address of packed member" (patrón inherentemente inseguro del código generado en RISC-V).
- **Recomendación**: reducir el vendor a `common/` (o generar solo los mensajes necesarios con `mavgenerate`); eliminar dialectos, `testsuite.h`, `python_array_test/` y `message_definitions/`. Liberar ~110 K líneas del repo y evitar la confusión de qué código es propio.

### 5.5 Declaraciones implícitas con conflicto de tipos [ALTA]

Del log de build (ocultas parcialmente por `-Wno-implicit-function-declaration` en C):

| Símbolo | Uso implícito | Definición | Problema |
|---|---|---|---|
| `displayCliMode` | `io/serial_cli.c:1850` | `io/serial_cli.c:2773` `void()` | "conflicting types" — usado antes de definir, se asume `int()` |
| `updateEPSParams` | `tracker/main.c:379` | `tracker/main.c:1720` `void()` | ídem |
| `gps_encodeTargetData` | `tracker/telemetry.c:98` | `tracker/telemetry.c:119` `void(uint8_t)` | "conflicting types … have void(uint8_t)" |
| `sin/cos/sqrt/atan2/atan` | `tracker/TinyGPS.c:321-350`, `tracker/gps_estimation.c:170-175`, `tracker/pitlab.c:106`, `tracker/main.c:552` | — | falta `#include <math.h>`; en RISC-V con `-Wno-implicit...` la llamada implícita a built-ins puede pasar dobles/floats mal convertidos |
| `sprintf` | `telemetry/mfd.c:144` | — | falta `#include <stdio.h>` |

- **Recomendación**: declarar/definir prototype antes del uso e incluir `<math.h>`/`<stdio.h>` donde falten. Es la clase de warning que `-Wno-implicit-function-declaration` está tapando.

### 5.6 Pines del LCD hardcodeados que contradicen la configuración central [ALTA]

- `st7701_lcd.cpp:31` hardcodea backlight `GPIO_NUM_23` y `:114` el reset `GPIO_NUM_5`.
- La configuración central dice lo contrario: `pins_config.h:6-7` declara `LCD_RST -1` y `LCD_LED -1`, y `main.cpp:16` construye `st7701_lcd lcd(LCD_RST)` pasándole -1.
- El constructor guarda el parámetro en `_lcd_rst` (`st7701_lcd.cpp:40-43`) pero **nunca lo usa**. Dos fuentes de verdad contradictorias: cambiar `pins_config.h` no afecta al LCD (o pisa otro GPIO).
- Contrapartida positiva: servos (`pwm_esp32p4.c:14-17`), I2C brújula (`bus_i2c_esp32p4.c:63-64`), UARTs (`serial_esp32p4.c:257-258`) y LED/beeper (`gpio_led_beeper_esp32p4.c:66,103`) sí leen de `target.h`. El LCD es la excepción.

### 5.7 `failureMode` congela el dispositivo sin salida [ALTA]

`system_esp32p4.c:21-27`: bucle `while(1) { vTaskDelay(200ms); }`. Se alcanza desde `config.c:1066` (EEPROM inválida), `config.c:1124` (fallo NVS al guardar) y `config.c:1158`. Con `vTaskDelay` el idle task sigue corriendo, así que ni el task watchdog lo recupera: el tracker queda colgado sin feedback hasta reinicio físico. Peor: `writeEEPROM` (`config.c:1121-1125`) llama `failureMode` si NVS falla — **un fallo de escritura NVS congela el tracker en pleno vuelo**.
**Recomendación**: log + `esp_restart()` con contador de intentos, o feedback LED/beep antes de reiniciar.

### 5.8 `Serial0` sin timeout de TX puede bloquear el lazo principal [ALTA]

`main.cpp:23` pone `Serial.setTxTimeoutMs(0)` (USB-CDC no bloqueante) pero **no** configura `Serial0` (solo `Serial0.begin`, `main.cpp:24`). `esp32_usb_write` (`usb_cdc_bridge.cpp:25-26`) escribe en **ambos** puertos. Si el host de UART0 no drena, el buffer TX de `Serial0` (256 B) se llena y `Serial0.write` bloquea el bucle principal (`tracker_loop` + HUD).
**Recomendación**: `Serial0.setTxTimeoutMs(0)` o escritura no bloqueante explícita.

### 5.9 Frecuencia I2C del target ignorada — RM3100 a 50 kHz en vez de 400 kHz [MEDIA/ALTA]

- `target.h:16` define `I2C_EXT_FREQ_HZ 400000`, pero **nadie lo lee**: `bus_i2c_esp32p4.c:13` arranca el bus a 50 kHz y `:50-53` (`i2cSetOverclock`) solo alterna 50k/400k según `masterConfig.i2c_overclock`, cuyo default es 0 (`config.c:513`) y cuyo conmutador CLI está comentado (`serial_cli.c:506`).
- Resultado: la brújula RM3100 trabaja permanentemente a 50 kHz; cada lectura de 20 bytes dura ≈ 4 ms, y los reintentos con `delay()` (`compass_rm3100.c:66,98`) bloquean el lazo del tracker cuando hay errores.
- **Recomendación**: usar `I2C_EXT_FREQ_HZ` (400 kHz) como frecuencia por defecto del bus externo.

### 5.10 Bugs funcionales activos en el parser GPS (TinyGPS) [ALTA]

Herencia del parser TinyGPS original; todos ocultos por los flags de supresión del build:

1. **`tracker/TinyGPS.h:45` + `TinyGPS.c:59-61`** — `GPS_INVALID_F_ANGLE/GPS_INVALID_F_ALTITUDE/GPS_INVALID_F_SPEED` declarados `static const float` **sin inicializador** (los valores originales `1000.0`, `1000000.0`, `-1.0` están comentados) → valen **0.0f**. Todas las comparaciones `== GPS_INVALID_F_*` (`f_altitude`, `f_course`, `f_speed_*`, `f_get_position` en `TinyGPS.c:385-391`, etc.) quedan rotas: un valor válido 0.0 se marca inválido y el centinela "inválido" devuelve 0.0, indistinguible de válido. Afecta a `tracker/telemetry.c:140-146` (`f_course`/`f_speed_knots`/`f_hdop`) — o sea, **a los datos que el tracker transmite del objetivo**.
2. **`tracker/TinyGPS.c:448-451` `f_hdop()`** — **falta el `return`**: la expresión del ternario se evalúa y se descarta; la función termina sin devolver nada (UB). Oculto por `-Wno-return-type` (`platformio.ini:29`).
3. **`tracker/TinyGPS.c:390`** — `*longitude = lat == GPS_INVALID_ANGLE ? ... : ...`: comprueba **`lat`** donde debe comprobar **`lon`** (copy-paste): la longitud nunca se marca inválida correctamente.
4. **`tracker/TinyGPS.c:320-355`** — `distance_between`/`course_to` usan `sin/cos/sqrt/atan2` **sin `#include <math.h>`** (inclusiones `:23-26`: stdbool, stdint, TinyGPS.h, Arduino.h) → declaración implícita (devuelve `int`) → **resultados de navegación basura**. Oculto por `-Wno-implicit-function-declaration`. Mismo patrón en `tracker/gps_estimation.c:170-175`, `tracker/pitlab.c:106`, `tracker/main.c:552`.

**Recomendación**: restaurar los inicializadores `1000.0/1000000.0/-1.0`, añadir el `return` de `f_hdop`, corregir `lat`→`lon` y añadir `<math.h>`. Son correcciones de una línea con impacto directo en la precisión del seguimiento.

### 5.11 Aliasing RX↔TX: `azimuth` y `distance` compiten entre sí [ALTA]

Fusión de símbolos vía `-fcommon` entre subsistemas que **no lo esperan**:

- `azimuth`: **tentativa** en `tracker/mfd.c:30` (RX, parseo de telemetría del objetivo) + **strong** `uint16_t azimuth = 0;` en `telemetry/mfd.c:100` (TX). Gana la strong: una sola copia compartida.
  - El parser RX **escribe** `azimuth` en `tracker/mfd.c:67,96,102,108,114`.
  - El TX **sobrescribe cada ciclo de 125 ms**: `telemetry/mfd.c:271` → `azimuth = targetPosition.heading/10;`.
  - El tracker **lee** vía `getAzimuth()` (`tracker/mfd.c:39-41`) en `tracker/main.c:952` y `:1238`: `targetPosition.heading = getAzimuth() * 10;`.
  - **Resultado**: con MFD-TX activo (`TELEMETRY_FIX`, `telemetry/mfd.c:265-276`) se crea un **lazo auto-referencial** (heading→azimuth→heading) y se corrompe el estado RX.
- `distance`: mismo patrón — tentativa `tracker/main.c:222` + strong `telemetry/mfd.c:98`, escrita por el TX en `:269`.
- (`altitude` en `telemetry/mfd.c:99` es TX-only, con nombre distinto del `alt` del RX.)

Además, los decodificadores de protocolo RX comparten variables entre sí (`alt`, `sats`, `fix`, `NS`, `EW`, `lat_bp/lon_bp/lat_ap/lon_ap` — detalle en §6.3): funciona solo porque hay **un protocolo RX activo a la vez**, frágil por diseño.

**Recomendación**: separar nombres (`mfd_rx_azimuth`/`mfd_tx_azimuth`, ídem `distance`) o hacerlas `static` por fichero.

### 5.12 Símbolos huérfanos de `mw.h` — misma clase que §5.3 [ALTA, latente]

`mw.h:22-26` declara `mwDisarm`, `mwArm`, `applyAndSaveAccelerometerTrimsDelta`, `handleInflightCalibrationStickPosition` ("main wiring" de Cleanflight). Se llaman desde `io/rc_controls.c:155,163,165,179,188,227,251,257,296` y `flight/failsafe.c:249`, pero **no están definidas en ningún fichero del proyecto**. Evidencia en `firmware.map`: `.text.processRcStickPositions` y `.text.failsafeUpdateState` están en *Discarded input sections* — nadie las llama y `--gc-sections` se las lleva. **El primer día que se reactive el RX/arming, el enlace fallará.** (Análogo a `isPPMDataBeingReceived`/`resetPPMDataReceivedState`, §5.3; también `imuUpdate()` declarada en `flight/imu.h:63` sin definición, y `calcTargetDistanceAndHeading`/`setHome` declaradas en `tracker/math.h:9-10` sin definición.)

**Recomendación**: eliminar las llamadas muertas o proporcionar implementaciones; añadir un test de enlazado que detecte símbolos huérfanos.

**Caso adicional de la misma clase** (informado por el análisis de `sensors/`): `sensors/acceleration.c:45-49` declara `extern` de `InflightcalibratingA` y las variables `AccInflightCalibration*`, que **no están definidas en todo el árbol**. `performInflightAccelerationCalibration` (`acceleration.c:112`, llamada en `:184`) solo no rompe el enlace porque `--gc-sections` descarta la cadena completa. Cualquier cambio que la haga alcanzable = error de enlace.

### 5.13 `blinkLeds` bloquea el lazo de control [MEDIA]

`tracker/main.c:685-695`: bucle con `delay(250)` que detiene el lazo de control de antena mientras dure (p.ej. durante fallasafe/estado de error). Y grep de `esp_task_wdt|watchdog|TASK_WDT` en todo `src/`: **0 coincidencias** — no hay ninguna estrategia de watchdog en el proyecto (§5.7).

**Recomendación**: blinking no bloqueante con `millis()`; configurar task WDT de aplicación.

### 5.14 Monitorización de batería silenciosamente rota + `delay(40)` en el lazo de control [ALTA]

Dos problemas encadenados del subsistema de batería:

1. **`vbat` será siempre 0**: la llamada a `adcInit` en `src/u360gts_init.c:125-129` está dentro de `#ifdef USE_ADC` — y `USE_ADC` **no se define** en ningún sitio (verificado: ni `target.h` ni `platformio.ini`), así que nunca se ejecuta. El `adcGetChannel` que sí enlaza es el **stub** de `src/drivers_esp32p4/adc_spi_stubs_esp32p4.c` que devuelve 0 (verificado con `nm`: `400101ce T adcGetChannel`). `batteryInit`/`updateBattery` están enlazados y se llaman, pero la lectura es siempre 0 → **la monitorización de batería está inerte sin ningún aviso en tiempo de ejecución**.
2. **`sensors/battery.c:94` hace `delay(40)`** dentro de `updateBattery`, que se ejecuta **cada iteración de `tracker_loop`** vía `updateBatteryStatus` (`tracker/main.c:508`) → añade hasta 40 ms de jitter al lazo de control del tracker. (El intervalo de muestreo de batería probablemente justifique leer cada N ciclos, no cada iteración.)

**Recomendación**: decidir el destino del módulo — o se implementa una lectura ADC real (el ESP32-P4 no tiene ADC clásico; habría que usar el ADC de la placa o medir por divisor en GPIO), o se elimina el monitoreo de batería y sus llamadas del lazo. En cualquier caso, sacar el `delay(40)` del lazo de control.

### 5.15 Ruta MSP-RX deshabilitada por código comentado pese a `SERIAL_RX`/`TELEMETRY` activos [ALTA]

- `io/serial.c:403` y `:408`: las llamadas a `mspProcess()` están **comentadas**; `mspInit` nunca se llama; `handleSerial` (`:397-409`) es un no-op fuera de modo CLI.
- Consecuencia: en `io/serial_msp.c` (1.959 líneas) solo enlazan `sendMspTelemetry` (`:1942`), `mspSetTelemetryPort`, `mspReleasePortIfAllocated` y `processOutCommand` — **~70-80 % del archivo muerto** (~1.400-1.500 líneas, incluido `mspProcess` en dos versiones, regiones `:1830-1890`).
- A pesar de que `SERIAL_RX` y `TELEMETRY` están activados en `platformio.ini:18-19`, **la telemetría solo funciona en TX** (`sendMspTelemetry` ← `telemetry/msp.c:82` ← `telemetryProcess` ← `tracker/main.c:524`). El receptor MSP no procesa nada.

**Recomendación**: decisión de producto explícita — o se rehabilita la ruta RX (descomentando y verificando) o se elimina el código muerto de `serial_msp.c` y se documenta que MSP es solo-TX. Hoy el build flags sugieren una capacidad que el firmware no tiene.

---

## 6. Hallazgos por categoría

Severidades: **ALTA** (riesgo funcional/robustez), **MEDIA** (mantenibilidad/fragilidad), **BAJA** (limpieza/estilo). Las referencias son `archivo:línea` verificados.

### 6.1 Código muerto

#### Capa de aplicación y configuración

- **[BAJA] `hud.cpp:34,39,42`** — externs sin usar: `trackerPosition`, `gotTelemetry`, `trackingStarted` se declaran pero nunca se leen (verificado: `targetPosition`, `tiltTarget`, `pwmPan/Tilt`, `gotFix`, `homeSet`, `telemetry_frequency`, `lostTelemetry` sí se usan).
- **[BAJA] `pins_config.h:3,4,7`** — `LCD_H_RES`, `LCD_V_RES` y `LCD_LED` sinreferenciar en `main.cpp` (único incluir). La resolución se redefine en `st7701_lcd.cpp:20-21` y `gt911_touch.cpp:10-11`; el backlight se hardcodea en `st7701_lcd.cpp:31,33`.
- **[MEDIA] `u360gts_init.c:125-129`** — bloque `#ifdef USE_ADC` muerto: `USE_ADC` no se define ni en `target.h` ni en `platformio.ini` (verificado). El bloque `adcInit(...)` nunca compila.
- **[MEDIA] `u360gts_init.c:59,181`** — `uint8_t motorControlEnable` se define y se pone a `true` pero no se lee en todo el proyecto (grep global).
- **[MEDIA] `wifi_manager.cpp:26-30, 43-48, 209-211`** — ramas `#ifdef` muertas para este target: `LILYGO_T_HMI` nunca se define (rama AP "u360gts-THMI" inalcanzable; rama `#else` de `txLevels` inalcanzable) y `#if !defined(GUITION_JC4880P443) WiFi.setSleep(false)` nunca compila.
- **[MEDIA] `platform.h:36` + `hud.cpp:391,464,565`** — el botón virtual de menú (`esp32_virtual_menu_btn`, mapeado a Pin_8 por `GPIO_ReadInputDataBit`) solo se escribe con 0; nadie lo pone a 1. La lógica del núcleo `MENU_BUTTON` (`updateMenuButton`/`proccessMenu` en `tracker/main.c`) nunca se dispara desde la UI.
- **[BAJA] Métodos C++ muertos de drivers**: `st7701_lcd.h:25,27-31` (`draw16bitbergbbitmap`, `te_on`, `te_off`, `width`, `height`, `get_handle`) sin callers; `gt911_touch.h:12` (`set_rotation`, def. `gt911_touch.cpp:79`) nunca se llama (la rotación se hace por software en `hud.cpp`).

#### Drivers de hardware (verificado con grep + `nm firmware.elf`)

- **[BAJA] Stubs que nadie llama** (ausentes del ELF por `--gc-sections`): `adc_spi_stubs_esp32p4.c:11-17` (`adcInit`, solo bajo `USE_ADC` inactivo), `:19-42` (`spiInit/spiSetDivisor/spiTransferByte/spiTransfer`), `system_esp32p4.c:44-46` (`enableGPIOPowerUsageAndNoiseReductions`), `:68-75` (`inverterSet/initInverter`), `:48-58` + `gpio_led_beeper_esp32p4.c:16-26` (callbacks EXTI, únicos llamadores tras guards STM32 inertes), `gpio_led_beeper_esp32p4.c:78-96` (`ledToggle/ledSet` — el core usa las macros `LED0_ON/OFF/TOGGLE`), `serial_esp32p4.c:278-282` (`openSoftSerial`, solo bajo `USE_SOFTSERIAL` no definido), `pwm_esp32p4.c:67-109` (`pwmWriteMotor`, motores, lectura PWM/PPM — motorCount=0).
- **[MEDIA, latente] `adc_spi_stubs_esp32p4.c:8-9`** — `adcConfig`/`adcValues` duplican potencialmente las de `drivers/adc.c:33-34` si alguien activa `USE_ADC`; hoy no colisionan porque ese define no existe y `-fcommon` fundiría tentative definitions en silencio.
- **[MEDIA] `lcd/esp_lcd_st7701_rgb.c` (386 líneas)** — la ruta RGB del panel ST7701 se compila y queda en el firmware (`nm`: `esp_lcd_new_panel_st7701_rgb` presente como `T`) pero es inalcanzable: `st7701_lcd.cpp:106-108` fija `.use_mipi_interface = 1` siempre. Macros RGB asociadas sin usar: `ST7701_480_480_PANEL_60HZ_RGB_TIMING` (`esp_lcd_st7701.h:129-141`), `ST7701_PANEL_IO_3WIRE_SPI_CONFIG` (`esp_lcd_st7701.h:102-116`), rama `enable_io_multiplex` (`esp_lcd_st7701_rgb.c:110-130`).
- **[BAJA] API de botones del touch** (`esp_lcd_touch.c:87-103`, `esp_lcd_touch.h:79-85,124-136,265-279`): nadie la llama; `esp_lcd_touch.c:101` tiene un `return ESP_OK` inalcanzable. GT911 no implementa `get_button_state`.
- **[BAJA] `st7701_lcd.cpp:34`** — `LCD_LEDC_CH LEDC_CHANNEL_0` sin usar (backlight es GPIO puro), pero colisionaría con el canal LEDC 0 de PAN (`pwm_esp32p4.c:38`) si alguien implementa backlight con LEDC.
- **[BAJA] Código comentado que debería borrarse** (vive en git): `esp_lcd_st7701_mipi.c:168-215` y `:267-313` (~100 líneas de secuencias init alternativas), `esp_lcd_st7701_rgb.c:201-203`, `st7701_lcd.cpp:83,100-101,123-130` (ejemplos LVGL), `gt911_touch.cpp:31-42` (I2C legacy), `esp_lcd_st7701.c:19` (log de versión que además referencia macros inexistentes — al descomentar fallaría la compilación), `serial_cli.c:506` (variable CLI `i2c_overclock`, relevante para §5.9).
- **[BAJA] `rx/spektrum.c:175,228`** — único llamador de `isMPUSoftReset` (`system_esp32p4.c:39-42`); spektrum quedó gc'd (RX por UART/SBUS).

#### Núcleo u360gts

- **[ALTA, latente] Símbolos declarados/llamados pero nunca definidos** (sobreviven solo por `--gc-sections`): `mw.h:22-26` (`mwDisarm`, `mwArm`, `applyAndSaveAccelerometerTrimsDelta`, `handleInflightCalibrationStickPosition` — llamadas en `io/rc_controls.c:155-296` y `flight/failsafe.c:249`), `rx/rx.c:348,352` (PPM), `flight/imu.h:63` (`imuUpdate`), `tracker/math.h:9-10` (`calcTargetDistanceAndHeading`, `setHome`). Detalle y evidencia en §5.3 y §5.12.
- **[MEDIA] Ficheros vacíos (solo licencia)**: `tracker/gps.c`, `tracker/compass.c`, `tracker/compass.h`, `tracker/frsky.h`, `tracker/config.h` (vacío — ver §6.2), `tracker/servos.h`.
- **[MEDIA] `tracker/hott.cpp`**: el fichero entero está bajo `#ifdef HOTT`, y `HOTT` no se define en `platformio.ini` → TU vacío. **Mina**: al activarlo redefiniría `getTargetLat/Lon/Alt` y `encodeTargetData` (ya definidas en `tracker/telemetry.c`) → fallo de compilación/enlace. Borrar o renombrar símbolos.
- **[MEDIA] Módulos `flight/` completos o mayoritariamente muertos**: `flight/gtune.c` (bajo `#ifdef GTUNE`, no definido); `flight/altitudehold.c` (cuerpo bajo `BARO||SONAR`, ninguno definido; solo quedan globales `:50-55`); `flight/mixer.c`: `mixTable()` (`:743`) y `writeServos()` (`:563`) sin llamadores externos; `flight/navigation.c`: `updateGpsStateForHomeAndHoldMode()` (`:645`) y `updateGpsWaypointsAndMode()` (`:660`) sin llamadores, `GPS_reset_nav()` (`:369`) solo llamada desde código muerto (`:732`). Vivos: `navigationInit` (llamado desde `u360gts_init.c.o`), `onGpsNewData` (llamada `io/gps.c:430`), `GPS_calculateDistanceAndDirectionToHome` (`:310`), `gpsUseProfile/gpsUsePIDs` (`config.c:897-898`).
- **[BAJA] `common/colorconversion.c`**: sin incluyentes en todo `src` (verificado) → TU muerto.
- **[BAJA] `debug.h:26-35` + `debug.c:26`**: macros `TIME_SECTION_BEGIN/END` sin usar; `sectionTimes` solo se escribía desde ellas → siempre 0; `debug[1]`/`debug[2]` se leen (`io/display.c:1049,1184`) pero solo se escribían vía macros muertas (`debug[0]` ← `compass_hmc5883l.c:81`; `debug[3]` ← `io/gps.c:427`).
- **[BAJA] `build_config.c:30-36`**: solo dos comprobaciones `#if` de consistencia (ambas pasan) → compila a vacío.
- **[BAJA] `io/rc_controls.c:115-123`**: `calculateThrottleStatus()` con cuerpo comentado íntegro y **sin `return`** (UB si se llama; hoy la llaman `failsafe.c:188` y `sensors/battery.c:194` — rutas muertas). Definir comportamiento o borrar.
- **[BAJA] `tracker/main.c:172`**: `unsigned long time;` — variable global que chama el nombre de `time()` de libc (confusión latente). Renombrar.
- **[MEDIA] `telemetry/mavlink/**`**: ~107.900 líneas vendorizadas que nunca se compilan — detalle y cifras en §5.4.
- **[BAJA] Código muerto/commentado en caliente**: `io/rc_controls.c:100,117-122`, `rx/rx.c:337-362` (con llamadas vivas colgando de `#ifdef`s comentados), `flight/altitudehold.c`, `tracker/TinyGPS.c:59-61,80-82`, `telemetry/mavlink.c:88-89,100,102,106-110,115,120` (llamadas alternativas comentadas).
- **[BAJA] `nanoprintf.h` (81 KB, header-only)** incluido solo desde `sensors/compass.c:36` — valorar si merece el peso en un proyecto que ya usa `printf` del core.

**Código muerto del núcleo parte 1 (I/O, sensores, RX, blackbox, configuración)** — verificado con guards `#ifdef` + `riscv32-esp-elf-nm` sobre `firmware.elf`. Defines activos del target: `ESP32P4`, `GUITION_JC4880P443`, `USE_SERVOS`, `GPS`, `TELEMETRY`, `SERIAL_RX` (platformio.ini) + `USE_I2C`, `USE_USART1/2/3`, `BEEPER` (51), `LED0` (52), `USE_VCP`, `USE_CLI`, `DISPLAY`, 4 drivers MAG, `SERIAL_PORT_COUNT 4` (target.h). **No definidos**: `LED1`, `BLACKBOX`, `LED_STRIP`, `BARO`, `SONAR`, `USE_ADC`, `FLASH_SIZE`, `USE_FLASHFS`, `USE_SERIAL_1WIRE`, `GTUNE`, `HOTT`.

*Nivel A — excluido por preprocesador:*

- **[MEDIA] `blackbox/` completo: ~2.130 líneas (100 %)** — `blackbox.c` (1.431) y `blackbox_io.c` (701) bajo `#ifdef BLACKBOX` (no definido). Los `.o` miden ~2,6/6,4 KB y ningún símbolo `blackbox*` está en el ELF.
- **[MEDIA] `io/ledstrip.c` (1.055 líneas)** — `LED_STRIP` no definido; `ws2811*`/`ledStrip*` ausentes del ELF.
- **[BAJA] `io/serial_1wire.c` (257)** — `USE_SERIAL_1WIRE` no definido; contiene tablas GPIO STM32.
- **[MEDIA] `io/flashfs.c` (568)** — `USE_FLASHFS` no definido; todos los símbolos `flashfs*`/`m25p16*` ausentes del ELF.
- **[BAJA] `sensors/sonar.c` (146)** — `SONAR` no definido; las ramas de boards internas harían `#error`.
- **[BAJA] `sensors/barometer.c` (cuerpo, 179)** — `BARO` no definido; `baroUpdate` no enlazado (solo remanentes inertes: `BaroAlt` existe como BSS).
- **[BAJA] `drivers/adc.c` (cuerpo, 62)** — `USE_ADC` no definido; en su lugar enlaza el stub `adcGetChannel` de `drivers_esp32p4` que devuelve 0 (§5.14).
- **[BAJA] `io/beeper.c:45`** — bloque `BEEPER_NAMES` inactivo (`FLASH_SIZE` no definido).
- **[MEDIA] `io/statusindicator.c` + `drivers/light_led.h:36-49`** — `LED1` no definido → `LED1_ON/OFF/TOGGLE` = `do {} while(0)`; `warningLedUpdate/Flash/ResetTimer` ni siquiera enlazan.

*Nivel B — compilado pero nunca enlazado (verificado con `nm`):*

- **[MEDIA] Pipeline RX serial completo (~1.400-1.500 líneas de ~1.530 en `rx/`)**: en `rx/rx.c` (631), `serialRxInit` y las inits de spektrum/sbus/sumd/sumh/xbus (`:201-266`) nunca se llaman; `updateRx` (`:315-364`), `shouldProcessRx`, `calculateRxChannelsAndUpdateFailsafe`, `rxIsReceivingSignal`, `rxAreFlightChannelsValid`, `updateRxStatus`, `initRxRefreshRate` **ausentes del ELF**. `rx.c.o` pesa 81 KB pero casi nada enlaza. `sbus.c` (246), `sumd.c` (177), `sumh.c` (136), `xbus.c` (318), `spektrum.c` (235): ninguna init enlazada (~145 KB de objetos no vinculados); `spektrum.c:155-235` además tiene ~80 líneas de bind muerto. `msp.c` (73): ningún símbolo `rxMsp*` en el ELF. **Solo PWM/PPM está vivo** (`rxPwmInit`, `ppmRead` enlazados) — pese a que `SERIAL_RX` está activo en build flags.
- **[ALTA] `io/serial_msp.c`: ~70-80 % muerto (~1.400-1.500 de 1.959 líneas)** — detalle en §5.15 (ruta MSP-RX deshabilitada por código comentado).
- **[BAJA] `sensors/acceleration.c` (193)** — `updateAccelerationReadings` y la cadena de calibración nunca llamadas.
- **[BAJA] `sensors/gyro.c` (130)** — `gyroUpdate` no enlazado; `detectGyro` devuelve `false` en ESP32-P4 (`sensors/initialisation.c:203-204`). Gyro/acc/baro/sonar son vestigiales en esta placa (no hay IMU en un antenna tracker).
- **[BAJA] `io/display.c` (1.400)** — bloques `#if 0` en `:400-410` y ~`:1048`; callsites de `updateRxStatus`/`updateFailsafeStatus` comentados (`:1333-1337`).
- **[BAJA] `io/serial_cli.c` (2.781)** — `USE_CLI` activo (mayormente vivo), pero contiene bloques muertos, p.ej. el bloque `USE_FLASHFS` con busy-wait `delay(100)` en `:1567-1569`.

**Total parte 1: ~4.600-5.100 líneas muertas (~30 % del área I/O+sensores+RX+blackbox+config).** El riesgo principal no es el tamaño muerto sino que los flags suprimidos ocultan las roturas de enlace latentes (§5.3, §5.12) y que batería/MSP-RX están desactivados sin aviso en runtime (§5.14, §5.15).

### 6.2 Inconsistencias

#### Capa de aplicación

- **[MEDIA] Pines dispersos en 4 sitios con estilos distintos** (no hay fuente única): `pins_config.h:9-12` (táctil/LCD numéricos 7, 8, -1); `target.h:8-9,14-15,20-21,25-26,36-44` (servos/UART/beeper/LED + casts STM32 como `BEEP_GPIO ((GPIO_TypeDef*)0)`); `audio_ui.cpp:7-11` (pines de audio hardcoded localmente: MCLK 13, BCLK 12, WS 10, DOUT 9, PA_EN 11 — ni en `pins_config.h` ni en `target.h`); `st7701_lcd.cpp:31,33` (backlight `GPIO_NUM_23` hardcoded; `LCD_LED=-1` sin usar). Ver también §5.6.
- **[MEDIA] Resolución LCD duplicada con 3 nomenclaturas**: 480×800 como `LCD_H_RES/LCD_V_RES` (`pins_config.h:3-4`, `st7701_lcd.cpp:20-21`), `CONFIG_LCD_HRES/CONFIG_LCD_VRES` (`gt911_touch.cpp:10-11`) y `LCD_NAT_W/LCD_NAT_H` + `HUD_W/HUD_H` (`hud.cpp:48-51`).
- **[MEDIA] Pines como texto literal en la UI**: `hud.cpp:652-654` imprime `"PAN:28 TILT:29 BEEP:51"`, `"MAG I2C: 30/31 LED:52"`, `"TLM UART:32/33 GPS:49/50"` — duplican los valores de `target.h` como cadenas; si cambian los pines, el texto de Diag queda obsoleto.
- **[MEDIA] Mezcla C/C++ con includes dentro de `extern "C"`**: `hud.cpp:9-45` envuelve en `extern "C" { … }` includes que arrastran C++/globals (`tracker/defines.h:26` incluye `Arduino.h` (C++) y `:29` incluye `config.h` (define globals, §5.1)). Además `hud.h:3-4` incluye clases C++ (`st7701_lcd.h`, `gt911_touch.h`) sin guarda → `hud.h` solo es válido en C++.
- **[BAJA] Macros `DISPLAY` vs `FEATURE_DISPLAY` (doble mecanismo confuso)**: `target.h:62-64` define el macro de build `DISPLAY`, pero la feature en runtime `FEATURE_DISPLAY` (`config.h:33`) no queda activa (`config.c:772` comentado; `config.c:1011-1012` la limpia al usar USART3; `target.h:30` usa `USE_USART3`). Por tanto `tracker_loop` nunca llama a `updateDisplay()` (`tracker/main.c:505-507`). El macro `DISPLAY` activa código en `display.c/gps.c/rc_controls.c` pero la feature está apagada.
- **[BAJA] Guardas de header inconsistentes**: la capa de aplicación usa `#pragma once` (`hud.h:1`, `pins_config.h:1`, `platform.h:1`, `target.h:1`, `wifi_manager.h:1`, `audio_ui.h:1`); los drivers usan `#ifndef` (`st7701_lcd.h:1-2`, `gt911_touch.h:1-2`).
- **[BAJA] Números mágicos / constantes duplicadas**: π hardcodeado `3.1415926f` en `hud.cpp:176,212,427,432` y `audio_ui.cpp:78,83` (aunque `tracker/defines.h:53-54` ya define `toRad/toDeg` con `PI`); IDs de botón como enteros sueltos en `hud.cpp`; puertos/credenciales hardcodeados (`wifi_manager.cpp:10-14,16-17,21,31,97`); umbrales RSSI `-75` (`hud.cpp:200-201`); registros ES8311 en hex suelto (`audio_ui.cpp:36-56`).

#### Drivers de hardware

- **[ALTA] Pines LCD hardcoded vs `pins_config.h`** — ver §5.6 (dos fuentes de verdad contradictorias; el constructor ignora su parámetro).
- **[MEDIA/ALTA] `I2C_EXT_FREQ_HZ` ignorada** — ver §5.9. Además `bus_i2c_esp32p4.c:55-62`: `i2cInit` ignora el parámetro `index` (`I2C_DEVICE=(I2CDEV_1)` en `target.h:13`) y porta hardcoded `I2C_NUM_1`; si se definiera `I2CDEV_2` seguiría usando el mismo puerto.
- **[MEDIA] Renombrado parcial `cf_` frágil**: `drivers/bus_i2c.h:26-30` redirige `i2cInit/i2cWrite/i2cRead` a `cf_i2c*` bajo `ESP32P4`, e `io/serial_uart.h:54-58` hace lo mismo con `uartWrite/uartRead/uartSetBaudRate`. Funciona porque el driver incluye la cabecera antes de definir, pero cualquier unidad que defina/llame esas funciones sin incluir la cabecera romperá de forma silenciosa. Evidencia adicional (`nm firmware.elf`): coexisten **dos símbolos distintos** `i2cInit` (0x40027760) y `cf_i2cInit` (0x40009e42) — el alias deja ambas versiones en el binario.
- **[BAJA] Polaridad del LED contradictoria**: el core asume LED activo-bajo (`light_led.h:24-25`: `LED0_ON = digitalLo`) y `ledInit` deja el pin en 0 (`gpio_led_beeper_esp32p4.c:73`) — el LED arranca encendido si es activo-bajo; mientras las funciones muertas `ledSet/ledToggle` (`:78-96`) usan convención activa-alta. Verificar hardware.
- **[BAJA] `BEEP_TOGGLE`** (`sound_beeper.h:21`) usa `digitalToggle` directo y se salta la lógica de inversión de `systemBeep` (`gpio_led_beeper_esp32p4.c:121-126`); hoy no se llama, pero la incoherencia existe.
- **[BAJA] `digitalHi/Lo/Toggle/In`** (`gpio_led_beeper_esp32p4.c:28-60`) ignoran el puntero de puerto y tratan `i` como número de GPIO con límite mágico `i < 56` (`:31,39,47,56`); el P4 tiene GPIO 0-54. Funciona con el shim de `platform.h` (`GPIO_TypeDef` = `void`, puertos falsos `1/2/3` en `platform.h:20-29`) pero es un contrato muy frágil. Validar con `GPIO_NUM_MAX` de IDF.
- **[BAJA] `esp32_virtual_home_btn/menu_btn`** (`gpio_led_beeper_esp32p4.c:13-14`) son estado del HUD, no de GPIO; `platform.h:33-38` los sobrecarga en `GPIO_ReadInputDataBit` para Pin_8/Pin_9, interceptando cualquier otra lectura (p. ej. `compass_hmc5883l.c:114`, hoy muerta por guards). Mover a un módulo propio.
- **[MEDIA] GT911 sin reset/INT y dirección I2C sin fallback**: `pins_config.h:11-12` (`TP_RST/TP_INT -1`) → `touch_gt911_reset` no hace nada (`esp_lcd_touch_gt911.c:228-233`); la dirección I2C del GT911 depende del estado del pin INT en el arranque (0x5D o 0x14) y el driver solo conoce 0x5D (`esp_lcd_touch_gt911.h:38`) sin fallback. Si la placa arranca en 0x14, el touch muere sin diagnóstico. Probar ambas direcciones en init.
- **[MEDIA] Resolución: macro "480_360" con `v_size` 800**: el código usa 480×800 de forma consistente (`pins_config.h:3-4`, `st7701_lcd.cpp:20-21`, `gt911_touch.cpp:10-11`, timing DPI `.v_size = 800` (`esp_lcd_st7701.h:187`), HUD nativo 480×800 (`hud.cpp:48-49`)), pero la macro se llama `ST7701_480_360_PANEL_60HZ_DPI_CONFIG` (`esp_lcd_st7701.h:177`) — nombre heredado del example de Espressif que no corresponde a los valores. Renombrar y confirmar la resolución real del panel.
- **[MEDIA] Prototipos del glue C++/C triplicados sin cabecera común**: `usb_cdc_bridge.cpp:8-32` exporta `extern "C"`; `serial_esp32p4.c:12-22` y `wifi_manager.cpp:7-8` declaran los prototipos a mano. Pueden divergir sin error de compilación. Crear `esp32_glue.h`.

#### Núcleo u360gts

- **[MEDIA] Shadowing de cabeceras — dos `config.h`**: `tracker/config.h` es un header **vacío** (solo licencia + guarda `#ifndef CONFIG_H`) mientras `config/config.h` usa `#pragma once`. Los 10 ficheros de `tracker/` que hacen `#include "config.h"` (`crossfire.c:23`, `frskyd.c:23`, `frskyx.c:23`, `hott.cpp:109`, `ltm.c:62`, `mavlink.c:11`, `mfd.c:23`, `pitlab.c:1`, `rvosd.c:65`, `telemetry.c:23`) reciben el **header vacío**, no `config/config.h` (búsqueda entrecomillada por directorio del includente). Análogamente `tracker/defines.h:29` incluye el vacío. Y `defines.h:26` arrastra `tracker/Arduino.h` a todo el que incluya `defines.h` (p.ej. `config_master.h:17` → 11 TUs). Si alguien añade un `#include "config.h"` esperando el real, obtiene silencio. Renombrar el vacío a `tracker_config.h` o borrarlo.
- **[MEDIA] Macros duplicadas `tracker/Arduino.h` vs core ESP32**: `tracker/Arduino.h:21-30` define `PI, HALF_PI, TWO_PI, DEG_TO_RAD, RAD_TO_DEG, EULER, radians(), degrees(), sq()`; el core `Arduino.h` de ESP32 (`framework-arduinoespressif32/cores/esp32/Arduino.h:46-51,81-83`) define **los mismos nombres**. Verificado: los cuerpos son token a token idénticos → redefinición benigna según C11 6.10.3 (hoy sin warnings). TU que reciben ambas: `src/hud.cpp` (`:1` `<Arduino.h>` core + `:11` `tracker/defines.h` → `:26` `"Arduino.h"`). **Latente**: basta que alguien modifique un dígito en cualquiera de las dos cabeceras para generar errores de redefinición. Eliminar `tracker/Arduino.h` y usar `math.h`/`maths.h`.
- **[MEDIA] Cabeceras sin guarda de inclusión**: `tracker/TinyGPS.h` y `tracker/gps_estimation.h` (§5.1 b/c) — riesgo de re-inclusión (hoy no ocurre por casualidad del grafo de includes).
- **[MEDIA] Declinación magnética duplicada y una muerta**: `DECLINATION` (`config.h:51`) se asigna en `config.c:742` (`= masterConfig.profile[0].mag_declination`) pero **no se lee en ningún sitio** (grep verificado: solo 3 apariciones); el rumbo real usa `magneticDeclination` (`flight/imu.c:65`, asignado en `sensors/initialisation.c:738` desde `magDeclinationFromConfig`) en `imu.c:166`. Dos paths, un dead-store. Unificar.
- **[MEDIA] Bug de formato oculto por `-Wno-format`**: `io/serial_cli.c:2779` — `printf("# rssi: %d %d %\r\n", rssi, calculateRssiPercentage());`: **3 especificadores de formato (`%d %d %`) para 2 argumentos** (el `%` final es inválido). Además `telemetry/mfd.c:144`: `sprintf` con formato `"%u\0"` sin sentido y `%u` sobre `int16_t`.
- **[BAJA] Typo en macro**: `MAVLIN_TELEMETRY_FIX` en `telemetry/mavlink.c:55` (falta la O).
- **[BAJA] Nombres de variable de una letra / genéricos**: `tracker/telemetry.c:61` `uint8_t a;`; `tracker/mfd.c:43` `uint8_t state = 0;`; `tracker/rvosd.c:88-89` `lat/lon`; `telemetry/mavlink.c:71-73` `msg/len` (colisionan por nombre con locales en `tracker/crossfire.c:45`, `io/serial_cli.c:1148,1418` — shadowing frágil); `tracker/main.c:172` `time`.
- **[BAJA] `tracker/telemetry.c:49-67`**: globales `telemetry_provider`, `telemetry_fixtype` (strong), `LOCAL_GPS` (:63, common) y `chars/sentences` (:65-67) que además son **sombreados por locales** en `encodeTargetData()` (:87-88) mientras `gps_encodeTargetData()` usa los globales (:121) — confusión garantizada para el próximo lector.
- **[MEDIA] Variable de vuelo definida en el módulo serie**: `io/serial.c:80` define `int16_t magHold;`, externada en `mw.h:20` y usada en `flight/navigation.c:337-346`. Responsabilidad mal ubicada.
- **[MEDIA] Typo de guard**: `io/serial.c:265`: `!defined(USE_SOFTSERIAL1)` aparece **dos veces**; la segunda debería ser `USE_SOFTSERIAL2`.
- **[MEDIA] Beeper partido en tres sitios**: lógica en `io/beeper.c` (378 l.), pero `beeperInit` está en `drivers_esp32p4/gpio_led_beeper_esp32p4.c:116` y `systemBeep` en `:121`; macros en `drivers/sound_beeper.h:22-27`. Difícil de rastrear.
- **[MEDIA] Mezcla de unidades millis/micros**: `io/statusindicator.c:41-42` (`warningLedResetTimer`: `millis() + 500000`) vs `:74-75` y `:80` (`warningLedRefresh`/`Update` usan `micros()`) — comparación inválida entre unidades. (Agravante: muerto hoy porque `LED1` no existe y `warningLed*` no enlaza.)
- **[MEDIA] Nombre mal escrito consistente**: `performAcclerationCalibration` (falta la 'e') en `sensors/gyro.c:69` (static) y `sensors/acceleration.c:79` (extern). Enlaza porque el typo es congruente, pero es trampa para mantenimiento.
- **[MEDIA] Convenciones GPIO incompatibles**: `drivers/gpio.h` usa la convención STM32 `digitalHi/Lo(GPIO_TypeDef*, pin)` (número crudo de pin), mientras `include/platform.h:20-35` usa pointers mágicos (`USART1=(USART_TypeDef*)1`, `GPIOA=(GPIO_TypeDef*)1`) y el pin `0x0200` como botón virtual. Dos modelos conviviendo (ver también §6.2 drivers: `digitalHi/Lo` con límite mágico `i < 56`).
- **[BAJA] Cabeceras que incluyen headers inexistentes**: `drivers/timer_stm32f10x.h`/`timer_stm32f30x.h` referencian headers STM32 que no existen en el árbol (enmascarado por los shims ESP32P4). Ídem funciones declaradas sin implementación en el árbol: `drivers/light_ws2811strip.h:31,36`, `sensors/sonar_hcsr04.h:30,33`, `drivers/timer.h`, `drivers/flash_m25p16.h`, `io/serial_softserial.h`.
- **[BAJA] Defaults incoherentes**: `config/config.c:604-607` activa `FEATURE_ONESHOT125`, `FEATURE_VBAT`, `FEATURE_LED_STRIP` en una rama de boards muertas; `FEATURE_LED_STRIP` se activa aunque todo el código `LED_STRIP` está excluido por preprocesador (§6.1).
- **[INFO] Autocorrección del análisis**: una afirmación previa sobre "`#else` sin punto y coma en `compass_hmc5883l.c:132`" no pudo re-verificarse (el archivo no contiene ningún `#else`) y se descarta.

### 6.3 Duplicación y reutilización

#### Capa de aplicación

- **[MEDIA] `wifi_manager.cpp:272-291`** — los dos bucles UDP ELRS/mLRS (`while (parsePacket())` + `read` + `esp32_udp_telemetry_push`) se repiten byte a byte. Extraer `pump_udp(WiFiUDP&, uint32_t&)`.
- **[MEDIA] `wifi_manager.cpp:225-229 y 296-301`** — la selección de red (`if (currentTarget==ELRS) WiFi.begin(ELRS…) else WiFi.begin(MLRS…)`) aparece en `wifi_mgr_reconnect` y de nuevo en el retry del loop. Helper `wifi_begin_current_target()`.
- **[MEDIA] `hud.cpp` — manejo de botones repetitivo**: cada página repite el patrón `hit()` + `trigger_flash(id)` + acción en cadenas `if/else` largas (`render_menu_page:490-532`, `render_cfg_page:588-601`, `render_diag_page:675-685`, `render_wifi_page:743-748`). Además `fill_round_rect:273-286` y `draw_round_rect:288-304` duplican el cálculo de arco de esquina (`sqrtf`). Considerar tabla de botones (rect+id+callback) y extraer la geometría común.
- **[BAJA] `audio_ui.cpp:140-152`** — `audio_play_tap` y `audio_play_confirm` casi idénticas (difieren solo en el valor `snd`). Helper `audio_play(uint8_t snd)` interno.
- **[BAJA] Duplicación conceptual del botón home**: coexisten shim `GPIO_ReadInputDataBit` (`platform.h:33-38`) + variable `esp32_virtual_home_btn` + debounce del núcleo (`tracker/main.c:716-738 updateDigitalButtons`) + lógica de pulsación (`updateSetHomeButton:1101`). Cuatro capas para un solo botón.

#### Drivers de hardware

- **[MEDIA] Dos stacks I2C paralelos** (buses físicos distintos, no es duplicación del mismo bus, pero la configuración está repartida en 4 lugares): (1) core: `bus_i2c_esp32p4.c` sobre `driver/i2c_master`, `I2C_NUM_1`, GPIO 30/31, 50 kHz — solo RM3100 (`compass_rm3100.c:63,74,77,82,274`) y CLI `i2c_scan` (`serial_cli.c:2487`); (2) aplicación: Arduino `Wire` (`main.cpp:30-31`, `I2C_NUM_0`, GPIO 7/8, 100 kHz) + `esp_lcd_panel_io_i2c` para GT911 (`gt911_touch.cpp:43-49`) + ES8311 directamente por Wire (`audio_ui.cpp:21-31`, addr 0x18 compartiendo bus con GT911 0x5D). No hay colisión de pines ni puertos, pero frecuencia/pull-ups/pines se configuran en `target.h`, `main.cpp`, `gt911_touch.cpp` y `audio_ui.cpp`. Centralizar en `pins_config.h`/`target.h` y un único módulo de init I2C.
- **[BAJA] Dos wrappers de touch** (`esp_lcd_touch*.c/h` componente vendored + `gt911_touch.cpp/h` clase C++): son capas, no duplicados (la clase es un adaptador de ~80 líneas usado por el HUD). Alternativa: el componente gestionado `espressif/esp_lcd_touch_gt911` (no está en `src/idf_component.yml`, que solo pide `idf >= 5.1`), evitando mantener copias locales modificadas. Nota: `esp_lcd_touch.h:26-27` hardcodea `CONFIG_ESP_LCD_TOUCH_MAX_BUTTONS/POINTS`, ocupando el namespace de sdkconfig (mala práctica).
- **[BAJA] Tamaño EEPROM `0x1000` definido dos veces sin enlace**: `eeprom_nvs_esp32p4.c:8` (`U360GTS_EEPROM_SIZE`) y `config.c:87-88` (extern + `FLASH_TO_RESERVE_FOR_CONFIG 0x1000`). Si divergen, corrupts silenciosas. Cabecera común.
- **[BAJA] Constantes de resolución duplicadas** — ver §6.2 (`LCD_H_RES` 3 veces con nomenclaturas distintas).
- **[BAJA] Componentes Espressif duplicados por diseño** (`esp_lcd_st7701*`, `esp_lcd_touch*` son copias vendored del componente oficial, licencia Apache-2.0 presente). Aceptable para portabilidad, pero conviene anotar la versión de origen (la macro de versión está comentada en `esp_lcd_st7701.c:19`).

#### Núcleo u360gts — mapa de duplicación ("multiple common")

**Mecanismo** (`platformio.ini:22` pasa `-fcommon`): las definiciones *tentativas* (sin inicializador) a nivel de fichero se emiten como símbolos COMMON que el enlazador fusiona en una única copia; cualquier definición **inicializada** (strong) gana y absorbe a los commons. El firmware **solo enlaza gracias a `-fcommon`**. Mapa verificado contra `firmware.map`:

| Grupo | Definiciones (archivo:línea) | TUs afectadas | Avisos |
|---|---|---:|---:|
| `OFFSET`, `OFFSET_TRIM`, `pwmPan0`, `pwmPanPin`, `pwmPanCalibrationPulse`, `DECLINATION` | `config/config.h:45-51` (§5.1a) | 47 | 32 c/u |
| 36 variables TinyGPS (`_course`, `_altitude`, `_speed`, `_latitude`, `_longitude`, `_date`, `_time`, `_fixtype`, `_numsats`, `_hdop`, `_parity`, `_term`, `_good_sentences`, `_sentence_type`, `_is_checksum_term`, `_passed_checksum`, `_failed_checksum`, `_gps_data_good`, `_fix_type`, `_term_offset`, `_term_number`, `_encoded_characters` y sus pares `_new_*`/`_last_*`) | `tracker/TinyGPS.h:45-78` (§5.1b), **sin guarda** | 4 (`tracker/main.c:102`, `telemetry/position_estimation_log.c:65`, `tracker/telemetry.c:25`, `tracker/TinyGPS.c:25`) | 3 c/u (~135) |
| `targetLast`, `targetCurrent`, `targetEstimated` | `tracker/gps_estimation.h:58-60` (§5.1c), **sin guarda** | 8-9 | 8 c/u |
| `inputSource_e` (variable, no tipo — §5.2) | `flight/mixer.h:98-115` | 21 | 19 |
| `telemetry_fixes`, `telemetry_millis` | tentativas `tracker/main.c:323-324` vs **strong** `tracker/telemetry.c:53,55` (`= 0`) — la strong gana y comparten storage | 2 | — |
| `alt` | tentativas `tracker/mfd.c:28`, `tracker/frskyd.c:68`, `tracker/frskyx.c:83`, `tracker/rvosd.c:75` | 4 parsers | 1 |
| `sats` | tentativas `tracker/frskyd.c:71`, `tracker/frskyx.c:84`; **strong `= 0`** `tracker/rvosd.c:90` (gana rvosd) | 3 | 1 ("definition of `sats`" entre `tracker/rvosd.c.o` y `tracker/telemetry.c.o`) |
| `fix`, `NS`, `EW`, `lat_bp`, `lon_bp`, `lat_ap`, `lon_ap` | `tracker/frskyd.c:72,69-70,74-77` + `tracker/frskyx.c:85,87-88,91-94` | 2 parsers | 1 c/u |
| `azimuth`, `distance` (RX↔TX) | `tracker/mfd.c:30` / `tracker/main.c:222` (tentativas) vs strong `telemetry/mfd.c:100,98` — **ver §5.11: lazo auto-referencial activo** | 4 | — |
| `ubx_protocol_bytes`, `ubs_nav_fix_type`, `ubx_nav_status_bits` (variables BSS + namespace contaminado) | `io/gps.c:789-819` (§5.2) | 1 | 0 (TU único) |

**Lecturas clave del mapa**:

1. Los parsers de protocolo RX (`frskyd`, `frskyx`, `mfd`, `rvosd`) comparten `alt/sats/fix/NS/EW/lat_*` asumiendo **exclusión mutua implícita** (un protocolo RX activo a la vez). Frágil por diseño: cualquier cambio que active dos parsers a la vez corrompe estado. Prefijar por protocolo (`frskyd_alt`…) o hacerlas `static` por fichero.
2. `telemetry/mavlink.c:71-79` añade globales con nombres genéricos (`msg`, `len`, `gpsStatus`, `apmMode`, `vgnd`, `mavlink_timer`) — `len`/`msg` colisionan por nombre con locales de `tracker/crossfire.c:45` e `io/serial_cli.c:1148,1418` (hoy shadowing inofensivo, pero frágil).
3. **Duplicación de constantes de configuración**: `MAX_PWM_MOTORS/MAX_PWM_SERVOS` (`drivers/pwm_mapping.h:20-21`) vs `MAX_SUPPORTED_MOTORS/MAX_SUPPORTED_SERVOS` (`flight/mixer.h:20-21`) — dos fuentes de verdad sincronizadas solo por los `#if` de `build_config.c:30-36`. Y los bits de `features_e` (`config.h:38-40`) duplicados a mano en `hud.cpp:79-82`.
4. **Pares sospeitados resueltos**: `tracker/compass.c`, `tracker/gps.c`, `tracker/compass.h`, `tracker/frsky.h`, `tracker/servos.h` son ficheros **vacíos** (no implementaciones duplicadas de `sensors/compass.c` ni de `io/gps.c`). `tracker/mfd.c` vs `telemetry/mfd.c` no son duplicados funcionales sino RX vs TX que **comparten variables por fusión common** (§5.11). La duplicación real está en las cabeceras (TinyGPS.h, config.h, gps_estimation.h) y en los parsers.

**Duplicación en la parte 1 (I/O, sensores, RX, config):**

- **[MEDIA] Parsers de protocolos RX con boilerplate duplicado**: `rx/sbus.c`, `rx/sumd.c`, `rx/sumh.c`, `rx/xbus.c`, `rx/spektrum.c` (~1.112 líneas) repiten el esqueleto de parseo de frames — y **todos están muertos** en este target (§6.1). Candidatos a eliminación o a una librería común si se reactivan.
- **[BAJA] `io/serial_msp.c`: dos versiones de `mspProcess`** (regiones `:1830-1890`), ambas muertas (§5.15).
- **[BAJA] Defaults por board en `config/config.c`**: bloques ALIENWII32/ALIENWIIF3 (`:610-626`) y otros repiten las mismas asignaciones de forma casi idéntica — y las ramas están muertas (§6.1).
- **[BAJA] ADC con doble implementación**: `drivers/adc.c` vs el stub `drivers_esp32p4/adc_spi_stubs_esp32p4.c` — el stub gana y devuelve 0 (§5.14); latente colisión de símbolos si alguien activa `USE_ADC`.
- **[BAJA] Capa de portabilidad duplicada**: typedefs STM32 en `include/platform.h` + defines en `target.h` + shims en `src/drivers_esp32p4/` (p.ej. `pwm_esp32p4.c` con `pwmRxInit:89`, `pwmRead`/`ppmRead:94/100`) conviven con las implementaciones originales del core — tres niveles para una sola responsabilidad.

### 6.4 Prácticas y bad smells

#### Capa de aplicación

- **[ALTA] `Serial0` sin timeout de TX** — ver §5.8.
- **[MEDIA] `audio_ui.cpp:134-135`** — retorno de `xTaskCreate` ignorado: se crea la cola y, si existe, se lanza la tarea sin comprobar su retorno; `audioReady=true` se pone igualmente. Si `xTaskCreate` falla, `audioReady` queda en `true` pero nadie drena la cola (los `xQueueSend(…,0)` la llenan y descartan). `if (xTaskCreate(...)==pdPASS) audioReady=true;`.
- **[MEDIA] `hud.cpp:330-345`** — fallo de alloc de framebuffer (2×750 KB en SPIRAM) sin diagnosticar: si `heap_caps_malloc` y el fallback `ps_malloc` fallan, `fb/fbOut` quedan NULL **sin log** y `hud_update:760` retorna en silencio (HUD muerto sin causa visible). Loguear el fallo.
- **[MEDIA] Acoplamiento frágil botón virtual ↔ throttle de repintado**: `render_hud_page` solo escribe `esp32_virtual_home_btn` (`hud.cpp:390`) en los frames que repinta; `hud_update` throttlea a 250 ms salvo tap/release (`:782`) y el loop principal pinta cada 30 ms (`main.cpp:56`). Mantener pulsado funciona solo porque el valor persiste hasta el frame de release. Además una pulsación larga (>2 s) sobre "SET HOME" dispara el **RESET de home** del núcleo (`tracker/main.c:1141-1147`), algo no evidente en la UI. Desacoplar detección de botón del repintado; reflejar long-press en la UI.
- **[MEDIA] `wifi_manager.cpp:56`** — `++` sobre tipo `volatile` deprecado (`-Wvolatile` en el build): `staDisconnects++`.
- **[BAJA] Delays bloqueantes en contexto de loop**: `wifi_manager.cpp:223` `delay(50)` dentro de `wifi_mgr_reconnect`, invocado desde el loop vía `wifi_mgr_set_target` (tap en HUD) → 50 ms de bloqueo del bucle principal. (`main.cpp:25` `delay(200)` y `u360gts_init.c:92` `delay(50)` son de setup/arranque, aceptables.) Backoff no bloqueante.
- **[BAJA] Doble inicialización de Serial**: `Serial.begin(115200)`/`Serial0.begin(115200)` en `main.cpp:22,24` y de nuevo en `esp32_usb_begin()` (`usb_cdc_bridge.cpp:10-11`, llamado al abrir el puerto VCP por `USE_VCP`). Redundante; además `esp32_usb_begin` re-hace `Serial.begin` sin reaplicar `setTxTimeoutMs(0)` — depende de que `main.cpp:23` haya corrido antes (orden frágil).
- **[BAJA] Credenciales hardcodeadas en fuente**: `wifi_manager.cpp:11` `ELRS_PASS "expresslrs"`, `:31` `AP_PASS "UkaPikaPony"`, SSIDs fijos (`:10,13`). Mover a NVS/config si debe ser configurable.
- **[BAJA] Manejo de errores inconsistente entre capas**: la UI/audio son gracefully (loguea y retorna: `audio_ui.cpp:122-130`, `wifi_manager.cpp:216`), pero los drivers LCD/táctil usan `ESP_ERROR_CHECK` (abort) — p. ej. `gt911_touch.cpp:68`; `u360gts_init.c` ignora retornos de `initEEPROM/readEEPROM` (estilo núcleo). Criterio uniforme: log + degradación vs abort.
- **[INFO] Concurrencia**: sin ISR en la capa de aplicación. `wifi_event_handler` (`wifi_manager.cpp:52-80`) corre en contexto de tarea Wi-Fi y toca `volatile staDisconnects/staLastReason` + `Serial.printf` (guardado por `cliMode`, `:62`). Los rings `udpRxBuf`/`tcpRx` se producen y consumen desde la misma tarea loop, sin race real; `volatile` es defensivo. Tarea de audio dedicada con cola thread-safe. Modelo de tareas razonable; documentarlo.

#### Drivers de hardware

- **[ALTA] `failureMode` bucle infinito** — ver §5.7.
- **[ALTA] Símbolos PPM indefinidos** — ver §5.3.
- **[MEDIA] Esperas bloqueantes**: init (aceptables pero cuantificables): reset panel 10+120 ms (`esp_lcd_st7701_mipi.c:156-158`), sleep-out 120 ms + 20 ms en init cmds (`:262-263`), sleep 100 ms (`:474`), GT911 reset 10+10 ms (`esp_lcd_touch_gt911.c:230-232`), `delay(50)` en `u360gts_init.c:92`, `delay(200)` en `main.cpp:25` — total de arranque ~0,5 s solo en delays. **Runtime**: `compass_rm3100.c:66` `delay(2)` ×3 reintentos y `:98` `delay(1)` en el bucle de lectura — bloqueantes en el loop del tracker cuando hay errores I2C (más frecuentes a 50 kHz, §5.9). Transacciones I2C con timeout de 50 ms bloqueante (`bus_i2c_esp32p4.c:90,114,133,142`).
- **[MEDIA] Errores de ESP-IDF ignorados**: `serial_esp32p4.c:254` (`uart_driver_install` sin comprobar — si falla, `uart_write_bytes/read_bytes` operan sobre driver inexistente); `pwm_esp32p4.c:32,44` (`ledc_timer_config`/`ledc_channel_config` — servos sin PWM y sin diagnóstico); `gpio_led_beeper_esp32p4.c:72,111` (`gpio_config`); `gt911_touch.cpp:44,49` (`i2c_master_get_bus_handle`, `esp_lcd_new_panel_io_i2c` — si `Wire.begin` no corrió antes, `tp_io_handle` queda inválido y `tp` NULL → crash en `getTouch` (`hud.cpp:763`); orden implícito no documentado entre `main.cpp:30` y `touch.begin()`); `eeprom_nvs_esp32p4.c:34` (`nvs_get_blob` sin comprobar; blob de otro tamaño pasaría desapercibido; `:16-20` si `nvs_flash_init` falla por causa distinta de NO_FREE_PAGES, reintenta sin log y `esp32_nvs_save` devuelve false → termina en `failureMode`).
- **[MEDIA] Fugas de memoria en rutas de error**: `esp_lcd_st7701_mipi.c:123-129` — la etiqueta `err:` hace `gpio_reset_pin` pero **no hace `free(st7701)`** (el struct calloc'd en `:57` se pierde; la versión RGB sí libera, `esp_lcd_st7701_rgb.c:153-160`). `esp_lcd_touch_gt911.c:107-117` — en error hace `del()` y luego escribe el puntero colgante en `*out_touch` (`:115`). `st7701_lcd.cpp:168,173` — `new uint8_t[]{0x00}` sin `delete[]` en cada llamada a `te_on/te_off` (hoy código muerto, pero trampa).
- **[MEDIA] `serial_esp32p4.c:159-163,195-199` y `:32-33`** — `uartTotalTxBytesFree` devuelve siempre 255 y "TX buffer empty" siempre `true`: miente al core; con ráfagas >512 B (ring TX de `:254`) `uart_write_bytes` puede bloquear el loop sin que el core lo vea venir.
- **[BAJA] `st7701_lcd.cpp:154`** — `fillScreen` hace `heap_caps_malloc(480*40*2)` = 38.400 B internos por llamada (se libera; correcto, pero podría ser estático/PSRAM) y `:159` hardcodea "20 bloques × 40 filas = 800 filas" en vez de usar `LCD_V_RES`.
- **[BAJA] Estado global y buffers estáticos**: globales no estáticos en `st7701_lcd.cpp:37-38` (`panel_handle`, `io_handle`) y `gt911_touch.cpp:15-19` (`tp`, `tp_io_handle`, `touch_strength`, `touch_cnt`) — contaminación de namespace; `static` donde corresponda.
- **[BAJA] `eeprom_nvs_esp32p4.c:18`** — `nvs_flash_erase()` borra **toda** la partición NVS (incl. calibración WiFi `nvs.net80211`) cuando hay NO_FREE_PAGES; raro pero destructivo.
- **[BAJA] `pwm_esp32p4.c:56-57`** — clamp 500–2500 µs impide el "matar servo" con 0 que hace `mixer.c:583` (ruta de mezclas 3D/3+ servos, hoy no usada con 2 servos). `:45` escribe el pulso central dentro del init → los servos se mueven en cada arranque (considerar soft-start).
- **[BAJA] Estilo/nombres**: nombres de example sin limpiar (`example_bsp_*`, `TAG = "example"` en `st7701_lcd.cpp:36,45,59,70`), comentarios en chino (`st7701_lcd.cpp:26,47,85,91,132`), comentario equivocado "创建JD9365控制面板" para un ST7701 (`:96`), typo "surrent" (`esp_lcd_st7701_mipi.c:38`), `draw16bitbergbbitmap` (`st7701_lcd.cpp:141`), dobles `;;` (`esp_lcd_st7701_mipi.c:434,442`), `i2cSetOverclock(uint8_t OverClock)` con parámetro camelCase (`bus_i2c_esp32p4.c:50`, heredado del core), `esp_lcd_touch_gt911.c:16` incluye `driver/i2c.h` (legacy deprecado en IDF 5.x) sin usarlo.
- **[INFO] ISR/concurrencia**: no hay ISRs en los drivers (INT del GT911 no se usa; polling). `portENTER_CRITICAL` del GT911 (`esp_lcd_touch_gt911.c:152,165,179,195`) es correcto. Ring UDP (`serial_esp32p4.c:102-114` vs `:177-181`) productor/consumidor en la misma tarea loop — OK. `devCache` de bus_i2c no es thread-safe pero solo se usa desde la tarea loop.

#### Núcleo u360gts

- **[ALTA] Estrategia de watchdog inexistente**: grep de `esp_task_wdt|watchdog|TASK_WDT` en todo `src/` → 0 coincidencias. Sumado a `failureMode` en bucle infinito (§5.7) y `blinkLeds` bloqueante (§5.13), un fallo grave deja el tracker colgado sin recuperación ni feedback. Configurar task WDT de aplicación + reinicio con contador de intentos.
- **[ALTA] Estado global sin namespace compartido entre subsistemas RX/TX** (§5.11, §6.3): el RX y el TX de MFD pelean por `azimuth`/`distance`; los parsers de protocolo comparten `alt/sats/fix/NS/EW` asumiendo exclusión mutua implícita.
- **[MEDIA] Aritmética en float dentro del lazo de control mezclada con enteros**: EPS/`calcTilt`, `gps_estimation`, `TinyGPS` trabajan en float; `tracker/main.c:142` usa `map(long,...)` con float y `main.c:657` hace cast `int16_t`→`uint16_t pwmTilt` — conversiones implícitas que `-Wno-int-conversion`/`-Wno-sign-compare` ocultan.
- **[MEDIA] Mezcla C/C++ sin disciplina**: `hud_bridge.c:35-36` re-declara `extern` por miedo a que `config.h` "no sea C++-safe" (`hud.cpp:78` lo admite en comentario); `hud.cpp:79-82` duplica bits de `features_e` a mano. La causa raíz son las definiciones en cabeceras (§5.1); corregida ésta, desaparece el workaround.
- **[MEDIA] Re-declaraciones `extern` redundantes tras include**: `tracker/main.c:290-292` re-declara `targetLast/targetCurrent/targetEstimated` que ya vienen de `tracker/gps_estimation.h` incluido en `:104`. Indica que los autores ya no confiaban en las cabeceras — síntoma del problema de fondo.
- **[MEDIA] Todos los parsers RX de `tracker/` se compilan siempre** (sin guardas `#ifdef`): MFD, FrSky-D, FrSky-X, RVOSD, LTM, Crossfire, PITLab, MAVLink — ~4.900 líneas que ocupan flash (89,4 % usada) pero que en runtime solo usan uno (selección vía `protocol_detection.c`). Valorar filtrado condicional por build o, al menos, documentar que la flash se paga por soportar todos los protocolos.
- **[BAJA] Código muerto/commentado en caliente** y vendor dump — ya detallados en §6.1 y §5.4.
- **[INFO] Arquitectura de entrada**: `src/main.cpp` (Arduino `setup()`/`loop()`) delega en `tracker_setup()`/`tracker_loop()` (`tracker/main.c`) — no hay dos "mains" en conflicto; el patrón es correcto y está documentado en §2.3.
- **[ALTA] Busy-wait en TX serie**: `io/serial.c:411-416` `waitForSerialPortToFinishTransmitting` = `while (!empty) delay(10);` — bloquea el hilo llamante. (Análogo al `delay(40)` de batería en el lazo de control, §5.14.)
- **[MEDIA] Función no-void sin retorno**: `rx/rx.c:285-287` `isRxDataDriven` con cuerpo vacío (sin `return`) — UB si llegara a enlazarse. Oculta por `-Wno-return-type`.
- **[BAJA] Delays de init cuantificados**: `io/display.c:1354,1357` `delay(200)`×2 en `displayInit` (400 ms); detección de brújula `compass_hmc5883l.c:186-240` ≈ **1,35 s bloqueantes** (50+100+10×50+10×50+100 ms) dentro de `hmc5883lDetect` ← `sensorsAutodetect`; drivers ak8975/rm3100 con delays similares. Aceptable solo en init — ver P3.
- **[BAJA] Truncación implícita**: `compass_hmc5883l.c:261-263`: `(int16_t)(buf[0] << 8 | buf[1]) * magGain[X]` — el producto float se trunca implícitamente a int16 sin control de rango.
- **[INFO] Sin globals mutadas en ISR**: no se encontró ningún `IRQHandler`/`ISR(` en `src/u360gts/` ni `src/drivers_esp32p4/` (el único `gpio_isr_handler_add` está en `src/touch/esp_lcd_touch.c:225`, fuera de este alcance). El modelo es de **loop cooperativo**; los callbacks serie ESP32 (`serial_esp32p4.c:217-270`) se registran pero la gestión de buffers es del driver IDF.
- **[INFO] Dependencia implícita del framework**: `delay`/`micros`/`millis` se declaran en `drivers/system.h:22-25` sin definición en `src/`; las provee el framework Arduino (verificado en `nm`: `40029764 T delay`, `40029732 T micros`, `40029744 T millis`). Enlaza bien, pero la dependencia no está documentada.

---

## 7. Recomendaciones priorizadas

### P0 — Correcciones de riesgo funcional (cambios pequeños, impacto directo en el vuelo)

1. **Sacar las definiciones de variables de las cabeceras** y dejar solo `extern`: `config/config.h:45-51` (6 globales → `config.c`), `tracker/TinyGPS.h:45-78` (36 tentativas → `TinyGPS.c` + guarda de inclusión), `tracker/gps_estimation.h:58-60` (3 globales → `gps_estimation.c` + guarda). Retirar entonces `-fcommon` de `platformio.ini`. (§5.1)
2. **Corregir los enums colgantes**: `typedef enum {...} inputSource_e;` en `flight/mixer.h:98-115`; ídem en `io/gps.c:789-819` (3 enums, y corregir el typo `ubs_`); nombrar los dos typedef anónimos de `tracker/main.c:203-210,275-280`. (§5.2)
3. **Corregir los bugs funcionales de TinyGPS** (§5.10): restaurar los inicializadores `GPS_INVALID_F_ANGLE/ALTITUDE/SPEED = 1000.0/1000000.0/-1.0`; añadir el `return` que falta en `f_hdop()` (`TinyGPS.c:448-451`); cambiar `lat`→`lon` en `TinyGPS.c:390`; añadir `#include <math.h>` en `TinyGPS.c`, `gps_estimation.c`, `pitlab.c`, `tracker/main.c`. **Impacto directo en la precisión del seguimiento del objetivo.**
4. **Separar el estado RX↔TX de MFD**: renombrar `azimuth`/`distance` (`mfd_rx_azimuth`/`mfd_tx_azimuth`…) o hacerlas `static` por fichero — hoy el TX sobrescribe el estado RX cada 125 ms creando un lazo auto-referencial. (§5.11)
5. **Definir o eliminar los símbolos huérfanos**: `isPPMDataBeingReceived`/`resetPPMDataReceivedState` (`rx/rx.c:348,352`), `mwDisarm`/`mwArm`/`applyAndSaveAccelerometerTrimsDelta`/`handleInflightCalibrationStickPosition` (`mw.h:22-26`, llamadas en `rc_controls.c`/`failsafe.c`), los externos `InflightcalibratingA`/`AccInflightCalibration*` de `sensors/acceleration.c:45-49`, `imuUpdate`, `calcTargetDistanceAndHeading`/`setHome`. Sobreviven solo por `--gc-sections`; el enlace fallará en cuanto alguien reactive esas rutas. (§5.3, §5.12)
6. **Decidir el destino de la monitorización de batería**: hoy `vbat` es siempre 0 (stub ADC + `adcInit` bajo `#ifdef USE_ADC` nunca ejecutado) y encima hay un `delay(40)` bloqueante en cada iteración del lazo de control (`sensors/battery.c:94`). Implementar lectura real o quitar el módulo y sus llamadas del lazo. (§5.14)
7. **Decidir el destino de la ruta MSP-RX**: está deshabilitada por código comentado (`io/serial.c:403,408`) pese a `SERIAL_RX`/`TELEMETRY` activos — o se rehabilita o se elimina el ~75 % muerto de `serial_msp.c` documentando que MSP es solo-TX. (§5.15)
8. **Sustituir `failureMode`** (`system_esp32p4.c:21-27`) por log + `esp_restart()` con contador de intentos y feedback LED/beep; especialmente la ruta de fallo de `writeEEPROM` (freeze en pleno vuelo). Configurar task WDT de aplicación (hoy 0 referencias a watchdog en `src/`). (§5.7, §5.13)
9. **`Serial0.setTxTimeoutMs(0)`** en `main.cpp` junto a `Serial`. (§5.8)
10. **Unificar pines del LCD**: usar el parámetro del constructor / `pins_config.h` en vez de los hardcoded `GPIO_NUM_5`/`GPIO_NUM_23` (`st7701_lcd.cpp:31,33,114`). (§5.6)
11. **Usar `I2C_EXT_FREQ_HZ` (400 kHz) como default** del bus I2C externo de la brújula (`bus_i2c_esp32p4.c:13`); valorar quitar los `delay()` de reintentos de `compass_rm3100.c`. (§5.9)

### P1 — Higiene de compilación y build

12. **Retirar los flags `-Wno-*` de uno en uno**, corrigiendo lo que aparezca; empezar por `-Wno-implicit-function-declaration` (destapan §5.5), `-Wno-return-type` (destapa §5.10.2 y `isRxDataDriven` en `rx.c:285-287`) y `-Wno-format` (destapa `serial_cli.c:2779` y `telemetry/mfd.c:144`). Los flags de supresión aplicados a TUs C++ generan además 107 warnings de ruido (§4.3). (§4.2)
13. **Añadir prototipos** de `displayCliMode`, `updateEPSParams`, `gps_encodeTargetData` (declarar en `tracker/telemetry.h`) antes de su uso; incluir `<stdio.h>` en `telemetry/mfd.c`. (§5.5)
14. **Purgar MAVLink vendorizado**: eliminar los 17 dialectos, `all/`, `test/`, `python_array_test/`, `message_definitions/` y los 18 `testsuite.h` (~107.900 líneas, 52 % del vendor). Considerar generar solo los mensajes comunes necesarios. (§5.4)
15. **Excluir `lcd/esp_lcd_st7701_rgb.c` del build** (o filtrarlo) mientras la ruta MIPI sea la única soportada — hoy consume flash sin usarse. (§6.1)

### P2 — Mantenibilidad y reutilización

16. **Consolidar la configuración de pines** en una única fuente (`pins_config.h`/`target.h`): audio, LCD, táctil, I2C (frecuencia/pines), LED/beeper. Eliminar las cadenas de pines hardcoded en el HUD (`hud.cpp:652-654`). (§6.2)
17. **Crear `esp32_glue.h`** con los prototipos compartidos `esp32_usb_*`/`esp32_tcp_*`/`esp32_udp_*` en vez de triplicarlos (`usb_cdc_bridge.cpp`, `serial_esp32p4.c`, `wifi_manager.cpp`). (§6.2)
18. **Centralizar constantes**: resolución LCD (1 pareja de macros), π, tamaño EEPROM 0x1000, puertos Wi-Fi, umbrales RSSI; unificar `MAX_PWM_MOTORS/MAX_PWM_SERVOS` (`drivers/pwm_mapping.h:20-21`) con `MAX_SUPPORTED_MOTORS/MAX_SUPPORTED_SERVOS` (`flight/mixer.h:20-21`) y los bits de `features_e` duplicados en `hud.cpp:79-82`. (§6.2, §6.3)
19. **Eliminar `tracker/Arduino.h`** (macros `PI/radians/degrees/sq` duplicadas del core, hoy idénticas por casualidad) y renombrar/borrar el header vacío `tracker/config.h` (shadowing con `config/config.h`). (§6.2)
20. **Prefijar las variables de los parsers de protocolo** (`frskyd_alt`, `frskyx_alt`…) o hacerlas `static` por fichero, eliminando la dependencia de exclusión mutua implícita. (§6.3)
21. **Extraer helpers duplicados**: `pump_udp`, `wifi_begin_current_target`, `audio_play(snd)`, geometría de esquinas redondeadas, tabla de botones del HUD. (§6.3)
22. **Corregir rutas de error de drivers**: liberar `st7701` en la ruta MIPI `err:` (`esp_lcd_st7701_mipi.c:123-129`), no escribir punteros colgantes en `esp_lcd_touch_gt911.c:107-117`, comprobar los retornos IDF listados en §6.4.
23. **Limpiar código muerto del núcleo (parte 2)**: ficheros vacíos de `tracker/` (`gps.c`, `compass.*`, `frsky.h`, `servos.h`), `flight/gtune.c`, cuerpo de `flight/altitudehold.c`, `mixTable`/`writeServos`/`updateGpsStateForHomeAndHoldMode`/`updateGpsWaypointsAndMode`, `common/colorconversion.c`, macros `TIME_SECTION_*` y `sectionTimes`, `build_config.c` no-op, `calculateThrottleStatus` sin return, bloque `#ifdef HOTT` de `tracker/hott.cpp` (mina de redefiniciones). (§6.1)
24. **Limpiar código muerto de I/O/sensores/RX (parte 1, ~4.600-5.100 líneas)**: `blackbox/` completo (2.132 l., 100 %), `io/ledstrip.c` (1.055), `io/serial_1wire.c` (257), `io/flashfs.c` (568), `sensors/sonar.c` (146), cuerpo de `sensors/barometer.c`, pipeline RX serial (`rx.c` sin `serialRxInit`, sbus/sumd/sumh/xbus/spektrum/msp), dead blocks de `io/display.c` (`#if 0`) y `statusindicator.c` (LED1 inexistente). Eliminar o dejar bajo build flags explícitos. (§6.1)
25. **Micro-correcciones del núcleo**: typo `USE_SOFTSERIAL1` duplicado en `io/serial.c:265` (debía ser `USE_SOFTSERIAL2`); renombrar `performAcclerationCalibration` (typo congruente en `gyro.c:69` + `acceleration.c:79`); mover `magHold` de `io/serial.c:80` a `flight/navigation.c`; unificar el beeper (hoy partido en `io/beeper.c` + `gpio_led_beeper_esp32p4.c:116,121` + `sound_beeper.h`); arreglar la mezcla millis/micros de `statusindicator.c:41-42` vs `:74-80`; limpiar defaults incoherentes de `config.c:604-626` (rama muerta activa `FEATURE_LED_STRIP` excluido por preprocesador); añadir `return` a `isRxDataDriven` (`rx.c:285-287`). (§6.2, §6.4)
26. **Unificar el path de declinación magnética**: `DECLINATION` es dead-store (`config.c:742`); el rumbo real usa `magneticDeclination` (`imu.c:65,166`). (§6.2)
27. **Añadir `LICENSE` (GPL-3.0) y `README.md`** en la raíz; hacer commit de `src/idf_component.yml` o eliminarlo. (§3.3)
28. **Borrar código comentado** listado en §6.1 (vive en el historial de git), incluidas las llamadas a `mspProcess` comentadas en `io/serial.c:403,408` si se decide no rehabilitar MSP-RX (§5.15).

### P3 — Robustez a medio plazo

29. **GT911**: probar ambas direcciones I2C (0x5D/0x14) en init; considerar INT/RST reales. (§6.2)
30. **Desacoplar el botón virtual del throttle de repintado** del HUD y reflejar el long-press de RESET de home en la UI. (§6.4)
31. **`blinkLeds` no bloqueante** con `millis()` en vez de `delay(250)` en el lazo de control (`tracker/main.c:685-695`). (§5.13)
32. **Documentar el modelo de tareas/concurrencia** (loop cooperativo, sin ISR en el core; tareas FreeRTOS de app; rings UDP/TCP; contexto de tareas Wi-Fi). (§6.4)
33. **Reducir delays de arranque**: ~0,5 s en total (panel, GT911, `u360gts_init.c:92`, `main.cpp:25`) + 400 ms de `displayInit` + ~1,35 s de detección hmc5883l; y eliminar `delay()` del runtime de brújula/I2C/batería en favor de reintentos no bloqueantes. (§6.4, §5.14)
34. **Valorar filtrado condicional de los parsers RX** (~4.900 líneas de `tracker/` se pagan en flash hoy al 89,4 % de uso, pero solo se usa un protocolo en runtime). (§6.4)

---

## Apéndice A — Símbolos duplicados ("multiple common" del linker)

351 avisos en total; 53 símbolos únicos. Attribution verificada:

| Símbolo(s) | Avisos | Origen verificado |
|---|---:|---|
| `OFFSET`, `OFFSET_TRIM`, `pwmPan0`, `pwmPanPin`, `pwmPanCalibrationPulse`, `DECLINATION` | 32 c/u (192) | Definiciones tentativas en `config/config.h:45-51` (§5.1a) |
| `inputSource_e` | 19 | Enum colgante en `flight/mixer.h:98-115` — declara una variable (§5.2) |
| `targetCurrent`, `targetLast`, `targetEstimated` | 8 c/u (24) | Definiciones en cabecera sin guarda: `tracker/gps_estimation.h:58-60` (§5.1c), 8 TUs |
| `sats`, `fix`, `NS`, `EW`, `lat_bp`, `lon_bp`, `lat_ap`, `lon_ap` | 1 c/u (10) | Parsers de protocolo RX: `tracker/frskyd.c:69-77` y `tracker/frskyx.c:84-94` (§6.3); `sats` con strong `=0` en `tracker/rvosd.c:90` |
| `alt` | 1 | Tentativas en 4 parsers: `tracker/mfd.c:28`, `frskyd.c:68`, `frskyx.c:83`, `rvosd.c:75` (§6.3) |
| ~40 variables `_course`, `_altitude`, `_latitude`, `_longitude`, `_date`, `_time`, `_fixtype`, `_numsats`, `_hdop`, `_parity`, `_term`, `_good_sentences`, `_sentence_type`, `_is_checksum_term`, `_passed_checksum`, `_failed_checksum`, `_new_*`, `_last_*`, `_gps_data_good`, `_term_offset`, `_term_number`, `_fix_type`, `_time_fix`, `_position_fix` | 3 c/u (~135) | **36 definiciones tentativas en `tracker/TinyGPS.h:45-78`** (sin guarda), incluidas por 4 TUs (§5.1b) |
| `azimuth`, `distance` | (fusionadas sin aviso extra) | Alias RX↔TX: tentativa `tracker/mfd.c:30` / `tracker/main.c:222` + strong `telemetry/mfd.c:100,98` — **lazo auto-referencial activo** (§5.11) |

Además, aviso "definition of `sats`" (definición fuerte, no solo common) entre `tracker/rvosd.c.o` y `tracker/telemetry.c.o` — §6.3. Y las 3 variables BSS de `io/gps.c:789-819` (`ubx_protocol_bytes`, `ubs_nav_fix_type`, `ubx_nav_status_bits`) no generan avisos por estar en un único TU, pero son la misma mala práctica (§5.2).

## Apéndice B — Warnings del build (log del 16/12/2026)

Total: **521 warnings**. Desglose:

| Clase | Cantidad | Nota |
|---|---:|---|
| "multiple common of X" | 351 | §5.1, §5.2, Apéndice A |
| Opción `-Wno-*` inválida para C++ | 107 | Ruido de flags (§4.3) |
| "taking address of packed member" | 30 | Headers MAVLink generados (`mavlink_msg_set_attitude_target.h`, `mavlink_msg_distance_sensor.h`, `mavlink_msg_battery_status.h`, `mavlink_msg_landing_target.h`, `mavlink_msg_home_position.h`, …) |
| Declaraciones implícitas de built-ins (sin/cos/sqrt/atan2/asin/fmod/pow/round/atan) | ~15 | `TinyGPS.c`, `gps_estimation.c`, `pitlab.c`, `tracker/main.c` — falta `<math.h>` (§5.5) |
| Conflicts/de uso antes de definición | 4 | `displayCliMode`, `updateEPSParams`, `gps_encodeTargetData` (§5.5) |
| "useless storage class specifier in empty declaration" | 2 | `tracker/main.c:210,280` (typedef anónimos, §5.2) |
| `-Wvolatile` (++) | 1 | `wifi_manager.cpp:56` (§6.4) |
| "definition of `sats`" | 1 | `tracker/rvosd.c.o` vs `tracker/telemetry.c.o` (§6.3) |

---

*Documento generado como parte de la auditoría solicitada. No se ha modificado ningún fichero de código; la única excepción previa es el reordenamiento de inicializadores designados en `src/lcd/st7701_lcd.cpp` necesario para compilar con ESP-IDF 5.5 (cambio pendiente de commit, realizado antes de esta auditoría).*