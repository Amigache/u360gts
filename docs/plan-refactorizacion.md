# Plan de refactorización — u360gts ESP32-P4 (Guition JC4880P443)

| | |
|---|---|
| **Fecha** | 17 de diciembre de 2026 |
| **Origen** | `docs/auditoría.md` (recomendaciones P0–P3, §7) |
| **Modo de ejecución** | **Una fase por sesión de agente**, en orden. El agente de cada fase lee: (1) este documento, (2) la sección de la auditoría referida. No toca nada fuera del alcance de su fase. |
| **Estado** | PENDIENTE DE EJECUCIÓN — el usuario avisa cuándo arrancar cada fase. |

---

## 1. Reglas generales para el agente de cada fase

1. **Una fase = una sesión = un objetivo.** No mezclar cambios de otras fases, aunque aparezcan de pasada. Si aparece un problema fuera de alcance: anótalo en el log (§4) y sigue.
2. **Disciplina git obligatoria:**
   - Al empezar la fase: verificar `git status` limpio (o solo con lo documentado por la fase anterior) y crear tag `fase-N-inicio` sobre el commit actual.
   - Al terminar: un commit por fase (o por sub-paso si la fase lo indica) con mensaje `refactor(fase-N): <resumen>`. Tag `fase-N-fin` si los tests pasan.
   - Si algo falla de forma irrecoverable: `git reset --hard fase-N-inicio` y reportar. **Nunca dejar el repo roto.**
3. **Ciclo de verificación por fase** (el protocolo de testing de §3 se aplica en cada fase): compilar → comparar warnings con el baseline → enlazar → flashear → comprobar arranque → chequeo funcional según fase. Si un test falla: arreglar o revertir; no continuar con la fase siguiente.
4. **Registro de resultados:** añadir al final de `docs/refactor-log.md` una entrada con: fase, fecha, cambios realizados, warnings antes/después, resultados de tests, hash de commits, incidencias. Si el fichero no existe (fase 0), crearlo.
5. **Prohibido** silenciar warnings nuevos añadiendo `-Wno-*` nuevos, comentar código en vez de borrarlo, o "arreglar" tipos con casts que ocultan el problema. Las correcciones deben ser reales.
6. **Hardware:** la placa está en COM49. Los tests funcionales que requieran periféricos externos (GPS, receptor de telemetría, batería) solo son posibles si están conectados; si no lo están, el agente lo documenta como "test no ejecutable (sin hardware)" y continúa con los demás.

---

## 2. Mapa de fases y dependencias

```
Fase 0  Baseline y seguridad git
   │
Fase 1  Globales fuera de cabeceras (extern)      ← mantiene -fcommon todavía
Fase 2  Enums colgantes y typedef anónimos
Fase 3  Bugs funcionales TinyGPS + includes + prototipos
Fase 4  Separación estado RX/TX + variables parsers  ──► aquí se RETIRA -fcommon
Fase 5  Símbolos huérfanos (PPM, mw.h, acceleration)
Fase 6  Robustez runtime I: failureMode, Serial0, blinkLeds, delay batería
Fase 7  Robustez runtime II: pines LCD, I2C 400 kHz
Fase 8  Decisiones usuario: MSP-RX y monitorización de batería
Fase 9  Código muerto del núcleo (tracker/, flight/, common/)
Fase 10 Código muerto de I/O/sensores/RX
Fase 11 Higiene de build: retirar los 9 flags -Wno-*   ← tras 9-10 (menos superficie)
Fase 12 MAVLink vendorizado + excluir LCD RGB
Fase 13 Micro-fixes + higiene del repo + documentación
Fase 14 Refactorización estructural (pines, glue, constantes, helpers)
Fase 15 Robustez P3 (GT911, botón virtual, delays de arranque)
```

**Dependencias duras:**
- La fase 4 es la única que puede retirar `-fcommon`, y solo después de las fases 1, 2 y su propio trabajo (si se retira antes, el enlace falla con "multiple definition").
- Las fases 9 y 10 (código muerto) van antes de la 11 (retirar `-Wno-*`) para reducir la superficie de warnings que habrá que corregir.
- La fase 8 debe resolverse antes de la 10 (el código muerto de `serial_msp.c` depende de la decisión MSP-RX).
- Las fases 12-15 son independientes entre sí salvo orden práctico.

**Cobertura:** las 34 recomendaciones de la auditoría (§7) se mapean así: P0-1→F1, P0-2→F2, P0-3→F3, P0-4→F4, P0-5→F5, P0-6→F8, P0-7→F8, P0-8→F6, P0-9→F6, P0-10→F7, P0-11→F7, P1-12→F11, P1-13→F3, P1-14→F12, P1-15→F12, P2-16→F14, P2-17→F14, P2-18→F14, P2-19→F14, P2-20→F4, P2-21→F14, P2-22→F6, P2-23→F9, P2-24→F10, P2-25→F13, P2-26→F13, P2-27→F13, P2-28→F9/F10/F13, P3-29→F15, P3-30→F15, P3-31→F6, P3-32→F13, P3-33→F15, P3-34→F15.

---

## 3. Protocolo de testing

### 3.1 Niveles de test

| Nivel | Qué verifica | Cuándo |
|---|---|---|
| **T1 — Estático** | greps/`nm` que demuestran que el cambio hizo efecto (símbolos eliminados/renombrados, definiciones únicas) | Cada fase |
| **T2 — Compilación** | `pio run` → SUCCESS | Cada fase |
| **T3 — Warnings** | Contar warnings y compararlos con el baseline oficial (**609**, clean-build; desglose en `docs/refactor-log.md`). Deben **bajar o mantenerse**, nunca subir. Contabilizar por clase ("multiple common", "implicit declaration", etc.) | Cada fase |
| **T4 — Binario** | RAM/flash % y tamaño de `firmware.bin` (registrados en el log; la flash no debe crecer sin causa) | Cada fase |
| **T5 — Flasqueo + arranque** | Upload a COM49 y log de arranque esperado (§3.3) | Cada fase |
| **T6 — Funcional** | Chequeos específicos de la fase (§3.4): HUD, táctil, servos, brújula, Wi-Fi, CLI, telemetría | Las que apliquen |

### 3.2 Comandos (PowerShell, desde la raíz del proyecto)

```powershell
# Compilar y capturar log.
# IMPORTANTE para T3: medir SIEMPRE con build limpio (borrar .pio/build antes),
# si no el log solo contiene los warnings de los ficheros recompilados y la
# comparación con el baseline (609) no es válida. Un clean-build cuesta ~55 s.
Remove-Item -Recurse -Force .pio\build -ErrorAction SilentlyContinue
pio run 2>&1 | Tee-Object -FilePath "$env:TEMP\u360gts_build.log"

# Contar warnings totales y por clase
$log = "$env:TEMP\u360gts_build.log"
(Select-String -Path $log -Pattern 'warning:').Count
(Select-String -Path $log -Pattern 'multiple common').Count
(Select-String -Path $log -Pattern 'implicit declaration').Count

# Flashear (OBLIGATORIO PYTHONIOENCODING=utf-8, si no el hilo de eco de PlatformIO
# revienta con UnicodeEncodeError en consola cp1252)
$env:PYTHONIOENCODING = "utf-8"
pio run -t upload --upload-port COM49

# Verificar símbolos en el binario (ejemplos)
$nm = "$env:USERPROFILE\.platformio\packages\toolchain-riscv32-esp\bin\riscv32-esp-elf-nm.exe"
& $nm .pio\build\esp32-p4\firmware.elf | Select-String "isPPMDataBeingReceived|mwDisarm"

# Lee el puerto serie (arranque / CLI)
$p = New-Object System.IO.Ports.SerialPort COM49,115200,None,8,One
$p.Open(); Start-Sleep -Milliseconds 4000; $p.ReadExisting(); $p.Close()
```

### 3.3 Log de arranque esperado (T5)

Tras el flasqueo y hard reset, COM49 @115200 debe imprimir (en ~2-5 s):

```
[u360gts-p4] Booting... reset_reason=<N>
[audio] ES8311 + NS4150 ready
[u360gts-p4] Initializing u360gts core...
[wifi] AP u360gts-P4 UP (192.168.50.1)
[u360gts-p4] Ready!
```

Cualquier `Guru Meditation Error`, bucle de reinicios o línea ausente = **fase fallida** → diagnosticar o revertir.

### 3.4 Chequeos funcionales (T6) según disponibilidad de hardware

| Chequeo | Hardware necesario | Método |
|---|---|---|
| HUD/pantalla | Ninguno (pantalla soldada) | Conectar a la AP `u360gts-P4` o mirar la pantalla: debe mostrar la página HUD sin artefactos |
| Wi-Fi AP | Ninguno | SSID `u360gts-P4` visible, IP 192.168.50.1 |
| CLI | Ninguno | CLI por USB (`pio device monitor -p COM49 -b 115200`) o TCP puerto 23: comandos `get`/`help` responden |
| Servos | Ninguno (servos conectados a PAN/TILT) | Movimiento al calibrar/encender; sin jitter anómalo |
| Brújula RM3100 | Ninguno | Rumbo coherente en HUD/CLI; cambiar la orientación cambia el rumbo |
| GPS | Módulo GPS en UART2 (GPIO 49/50) | Datos NMEA decodificados (satélites/posición en HUD o CLI) |
| Telemetría RX (MFD/FrSky) | Transmisor/emisor de telemetría conectados | Protocolo detectado y datos de objetivo recibidos |
| Batería | Divisor de tensión cableado (¿existe en la placa?) | `vbat` distinto de 0 (ver decisión D1) |

---

## 4. Decisiones previas requeridas (input del usuario)

Estas decisiones deben tomarse **antes de la fase 8** (las demás fases no las necesitan):

- **D1 — Monitorización de batería.** Hoy `vbat` es siempre 0 (stub ADC; `adcInit` nunca se ejecuta) y hay un `delay(40)` en el lazo de control (auditoría §5.14). Opciones:
  - **(a) Quitar el monitoreo** (recomendado por defecto): eliminar las llamadas del lazo de control y dejar el módulo bajo `#ifdef BATTERY_MONITOR`. El ESP32-P4 sí tiene ADC interno, pero la placa JC4880P443 no documenta divisor de batería cableado; implementarlo requeriría revisión de hardware.
  - (b) Implementar lectura real: requiere confirmar hardware (pin ADC de la placa) y añadir `USE_ADC` + driver.
- **D2 — Ruta MSP-RX.** Hoy deshabilitada por código comentado pese a `SERIAL_RX`/`TELEMETRY` activos (§5.15). Opciones:
  - **(a) Asumir MSP solo-TX** (recomendado por defecto): eliminar el código muerto de RX de `serial_msp.c`/`rx/msp.c` y documentarlo.
  - (b) Rehabilitar MSP-RX: descomentar, verificar con hardware de telemetría MSP y probar.
- **D3 — Protocolos RX serial (sbus/sumd/sumh/xbus/spektrum).** ~1.450 líneas muertas (fase 10). Opciones: **(a) eliminar** (recomendado; git conserva historia) o (b) mantener con build flag explícito.
- **D4 — Parsers RX del tracker (MFD/FrSky/RVOSD/LTM/Crossfire/PITLab).** ~4.900 líneas que ocupan flash (89,4 % usada) pero solo se usa un protocolo en runtime. Opciones: (a) mantener todos (soporte completo), (b) filtrado condicional por build para ahorrar flash. Por defecto: **(a) mantener** salvo que la flash se quede corta.

---

## 5. Fases

> Formato de cada fase: **Objetivo** → **Alcance (ficheros)** → **Pasos** → **Tests** → **Criterios de aceptación** → **Riesgos/rollback**. Las referencias § son a `docs/auditoría.md`.

---

### Fase 0 — Baseline y seguridad git

**Objetivo:** dejar el repo en un estado known-good, registrar métricas baseline y crear la rama de trabajo. Sin cambios de código.

**Alcance:** git, `docs/refactor/` (baseline), `docs/refactor-log.md`.

**Pasos:**
1. `git status`: debe mostrar `M src/lcd/st7701_lcd.cpp`, `?? docs/auditoría.md`, `?? docs/plan-refactorizacion.md`, `?? src/idf_component.yml`.
2. Commit del fix pendiente: `git add src/lcd/st7701_lcd.cpp` → `fix(lcd): reorder designated initializers for ESP-IDF 5.5` (es necesario para compilar; ya verificado).
3. Decisión rápida sobre `src/idf_component.yml` (solo declara `idf: '>=5.1'`): por defecto **hacer commit** (es un manifest estándar).
4. Commit de la documentación: `docs: add code audit and refactoring plan`.
5. `git checkout -b refactor/plan-auditoria`.
6. Baseline de build: `pio run` limpio (borrar `.pio/build` para garantía absoluta de recompilación completa), capturar log en `docs/refactor/baseline-build.log`. Contar warnings totales y por clase. **(Ejecutado: 609 totales; 354 "multiple common" — desglose oficial en `docs/refactor-log.md`.)**
7. Baseline de binario: RAM %, flash %, tamaño de `firmware.bin`.
8. Flasqueo + arranque: capturar el log serie en `docs/refactor/baseline-boot.log` y verificar las líneas de §3.3.
9. Crear `docs/refactor-log.md` con la tabla baseline y la entrada "Fase 0 completada".

**Tests:** T2, T3 (registro baseline), T4, T5.

**Aceptación:** rama creada; baseline en `docs/refactor/`; log de arranque coincide con §3.3; commit docs hecho.

**Riesgos:** ninguno (sin cambios de código). El flasqueo inicial es opcional si el usuario prefiere no tocar la placa todavía.

---

### Fase 1 — Globales fuera de cabeceras (extern) — auditoría §5.1, P0-1

**Objetivo:** eliminar las definiciones tentativas de las tres cabeceras problemáticas; dejar solo `extern`. **Todavía no se toca `-fcommon`** (se retira en fase 4).

**Alcance:** `src/u360gts/config/config.h`, `config/config.c`, `tracker/TinyGPS.h`, `tracker/TinyGPS.c`, `tracker/gps_estimation.h`, `tracker/gps_estimation.c`.

**Pasos:**
1. `config/config.h:45-51`: convertir las 6 definiciones (`pwmPanPin`, `pwmPan0`, `pwmPanCalibrationPulse`, `OFFSET`, `OFFSET_TRIM`, `DECLINATION`) en declaraciones `extern`. Añadir las definiciones reales en `config/config.c` (grupo junto a otras globales del fichero).
2. `tracker/TinyGPS.h`: añadir guarda de inclusión (`#ifndef TRACKER_TINYGPS_H` / `#define` / `#endif`). Convertir las 36 definiciones tentativas (líneas ~45-78: pares `_new_*`/`_last_*`, `_parity`, `_term[15]`, `_sentence_type`, `_term_number`, `_term_offset`, `_gps_data_good`, `_fix_type`, `_encoded_characters`, `_good_sentences`, `_failed_checksum`, `_passed_checksum`) en `extern`. Definirlas en `tracker/TinyGPS.c`. **Nota:** `static const float GPS_INVALID_F_*` (línea 45) NO se extern-a: moverlas a `TinyGPS.c` como `static const` con los valores CORRECTOS que se restaurarán en fase 3 (aquí solo se mueve, se deja el valor comentado tal cual está; fase 3 corrige el valor).
3. `tracker/gps_estimation.h`: añadir guarda de inclusión; convertir `targetLast/targetCurrent/targetEstimated` (líneas 58-60) en `extern`; definir en `tracker/gps_estimation.c`.
4. Limpiar re-declaraciones `extern` redundantes que ahora son duplicados inocuos: `src/hud_bridge.c:35-36` y `tracker/main.c:290-292` (pueden desaparecer porque la cabecera ya las declara).
5. Compilar y comprobar.

**Tests:** T1 (grep: las cabeceras no contienen definiciones sin `extern`; `nm` de los .o: los símbolos siguen siendo COMMON —esperable aún con -fcommon— pero ahora con UNA única definición real por variable), T2, T3 (esperado: los avisos "multiple common" de `OFFSET`/`pwmPan*`/`DECLINATION`/`target*`/`_course`/`_latitude`/... deben desaparecer o reducirse drásticamente; Quedan los de `inputSource_e` y parsers para fases 2/4), T4, T5.

**Aceptación:** build SUCCESS; avisos "multiple common" de las 45 variables de las tres cabeceras = 0; upload + arranque OK; HUD/CLI funcionan.

**Riesgos/rollback:** medio. Si aparecen errores "multiple definition" (algunas de estas variables podrían estar definidas también en algún `.c`), el enlazador los lista: cada caso se resuelve quitando la definición duplicada del `.c` y dejando la de la cabecera-`extern`+`.c` única. Si algo no es resolvable en la sesión: `git reset --hard` al tag de inicio.

---

### Fase 2 — Enums colgantes y typedef anónimos — auditoría §5.2, P0-2

**Objetivo:** que los enums declaren tipos (no variables) y los typedef anónimos tengan nombre.

**Alcance:** `src/u360gts/flight/mixer.h`, `io/gps.c`, `tracker/main.c`.

**Pasos:**
1. `flight/mixer.h:98-115`: cambiar `enum { ... } inputSource_e;` por `typedef enum { ... } inputSource_e;`. **Verificación previa (T1):** grep de `inputSource_e` como tipo en todo `src/` — no debe usarse como tipo en ningún sitio (verificado en la auditoría); si algo lo usara, el typedef lo habilita correctamente igualmente.
2. `io/gps.c:789-806`: `enum { ... } ubx_protocol_bytes;` → `typedef enum { ... } ubx_protocol_bytes_t;` (y actualizar usos del nombre si los hubiera — grep; los enumeradores `PREAMBLE1` etc. no cambian).
3. `io/gps.c:808-815`: ídem con `ubs_nav_fix_type` → `ubx_nav_fix_type_t` (**corrige el typo `ubs`**). Grep de usos antes de renombrar.
4. `io/gps.c:817-819`: ídem `ubx_nav_status_bits` → `ubx_nav_status_bits_t`.
5. `tracker/main.c:203-210`: `typedef enum { ... };` → `typedef enum { ... } pwmPanState_t;` (los enumeradores se siguen usando en `:211`).
6. `tracker/main.c:275-280`: ídem → `trimState_t` (usados en `:282`).
7. Compilar.

**Tests:** T1 (grep: `nm firmware.elf` ya NO debe tener símbolos COMMON/BSS `inputSource_e`, `ubx_protocol_bytes`, `ubs_nav_fix_type`, `ubx_nav_status_bits`), T2, T3 (esperado: −19 avisos "multiple common of inputSource_e"), T4, T5.

**Aceptación:** build SUCCESS; los 4 símbolos variable desaparecen del ELF; 0 avisos "multiple common of `inputSource_e`"; upload + arranque OK.

**Riesgos/rollback:** bajo. Renombrar el typo `ubs_` solo afecta a este fichero (uso interno). Si algún fichero usara `ubs_nav_fix_type` como variable (no debería), el build lo detecta al instante.

---

### Fase 3 — Bugs funcionales TinyGPS + includes + prototipos — auditoría §5.5, §5.10, P0-3, P1-13

**Objetivo:** corregir los 4 bugs del parser GPS y las declaraciones implícitas con conflicto de tipos.

**Alcance:** `tracker/TinyGPS.h`, `tracker/TinyGPS.c`, `tracker/gps_estimation.c`, `tracker/pitlab.c`, `tracker/main.c`, `telemetry/mfd.c`, `io/serial_cli.c`, `tracker/telemetry.h`.

**Pasos:**
1. **Valores centinela:** en `TinyGPS.c` (tras la fase 1, las `GPS_INVALID_F_*` viven ahí como `static const`): restaurar `GPS_INVALID_F_ANGLE = 1000.0`, `GPS_INVALID_F_ALTITUDE = 1000000.0`, `GPS_INVALID_F_SPEED = -1.0` (los originales comentados en `TinyGPS.h:45`).
2. **`f_hdop()` sin return** (`TinyGPS.c:448-451`): añadir el `return` que falta a la expresión del ternario.
3. **`lat`→`lon`** (`TinyGPS.c:390`): `*longitude = lat == GPS_INVALID_ANGLE ? ...` → comprobar `lon` (`*longitude = lon == GPS_INVALID_ANGLE ? ...`, según el código real de la función — leer el contexto completo antes de tocar).
4. **`<math.h>`**: añadir `#include <math.h>` en `TinyGPS.c`, `gps_estimation.c`, `pitlab.c`, `tracker/main.c` (usa `atan` en `:552`).
5. **`<stdio.h>`**: añadir en `telemetry/mfd.c` (usa `sprintf` en `:144`).
6. **Prototipos antes de uso:**
   - `displayCliMode`: declarar en `io/serial_cli.c` antes de la línea 1850 (o en una cabecera propia si existe).
   - `updateEPSParams`: declarar antes de `tracker/main.c:379` (como hace `setEpsMode` en `:148`).
   - `gps_encodeTargetData`: declarar en `tracker/telemetry.h` (se usa en `tracker/telemetry.c:98` y `tracker/protocol_detection.c:102`, definida en `telemetry.c:119` como `void(uint8_t)`).
7. Compilar y verificar que NINGUNO de estos warnings sigue presente: "implicit declaration" (sin/cos/sqrt/atan2/atan/asin/fmod/pow/round/sprintf), "conflicting types for 'displayCliMode'", "conflicting types for 'updateEPSParams'", "conflicting types for 'gps_encodeTargetData'".

**Tests:** T1 (grep de los include nuevos; `nm`), T2, T3 (esperado: −~20 warnings de implicit declaration/conflicting types), T4, T5. **T6 funcional (si hay GPS en UART2 49/50):** verificar que la decodificación NMEA produce valores plausibles (posición/satélites) vía CLI o HUD; `f_hdop` devuelve un valor coherente (no basura). Sin hardware GPS: documentar como no ejecutable.

**Aceptación:** build SUCCESS; 0 warnings de implicit declaration/conflicting types en el log; upload + arranque OK; (si hay GPS) datos NMEA plausibles.

**Riesgos/rollback:** medio — los centinelas cambian comportamiento (es el objetivo: dejar de tratar 0.0 como inválido). Si un test funcional muestra regresión en telemetría de objetivo, revisar la lógica de `== GPS_INVALID_F_*` en `tracker/telemetry.c:140-146`.

---

### Fase 4 — Separación estado RX/TX + variables de parsers + retirar `-fcommon` — auditoría §5.11, §6.3, P0-4, P2-20

**Objetivo:** que ningún estado compartido dependa de la fusión common; retirar `-fcommon` del build.

**Alcance:** `tracker/mfd.c`, `telemetry/mfd.c`, `tracker/main.c`, `tracker/frskyd.c`, `tracker/frskyx.c`, `tracker/rvosd.c`, `tracker/telemetry.c`, `platformio.ini`.

**Pasos:**
1. **`azimuth`/`distance` RX↔TX:** separar en nombres distintos. Propuesta: en `tracker/mfd.c` renombrar a `mfd_rx_azimuth` (y su uso en `tracker/main.c:952,1238` vía `getAzimuth()`); en `telemetry/mfd.c` dejar `azimuth` como `mfd_tx_azimuth` (o `static` si solo se usa en ese fichero — verificar con grep). Idem `distance` (`tracker/main.c:222` tentativa vs `telemetry/mfd.c:98,269`). **El TX ya no debe escribir el estado del RX ni viceversa.**
2. **Variables de parsers de protocolo:** cada variable de parseo pasa a `static` en su `.c` (cada parser tiene la suya propia; solo hay un protocolo activo a la vez, pero ya no hay fusión implícita):
   - `alt`: `tracker/mfd.c:28`, `frskyd.c:68`, `frskyx.c:83`, `rvosd.c:75` → `static` en cada fichero (o prefijo `frskyd_alt` si hay usos cruzados — grep antes).
   - `sats`: `frskyd.c:71`, `frskyx.c:84` → `static`; `rvosd.c:90` (`= 0` strong) → `static`. **Ojo:** el aviso "definition of `sats`" entre `rvosd.c.o` y `telemetry.c.o` sugiere que `tracker/telemetry.c` también define `sats` — verificar y aplicar el mismo criterio.
   - `fix`, `NS`, `EW`, `lat_bp`, `lon_bp`, `lat_ap`, `lon_ap`: `frskyd.c:72,69-70,74-77` y `frskyx.c:85,87-88,91-94` → `static` por fichero (prefijo si hay usos cruzados).
   - `tracker/telemetry.c:61` `uint8_t a;` y `:63-67` (`LOCAL_GPS`, `chars`, `sentences`): renombrar con significado (`rxByteAccum` etc.) o hacer `static`; resolver el sombreado con los locales de `encodeTargetData()` (`:87-88`).
   - `telemetry_fixes`/`telemetry_millis`: `tracker/main.c:323-324` son tentativas y `tracker/telemetry.c:53,55` strong (`= 0`). Dejar la definición strong en `telemetry.c` y en `main.c` declarar `extern` (como ya hace `telemetry_frequency` en `:322`).
3. **Retirar `-fcommon`** de `platformio.ini:22`.
4. Compilar. **Si aparecen errores "multiple definition of X":** hay otra definición tentativa duplicada que no mapamos; resolverla con el mismo criterio (extern/static/prefijo) hasta que enlance.

**Tests:** T1 (`nm firmware.elf`: un único símbolo por variable; grep de que `telemetry/mfd.c` ya no escribe `mfd_rx_*`), T2, T3 (esperado: **0 avisos "multiple common"** en todo el log), T4, T5. **T6:** si hay hardware de telemetría RX (MFD/FrSky): verificar que la detección de protocolo y los datos de objetivo siguen funcionando (antes, con MFD-TX activo, el lazo auto-referencial corrompía el rumbo).

**Aceptación:** build SUCCESS **sin `-fcommon`**; 0 avisos "multiple common"; upload + arranque OK; (si hay hardware RX) telemetría de objetivo estable.

**Riesgos/rollback:** ALTO — es la fase más sensible del plan (toca estado compartido del lazo de control). Estrategia: sub-commits por grupo (1: azimuth/distance; 2: parsers frskyd/frskyx; 3: rvosd/mfd/telemetry.c; 4: retirar -fcommon). Si la fase 4.4 (retirar -fcommon) destapa múltiples definiciones en cascada y no se resuelven en la sesión, dejar `-fcommon` puesto, documentar los símbolos pendientes en el log y cerrar la fase con el punto 1-3 hecho (la retirada de -fcommon pasa a la fase siguiente como sub-paso). **Nunca dejar el repo sin compilar.**

---

### Fase 5 — Símbolos huérfanos — auditoría §5.3, §5.12, P0-5

**Objetivo:** que no quede ninguna llamada a función/variable inexistente, aunque hoy la proteja `--gc-sections`.

**Alcance:** `rx/rx.c`, `drivers/pwm_rx.h`, `src/drivers_esp32p4/pwm_esp32p4.c`, `io/rc_controls.c`, `flight/failsafe.c`, `mw.h`, `sensors/acceleration.c`, `flight/imu.h`, `tracker/math.h`.

**Pasos:**
1. **PPM:** `rx/rx.c:348,352` llaman `isPPMDataBeingReceived()`/`resetPPMDataReceivedState()` (declaradas en `pwm_rx.h:35-36`, sin definición). Por defecto: **añadir stubs reales** en `src/drivers_esp32p4/pwm_esp32p4.c` (`isPPMDataBeingReceived` → `false`; `resetPPMDataReceivedState` → vacío con comentario) para que el enlace funcione si alguien reactiva `updateRx`. Alternativa (si se prefiere limpiar): borrar el bloque de `rx.c` — pero se conserva código upstream; los stubs son la opción recomendada.
2. **`mw.h:22-26`** (`mwDisarm`, `mwArm`, `applyAndSaveAccelerometerTrimsDelta`, `handleInflightCalibrationStickPosition`): llamadas en `io/rc_controls.c:155-296` (dentro de `processRcStickPositions`, cadena muerta) y `flight/failsafe.c:249`. Por defecto: **definiciones no-op** en un fichero nuevo `src/u360gts/io/mw_stubs.c` con comentario explicativo (Cleanflight wiring no aplicable a un antenna tracker; se mantienen por compatibilidad de enlazado). Las fases 9/10 podrán eliminar las cadenas muertas que las llaman.
3. **`sensors/acceleration.c:45-49`**: externos `InflightcalibratingA`, `AccInflightCalibration*` sin definición en todo el árbol. Definirlos en `sensors/acceleration.c` (mismos tipos que declaran los extern) o en `mw_stubs.c` si son de otra familia. Verificar tipos exactos leyendo el contexto.
4. **`flight/imu.h:63`** `imuUpdate`: declarar sin definir y sin llamar → **borrar la declaración**.
5. **`tracker/math.h:9-10`** `calcTargetDistanceAndHeading`, `setHome`: verificar con grep que nadie las llama; si se confirma, **borrar las declaraciones**.
6. Compilar y verificar con `nm` que los símbolos existen (stubs) o ya no se referencian.

**Tests:** T1 (`nm firmware.elf | Select-String "isPPMDataBeingReceived|mwDisarm|mwArm|InflightcalibratingA"` → los stubs aparecen como `T`; o desaparecen las referencias), T2, T3, T4, T5.

**Aceptación:** build SUCCESS; ningún undefined symbol; upload + arranque OK.

**Riesgos/rollback:** bajo. Los stubs no-op no cambian comportamiento runtime (las cadenas que los llaman están muertas).

---

### Fase 6 — Robustez runtime I — auditoría §5.7, §5.8, §5.13, §5.14 (delay), P0-8, P0-9, P3-31

**Objetivo:** eliminar los modos de fallo que congelan o bloquean el lazo de control.

**Alcance:** `src/drivers_esp32p4/system_esp32p4.c`, `src/main.cpp`, `tracker/main.c`, `sensors/battery.c`, `config/config.c`.

**Pasos (sub-commits por sub-paso, compilar+flashear tras cada uno):**
1. **`failureMode`** (`system_esp32p4.c:21-27`): sustituir el `while(1) vTaskDelay(200)` por: `ESP_LOGE`/`printf` del motivo + `esp_restart()`. Opcional (recomendado): contador de reinicios en NVS (namespace propio, p.ej. `u360gts.reboots`); si supera 3 en <60 s, en vez de reiniciar en bucle, quedarse en un loop de error con beeper/LED (pero **no** `while(1)` silencioso: con feedback). Revisar los 3 llamadores (`config.c:1066,1124,1158`) para asegurar que el motivo se loguea.
2. **`Serial0.setTxTimeoutMs(0)`**: añadir en `main.cpp` junto a `Serial.setTxTimeoutMs(0)` (línea ~23-24), para que `esp32_usb_write` no bloquee si el host UART0 no drena.
3. **`blinkLeds` no bloqueante** (`tracker/main.c:685-695`): convertir el `delay(250)` en máquina de estados con `millis()` (toggle cada 250 ms sin bloquear). **Leer los llamadores antes**: si alguien depende de que blinkLeds termine (uso síncrono), adaptar el llamador. Si la conversión resulta intrusiva, dejarla como sub-paso opcional documentado.
4. **`delay(40)` de batería** (`sensors/battery.c:94`): throttle a lectura cada ~1000 ms con `millis()` en vez de `delay(40)` en cada iteración del lazo. (La decisión final del módulo es fase 8/D1; aquí solo se quita el bloqueo.)
5. **Watchdog (OPCIONAL, por defecto DIFERIDO):** configurar task WDT (`esp_task_wdt_init` + suscripción a la task del loop, timeout ~8 s) solo si tras los puntos 1-4 el lazo ya no tiene bloqueos conocidos. Riesgo: boot-loop si algún init largo (detección brújula ~1,35 s + display 400 ms + LCD) excede el timeout — habilitarlo SOLO al final del `setup()` de Arduino y probar con calma. Si hay cualquier doubt, dejar para fase 15.

**Tests:** T2+T5 tras cada sub-paso. **T6:** CLI responde por USB (comando `help`); el HUD sigue refrescando; servos sin cambios de comportamiento; tras el cambio de failureMode, provocar un error controlable si es posible (p.ej. comando CLI de escritura EEPROM inválida — solo si se puede reproducer sin riesgo) y verificar que reinicia con log en vez de colgarse.

**Aceptación:** build SUCCESS; arranque OK; CLI responsive; ningún `while(1)` silencioso en `failureMode`; `updateBattery` sin `delay`.

**Riesgos/rollback:** medio (tocar `tracker/main.c` y el arranque). Sub-commits independientes permiten revertir por partes. El punto 5 (WDT) es el más arriesgado: si produce boot-loops, revertir ese sub-paso y documentarlo.

---

### Fase 7 — Robustez runtime II: pines LCD + I2C — auditoría §5.6, §5.9, P0-10, P0-11

**Objetivo:** única fuente de verdad para los pines del LCD y frecuencia I2C correcta para la brújula.

**Alcance:** `include/pins_config.h`, `src/main.cpp`, `src/lcd/st7701_lcd.cpp`, `src/drivers_esp32p4/bus_i2c_esp32p4.c`.

**Pasos:**
1. **Verificar pines reales contra el croquis** `docs/wiring_jc4880p443.svg/.html` antes de tocar nada: reset del panel ST7701 (hoy hardcodeado `GPIO_NUM_5` en `st7701_lcd.cpp:114`) y backlight (hoy `GPIO_NUM_23` en `:31,33`).
2. `pins_config.h`: poner los valores reales (`LCD_RST 5`, `LCD_LED 23` — o los que indique el croquis) en lugar de `-1`.
3. `st7701_lcd.cpp`: el constructor debe **usar** `_lcd_rst` (parámetro) para el reset del panel en vez del literal; el backlight debe leer `LCD_LED` de `pins_config.h` en vez del literal `GPIO_NUM_23`. Eliminar los hardcoded.
4. `main.cpp`: la construcción `st7701_lcd lcd(LCD_RST)` ya pasa el pin correcto automáticamente al arreglar pins_config.h.
5. **I2C brújula a 400 kHz:** `bus_i2c_esp32p4.c:13` — usar `I2C_EXT_FREQ_HZ` (definido en `target.h:16` = 400000) como frecuencia del bus en vez de 50 kHz. El RM3100 soporta fast mode; verificar en el datasheet si se duda. Mantener `i2cSetOverclock` como conmutador runtime existente.
6. Compilar, flashear y probar brújula + LCD.

**Tests:** T2, T3, T4, T5. **T6:** pantalla enciende y muestra HUD (el reset del panel con el pin correcto es crítico — si la pantalla no inicializa, revertir el punto 3); rumbo de brújula coherente y estable (comparar orientación física vs rumbo en HUD); sin errores I2C en el log (`i2c error count` vía CLI si existe).

**Aceptación:** build SUCCESS; LCD inicializa (ruta MIPI); brújula funciona a 400 kHz sin errores; upload + arranque OK.

**Riesgos/rollback:** medio. Si el panel no arranca tras el cambio de reset pin, el croquis estaba mal interpretado → revertir y documentar los pines reales verificados. Si la brújula da errores a 400 kHz, volver a 50 kHz y documentar (la frecuencia la gobierna entonces `i2c_overclock`).

---

### Fase 8 — Decisiones MSP-RX y batería — auditoría §5.14, §5.15, P0-6, P0-7

**Objetivo:** aplicar las decisiones D1 y D2 (ver §4) y limpiar el código muerto resultante.

**Previa:** preguntar al usuario D1 y D2 si no están tomadas ya.

**Alcance:** `io/serial.c`, `io/serial_msp.c`, `rx/msp.c`, `rx/rx.c`, `sensors/battery.c`, `tracker/main.c`, `config/config.c`.

**Pasos (según decisión):**
- **D2(a) — MSP solo-TX (recomendada):**
  1. Eliminar de `io/serial_msp.c`: `mspInit`, ambas versiones de `mspProcess` (~región 1830-1890), `rxMsp*` y todo lo no enlazado (~1.400-1.500 líneas). Conservar `sendMspTelemetry` (TX vivo), `mspSetTelemetryPort`, `mspReleasePortIfAllocated`, `processOutCommand`.
  2. Eliminar `rx/msp.c` (73 líneas, símbolos `rxMsp*` ausentes del ELF) y sus referencias.
  3. En `io/serial.c:403,408`: eliminar las llamadas comentadas a `mspProcess` y el bloque muerto de `handleSerial` fuera de CLI (dejar `handleSerial` como es hoy effectively).
  4. Documentar en `docs/` o comentario de cabecera: "MSP es solo-TX en este firmware; la ruta RX fue eliminada en la refactorización (ver auditoría §5.15)".
- **D2(b) — Rehabilitar MSP-RX:** descomentar las llamadas, compilar, probar con hardware de telemetría MSP (puerto UART correspondiente). Si no hay hardware, dejar la ruta compilada pero sin probar y documentarlo.
- **D1(a) — Quitar monitoreo de batería (recomendada):**
  1. Envolver el cuerpo de `sensors/battery.c` (o las llamadas) en `#ifdef BATTERY_MONITOR` (no definido por defecto).
  2. En `tracker/main.c:508` (`updateBatteryStatus`) y `io/display.c` si muestra vbat: proteger con el mismo ifdef o dejar stubs que no bloqueen.
  3. Conservar `updateRSSI` (independiente de ADC stub — verificar: si también lee `adcGetChannel`, queda inerte igual; documentar).
- **D1(b) — Implementar ADC real:** requiere confirmar pin de la placa (revisar croquis/datasheet JC4880P443), definir `USE_ADC`, implementar driver ADC en `drivers_esp32p4/` (ADC interno P4 vía `adc-raw`/`adc-continuous` de IDF) y probar con medición conocida. **Solo si el hardware lo permite.**

**Tests:** T1 (grep: símbolos eliminados/ifdefados), T2, T3, T4, T5. **T6:** telemetría TX sigue funcionando (si hay hardware: enviar y verificar en el receptor); HUD sin crash por llamada a batería; CLI OK.

**Aceptación:** build SUCCESS; la decisión aplicada y documentada; upload + arranque OK; TX de telemetría intacto.

**Riesgos/rollback:** medio (borrado de ~1.500 líneas en `serial_msp.c`). Sub-commits por punto. Verificar con grep que ninguna función eliminada es llamada desde código vivo antes de borrarla (la auditoría ya verificó qué enlaza, pero el agente debe re-confirmar).

---

### Fase 9 — Código muerto del núcleo (tracker/, flight/, common/) — auditoría §6.1, P2-23

**Objetivo:** eliminar el código muerto verificado del núcleo parte 2.

**Alcance:** `tracker/` (ficheros vacíos y `hott.cpp`), `flight/gtune.c`, `flight/altitudehold.c`, `flight/mixer.c`, `flight/navigation.c`, `common/colorconversion.c`, `debug.h`/`debug.c`, `build_config.c/h`, `io/rc_controls.c`, `tracker/main.c`.

**Pasos (sub-commits por grupo, compilar tras cada uno):**
1. **Ficheros vacíos:** borrar `tracker/gps.c`, `tracker/compass.c`, `tracker/compass.h`, `tracker/frsky.h`, `tracker/servos.h`. **`tracker/config.h` (vacío):** borrarlo y cambiar los 10 `#include "config.h"` de ficheros tracker (`crossfire.c:23`, `frskyd.c:23`, `frskyx.c:23`, `hott.cpp:109`—se borra en el paso 2, `ltm.c:62`, `mavlink.c:11`, `mfd.c:23`, `pitlab.c:1`, `rvosd.c:65`, `telemetry.c:23`) y `defines.h:29` por `#include "config/config.h"` (seguro tras fase 1: solo extern). Si al compilar aparece algún conflicto (macros colisionantes), la alternativa es eliminar la línea de include en esos ficheros (hoy reciben un header vacío, no necesitan nada). El build decide.
2. **`tracker/hott.cpp`:** borrar (HOTT nunca definido; mina de redefiniciones de `encodeTargetData`/`getTarget*`). Verificar que nada lo referencia.
3. **`flight/gtune.c`:** borrar (GTUNE nunca definido) + referencias muertas en headers si las hay.
4. **`flight/altitudehold.c`:** el cuerpo está bajo `BARO||SONAR` (ninguno definido). Opciones: borrar el fichero o dejarlo con los globales mínimos que usen otros módulos (verificar con grep `altitudehold`/`altHold` antes). Por defecto: borrar si nada lo referencia vivo.
5. **Funciones muertas de flight:** `mixer.c: mixTable()` (:743), `writeServos()` (:563); `navigation.c: updateGpsStateForHomeAndHoldMode()` (:645), `updateGpsWaypointsAndMode()` (:660), `GPS_reset_nav()` (:369, solo llamada desde código muerto). **Verificar con grep/nm que nadie las llama antes de borrar** (la auditoría lo hizo; re-confirmar con `nm firmware.elf` + grep de llamadas). Conservar las vivas: `navigationInit`, `onGpsNewData`, `GPS_calculateDistanceAndDirectionToHome`, `GPS_set_next_wp` (llamada viva en `serial_msp.c:1595` — si la fase 8 eliminó código de serial_msp, re-verificar).
6. **`common/colorconversion.c`:** borrar (sin incluyentes).
7. **`debug.h:26-35` + `debug.c`:** borrar macros `TIME_SECTION_*` y `sectionTimes` (nunca usadas). **Conservar** `debug[0..3]` (se leen en `io/display.c:1049,1184`).
8. **`build_config.c/h`:** verificar si alguien incluye `build_config.h`; si no, borrar ambos (compilan a la nada). Si hay includees, dejarlo.
9. **`io/rc_controls.c:115-123` `calculateThrottleStatus`:** cuerpo comentado sin return; llamadas en `failsafe.c:188` y `sensors/battery.c:194` (caminos muertos). Borrar la función y las dos llamadas (verificar que son efectos muerto).
10. **Bloques de código comentado grandes** listados en auditoría §6.1 núcleo: `rx.c:337-362` (solo lo comentado puro; el handling de PPM vivo se tocó en fase 5), `TinyGPS.c:80-82`, `telemetry/mavlink.c:88-89,100,102,106-110,115,120`.

**Tests:** T1 (grep: símbolos/ficheros eliminados), T2 tras cada sub-commit, T3, T4 (la flash puede bajar), T5 al final.

**Aceptación:** build SUCCESS; ficheros/funciones muertos eliminados; upload + arranque OK; HUD/CLI/brújula/GPS funcionales.

**Riesgos/rollback:** medio (borrados masivos). Regla: **ningún fichero se borra sin grep previo de referencias vivas**; cada sub-commit es revertible de forma independiente.

---

### Fase 10 — Código muerto de I/O/sensores/RX — auditoría §6.1, P2-24

**Objetivo:** eliminar los ~4.600-5.100 líneas muertas de la parte 1 (según decisiones D3/D4).

**Alcance:** `blackbox/`, `io/ledstrip.c`, `io/serial_1wire.c`, `io/flashfs.c`, `sensors/sonar.c`, `sensors/barometer.c`, `rx/` (pipeline serial), `io/display.c`, `io/statusindicator.c`, `io/serial_cli.c`, `config/config.c`.

**Previa:** decisiones D3 (protocolos RX serial) y D4 (parsers del tracker — esta fase solo toca rx/, no los parsers de tracker/).

**Pasos (sub-commits por grupo, compilar tras cada uno):**
1. **`blackbox/`** (blackbox.c 1.431 + blackbox_io.c 701): verificar que ningún código vivo llama `blackboxInit`/`blackboxWrite*` fuera de guards `BLACKBOX` (grep + nm: hoy ningún símbolo blackbox en el ELF) → borrar ambos ficheros y sus includes/referencias condicionales.
2. **`io/ledstrip.c`** (1.055, LED_STRIP no definido): borrar + referencias (verificar `ledstrip` en config/display; la feature `FEATURE_LED_STRIP` de `config.c:604-607` se limpia en fase 13).
3. **`io/serial_1wire.c`** (257) y **`io/flashfs.c`** (568): borrar + referencias condicionales (`USE_SERIAL_1WIRE`, `USE_FLASHFS` no definidos; ojo con el bloque CLI de flashfs en `serial_cli.c:1567-1569` — ese bloque se borra aquí o en fase 13; mejor aquí, con el contexto).
4. **`sensors/sonar.c`** (146) y cuerpo de **`sensors/barometer.c`** (179): borrar o dejar bajo guards existentes; verificar referencias en `sensors.h`/`initialisation.c`/`navigation.c` (altitudehold ya se borró en fase 9; `BaroAlt` BSS remanente — limpiar si nada lo lee).
5. **Pipeline RX serial (D3=a eliminar):** borrar `rx/sbus.c`, `rx/sumd.c`, `rx/sumh.c`, `rx/xbus.c`, `rx/spektrum.c` y en `rx/rx.c` las funciones muertas (`serialRxInit`, inits spektrum/sbus/sumd/sumh/xbus `:201-266`, `updateRx`, `shouldProcessRx`, `calculateRxChannelsAndUpdateFailsafe`, `rxIsReceivingSignal`, `rxAreFlightChannelsValid`, `updateRxStatus`, `initRxRefreshRate`) conservando lo vivo (PWM/PPM: `rxPwmInit`, `ppmRead`, y lo que `tracker_loop` use). **Verificar con nm/grep** qué queda enlazado de rx.c antes de cortar. `rx/pwm_rx.h`: limpiar declaraciones muertas.
6. **`io/statusindicator.c`:** `warningLed*` no enlaza (LED1 inexistente) → borrar el fichero + referencias (verificar `statusindicator.h` includers).
7. **`io/display.c`:** borrar bloques `#if 0` (`:400-410`, ~`:1048`) y callsites comentados (`:1333-1337`). Conservar el display activo (pantalla OLED legacy — verificar si `updateDisplay` se llama: la feature `FEATURE_DISPLAY` está apagada (§6.2 auditoría), así que gran parte de display.c puede estar muerta en runtime; NO borrar el fichero en esta fase, solo lo comentado/#if 0; la limpieza profunda de display.c queda como trabajo futuro documentado).
8. **`config/config.c`:** ramas de defaults de boards muertas que activan features inexistentes (`:604-626` ALIENWII32/ALIENWIIF3 etc.) — limpiar o comentar con razón; por defecto borrar (git conserva historia). **Ojo:** solo ramas verificadas como muertas para este target.

**Tests:** T1 (nm: símbolos eliminados), T2 tras cada sub-commit, T3, T4, T5. **T6:** GPS (si hay hardware), brújula, HUD, CLI, servos.

**Aceptación:** build SUCCESS; ~4.000+ líneas eliminadas (registrar el delta en el log); upload + arranque OK; functional T6 completo.

**Riesgos/rollback:** ALTO (mayor volumen de borrados). Mitigación: sub-commits pequeños y verificables; grep+nm antes de cada borrado; si un sub-commit rompe el build y no se resuelve rápido, `git reset --hard` a ese sub-commit y anotar el caso para la fase 13.

---

### Fase 11 — Higiene de build: retirar los 9 flags `-Wno-*` — auditoría §4.2, P1-12

**Objetivo:** compilar con warnings activos y corregir todo lo que aparezca. Fase larga: aceptar varios sub-ciclos (un flag por sub-ciclo, un commit por flag).

**Alcance:** `platformio.ini` + todos los ficheros que generan warnings al retirar cada flag.

**Orden de retiro (del más valioso al menos crítico):**
1. `-Wno-implicit-function-declaration` → corrige llamadas sin declaración (las de §5.5 ya se arreglaron en fase 3; aparecerán otras: revisar `rx.c`, `serial_cli.c`, etc.).
2. `-Wno-return-type` → funciones sin return (`f_hdop` ya arreglada en fase 3; `isRxDataDriven` rx.c:285-287 — si la fase 10 no la borró, añadir return).
3. `-Wno-format` → `serial_cli.c:2779` (3 specifiers/2 args), `telemetry/mfd.c:144` (`%u\0`), y demás desajustes printf (cuidado con `%f`/float en RISC-V newlib: verificar que los formato de flotantes son los correctos o usar `%d` con escalado entero).
4. `-Wno-unused-variable` / `-Wno-unused-but-set-variable` → borrar variables muertas o `(void)var` solo cuando sea legítimo.
5. `-Wno-sign-compare` → corregir comparaciones con signo (revisar una a una; algunos son intencionados en parseo de sensores — documentar con cast explícito + comentario cuando aplique).
6. `-Wno-pointer-sign` → revisar el shim de punteros GPIO de `platform.h` (puede requerir ajuste del shim, no del call site).
7. `-Wno-incompatible-pointer-types` / `-Wno-int-conversion` → las más peligrosas: casts implícitos en APIs del core y callbacks. Corregir con tipos correctos; donde el shim STM32 lo exija, ajustar el shim.

**Método por sub-ciclo:** retirar UN flag → compilar → clasificar warnings nuevos por fichero → corregirlos de raíz (no suprimir) → rec compilar hasta 0 de esa clase → commit `build(fase-11): retirar -Wno-X y corregir N warnings` → siguiente flag.

**Excepciones aceptables (documentar en el log):** warnings en código MAVLink **generado** (p.ej. "taking address of packed member" — 30 avisos hoy, no suprimidos por estos flags): se puede añadir `-Wno-address-of-packed-member` SOLO si fuera necesario tras retirar los 9 flags, con comentario de por qué (código generado, no tocado por nosotros). Los warnings de "option valid for C++" desaparecen solos al retirar los flags.

**Tests:** T2, T3 (objetivo: warnings totales muy por debajo del baseline 521; ideal 0 en las clases retiradas), T4, T5 tras cada sub-ciclo (al menos tras cada 2-3 flags).

**Aceptación:** los 9 flags retirados de `platformio.ini`; build SUCCESS; log de warnings registrado (esperado: caída grande respecto a 521); upload + arranque OK.

**Riesgos/rollback:** medio-alto en volumen (muchos ficheros tocados). Cada flag es un commit independiente → revertible. Si un flag destapa una avalancha ingobernable (>100 warnings), documentar y dejarlo para el final del plan (no bloquear las fases 12-15).

---

### Fase 12 — MAVLink vendorizado + excluir LCD RGB — auditoría §5.4, P1-14, P1-15

**Objetivo:** purgar ~107.900 líneas de MAVLink que nunca se compilan y excluir la ruta RGB del ST7701.

**Alcance:** `src/u360gts/telemetry/mavlink/`, `src/lcd/esp_lcd_st7701.c`, `platformio.ini`.

**Pasos:**
1. **MAVLink:** conservar SOLO lo alcanzable desde `telemetry/mavlink.c:41 → common/mavlink.h → common.h`:
   - `mavlink/common/` completo MENOS `testsuite.h` (13.783 líneas de tests del generador).
   - Cabeceras raíz que incluye `common.h`: `protocol.h` y las que aparezcan en el grafo (`mavlink_helpers.h`, `mavlink_types.h`, `checkversion.h`, `version.h` si existen en raíz — verificar includes reales de `common.h` y de `common/mavlink.h`).
   - Borrar: los 17 dialectos (`ardupilotmega/`, `ASLUAV/`, `AVSSUAS/`, `csAirLink/`, `cubepilot/`, `development/`, `icarous/`, `matrixpilot/`, `minimal/`, `paparazzi/`, `standard/`, `storm32/`, `ualberta/`, `uAvionix/`), `all/`, `test/`, `python_array_test/`, `message_definitions/` y todos los `testsuite.h` restantes (~259 ficheros, ~107.900 líneas).
   - **Verificación crítica:** `pio run` debe compilar `telemetry/mavlink.c` sin errores de includes faltantes. Si falta una cabecera raíz, se reincorpora (el grafo real lo dicta).
2. **LCD RGB:** `st7701_lcd.cpp:106-108` fija `.use_mipi_interface = 1` siempre. En `esp_lcd_st7701.c` (despachador `:26-36`), eliminar la rama RGB (dejar solo MIPI) y borrar/excluir `esp_lcd_st7701_rgb.c`. Borrar también las macros RGB muertas de `esp_lcd_st7701.h:102-116,129-141` (`ST7701_PANEL_IO_3WIRE_SPI_CONFIG`, `ST7701_480_480_PANEL_60HZ_RGB_TIMING`) y renombrar `ST7701_480_360_PANEL_60HZ_DPI_CONFIG` → nombre que refleje 480×800 (auditoría §6.2: la macro dice 360 pero usa `v_size=800`).
3. Registrar el delta de líneas del repo y de flash en el log.

**Tests:** T1 (grep: ningún include a dialectos en src restante), T2, T3, T4 (flash puede bajar ligeramente por rgb.c), T5. **T6:** pantalla inicializa (ruta MIPI intacta); telemetría: si hay hardware, verificar envío MAVLink/MSP; si no, al menos verificar que `telemetryProcess` no da errores en el log.

**Aceptación:** build SUCCESS; ~107.900 líneas menos en el repo; LCD MIPI funciona; upload + arranque OK.

**Riesgos/rollback:** bajo-medio. El riesgo principal es un include raíz que `common.h` necesite y no se haya detectado — el build lo revela inmediatamente; se reincorpora el fichero concreto. Commit separado para MAVLink y para LCD RGB.

---

### Fase 13 — Micro-fixes + higiene del repo + documentación — auditoría §6.2, §3.3, P2-25, P2-26, P2-27, P2-28, P3-32

**Objetivo:** limpieza fina y documentación del proyecto.

**Alcance:** varios ficheros pequeños + raíz del repo + `docs/`.

**Pasos:**
1. **Typo guard:** `io/serial.c:265` — el segundo `!defined(USE_SOFTSERIAL1)` → `USE_SOFTSERIAL2` (verificar contexto: la rama protegida es la del softserial 2).
2. **Renombrar `performAcclerationCalibration`** (typo congruente) → `performAccelerationCalibration` en `sensors/gyro.c:69`, `sensors/acceleration.c:79` y su declaración en el header correspondiente (grep completo antes).
3. **`magHold`:** mover la definición de `io/serial.c:80` a `flight/navigation.c` (su único usuario real, `:337-346`); actualizar el extern de `mw.h:20`.
4. **`isRxDataDriven`** (`rx.c:285-287`): si la fase 10 no lo borró, añadir `return false;` (o el valor correcto según semántica).
5. **`DECLINATION` dead-store:** `config.c:742` asigna `DECLINATION` que nadie lee (el rumbo usa `magneticDeclination`, `imu.c:65,166`). Opciones: quitar la asignación (y dejar la variable si la CLI la expone — verificar `serial_cli.c`) o documentar. Por defecto: quitar la dead-store y dejar comentario de que la declinación viva está en `magneticDeclination`.
6. **Typo `MAVLIN_TELEMETRY_FIX`** (`telemetry/mavlink.c:55`) → `MAVLINK_TELEMETRY_FIX` (actualizar usos).
7. **`nanoprintf.h`** (81 KB, solo usado por `sensors/compass.c:36`): verificar uso real; si `compass.c` solo usa una función, valorar quitar la dependencia (el core tiene printf propio). Opcional.
8. **`LICENSE`:** crear con GPL-3.0 texto completo (el proyecto deriva de u360gts/Cleanflight, GPL-3.0; cabeceras de ficheros ya lo citan).
9. **`README.md`:** crear — descripción del proyecto (antenna tracker FPV), hardware (Guition JC4880P443, ESP32-P4, periféricos), build (`pio run`), flasqueo (`$env:PYTHONIOENCODING="utf-8"; pio run -t upload --upload-port COMx`), monitor serie, AP WiFi `u360gts-P4` / 192.168.50.1, CLI (USB y TCP 23), estructura del repo, enlace a `docs/auditoría.md` y este plan.
10. **`src/idf_component.yml`:** si no se hizo commit en fase 0, decidirse aquí (commit o borrar).
11. **Documentación de arquitectura/concurrencia (P3-32):** crear `docs/arquitectura.md` (o sección del README): los dos sistemas (tracker RX / framework TX — basado en auditoría §2.3), modelo de tareas (loop cooperativo sin ISR en core; tareas FreeRTOS de app: audio, wifi; rings UDP/TCP), mapa de puertos (UART1 telemetría, UART2 GPS, I2C interno Wire 7/8, I2C externo brújula 30/31), y nota de "estado compartido legacy" con referencia a las fases 1-4 que lo corrigieron.
12. **Barrido final de código comentado** pendiente de §6.1 (drivers: `esp_lcd_st7701_mipi.c:168-215,267-313`, `st7701_lcd.cpp:83,100-101,123-130`, `gt911_touch.cpp:31-42`, `esp_lcd_st7701.c:19`) — borrar (git conserva historia).

**Tests:** T2, T3, T4, T5. **T6:** CLI, WiFi, HUD.

**Aceptación:** build SUCCESS; repo con LICENSE+README+docs de arquitectura; typos corregidos; upload + arranque OK.

**Riesgos/rollback:** bajo.

---

### Fase 14 — Refactorización estructural — auditoría §6.2, §6.3, §6.4, P2-16..P2-21

**Objetivo:** consolidar configuración y extraer helpers duplicados. Fase de mantenibilidad: sin cambios de comportamiento esperados.

**Alcance:** `include/pins_config.h`, `include/target/`, `src/audio_ui.cpp`, `src/lcd/st7701_lcd.cpp`, `src/touch/gt911_touch.cpp`, `src/wifi_manager.cpp`, `src/hud.cpp`, `src/usb_cdc_bridge.cpp` (o donde viva), `src/drivers_esp32p4/serial_esp32p4.c`, `tracker/Arduino.h`, `tracker/defines.h`.

**Pasos (sub-commits por tema):**
1. **Pines únicos (P2-16):** `pins_config.h` como fuente única: añadir pines de audio (MCLK 13, BCLK 12, WS 10, DOUT 9, PA_EN 11 — verificar contra croquis), LCD (ya en fase 7), táctil (7/8), backlight. `audio_ui.cpp:7-11` y `st7701_lcd.cpp` leen de ahí. Generar las cadenas de la página Diag del HUD (`hud.cpp:652-654`) con `#define`/`sprintf` a partir de los macros de target en vez de texto literal.
2. **`esp32_glue.h` (P2-17):** cabecera nueva con los prototipos compartidos `esp32_usb_*`, `esp32_tcp_*`, `esp32_udp_telemetry_push`; incluirla desde `usb_cdc_bridge.cpp` (definición), `serial_esp32p4.c` y `wifi_manager.cpp` (uso), eliminando las tres copias de prototipos.
3. **Constantes centralizadas (P2-18):** resolución LCD (una pareja de macros usada por `st7701_lcd.cpp`, `gt911_touch.cpp`, `hud.cpp`); tamaño EEPROM 0x1000 (cabecera común `eeprom_nvs` ↔ `config.c`); puertos Wi-Fi y umbrales RSSI como defines con nombre en `wifi_manager.cpp`/`hud.cpp`.
4. **`tracker/Arduino.h` (P2-19):** borrar el fichero; en `tracker/defines.h:26` cambiar `#include "Arduino.h"` por `#include <math.h>` (y verificar que `PI`/`radians`/`degrees`/`sq` usados en tracker tienen equivalente: `maths.h` del core o defines propios en `defines.h` — `defines.h:53-54` ya define `toRad/toDeg` con PI). Auditar los usos (`grep -n "radians\|degrees\|sq(" tracker/`) y ajustar.
5. **Helpers duplicados (P2-21):** `wifi_manager.cpp`: extraer `pump_udp(WiFiUDP&, uint32_t&)` (los dos loops UDP `:272-291`) y `wifi_begin_current_target()` (la selección ELRS/mLRS duplicada `:225-229`/`:296-301`); `audio_ui.cpp`: helper interno `audio_play(uint8_t snd)`; `hud.cpp`: geometría de esquinas común (`fill_round_rect`/`draw_round_rect`) y tabla de botones (rect+id+callback) para las páginas.
6. **`features_e` vs `hud.cpp:79-82` (P2-18 bis):** tras fase 1, `config/config.h` es seguro de incluir desde C++ (solo extern + enums/structs) — valorar incluirlo en `hud.cpp` y borrar los `HUD_FEAT_*` duplicados. Si `config.h` arrastrara dependencias C-only incómodas, dejar los duplicados con un comentario de por qué.

**Tests:** T2 tras cada sub-commit; T3; T4; T5 al final de cada sub-punto; **T6 completo** al final (HUD, táctil, audio, WiFi AP+STA, CLI, servos, brújula): esta fase toca la UI y el wifi, la regresión funcional es la red principal.

**Aceptación:** build SUCCESS; pines/constantes centralizadas; helpers extraídos; regresión T6 completa pasada; upload + arranque OK.

**Riesgos/rollback:** medio (toca UI y wifi). Sub-commits independientes; si la tabla de botones del HUD introduce regresiones de interacción, revertir solo ese sub-commit.

---

### Fase 15 — Robustez P3 — auditoría §6.2, §6.4, P3-29, P3-30, P3-33, P3-34

**Objetivo:** mejoras de robustez a medio plazo.

**Alcance:** `src/touch/`, `src/hud.cpp`, `tracker/main.c`, `src/drivers_esp32p4/`, delays de init varios.

**Pasos:**
1. **GT911 doble dirección (P3-29):** en `gt911_touch.cpp`/`esp_lcd_touch_gt911.c`, probar addr 0x5D y 0x14 en el init (el GT911 elige dirección según estado del pin INT en el arranque); usar la que responda. Hoy solo se conoce 0x5D sin fallback.
2. **Botón virtual desacoplado (P3-30):** en `hud.cpp`, la escritura de `esp32_virtual_home_btn` no debe depender del throttle de repintado (250 ms): detectar tap/release en el polling de táctil y escribir el estado en el mismo ciclo. Reflejar en la UI el long-press (>2 s) que dispara el RESET de home del núcleo (`tracker/main.c:1141-1147`), hoy no evidente.
3. **Delays de arranque (P3-33):** revisar los ~0,5 s de delays de init (panel `esp_lcd_st7701_mipi.c:156-158,262-263,474`, GT911 `esp_lcd_touch_gt911.c:230-232`, `u360gts_init.c:92`, `main.cpp:25`, display 400 ms) — reducir lo que el datasheet permita sin romper la secuencia de init del panel (los delays del panel ST7701 son parte de la secuencia vendor: NO tocarlos salvo evidencia; los de GT911/display sí son candidados). Detección brújula hmc5883l ~1,35 s (`compass_hmc5883l.c:186-240`): valorar reducción (esta brújula no se usa en la JC4880P443 — la placa lleva RM3100 — pero la autodetección la prueba; bajo prioridad). Runtime: los `delay(1..2)` de reintentos RM3100 (`compass_rm3100.c:66,98`) → reintentos sin delay o con yield.
4. **Watchdog (si se difirió en fase 6.5):** reintentar con la lección aprendida; solo al final del setup, timeout generoso, probar boot-loops.
5. **Filtrado condicional de parsers RX (P3-34, según D4):** solo si D4=b y la flash lo exige: build flags por protocolo. Por defecto no se hace.

**Tests:** T2, T3, T4, T5. **T6:** táctil (ambas direcciones si la placa lo permite), botón SET HOME (tap y long-press con feedback UI), arranque medido (tiempo hasta "Ready!" en el log — registrar antes/después).

**Aceptación:** build SUCCESS; táctil robusto; botón home desacoplado del repintado; arranque no más lento; upload + OK.

**Riesgos/rollback:** medio-bajo. La tabla de delays del panel ST7701 es intocable (secuencia vendor) — anotado en el paso 3.

---

## 6. Criterios de cierre del plan

El plan se considera completado cuando:

1. Las fases 0-15 tienen sus tags `fase-N-fin` (o están documentadas como parcial con motivo en `docs/refactor-log.md`).
2. `pio run` compila con `platformio.ini` sin `-fcommon` ni los 9 flags `-Wno-*` (salvo excepciones documentadas de código generado).
3. Warnings totales muy por debajo del baseline (521), con las clases "multiple common" e "implicit declaration" en 0.
4. El firmware flashea y arranca con el log esperado (§3.3) en la placa real.
5. `docs/refactor-log.md` contiene el registro completo: baseline → cada fase → resultados.
6. Repo con LICENSE, README y docs de arquitectura; sin código muerto crítico conocido.

## 7. Fuera de alcance de este plan

- Cambios de hardware (p.ej. cablear batería a ADC real — solo si D1=b lo exige y el croquis lo permite).
- Reescribir el core Cleanflight heredado más allá de lo listado (la filosofía del plan es corregir y podar, no re-arquitecturar el framework donado).
- Sustituir MAVLink vendorizado por el componente gestionado de PlatformIO (la purga de fase 12 lo deja limpio; migrar a componente es trabajo futuro).
- Tests unitarios automatizados (no hay infraestructura; el plan usa verificación estática + flasqueo + funcional). Introducir un framework de tests sería un proyecto aparte.
- Optimización de tamaño de flash más allá de la purga de código muerto (89,4 % → margen tras fases 9-12).