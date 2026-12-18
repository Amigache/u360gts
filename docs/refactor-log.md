# Registro de refactorización — u360gts ESP32-P4

Registro cronológico de la ejecución del plan (`docs/plan-refactorizacion.md`).
Una entrada por fase, en orden. Formato: cambios, warnings antes/después,
resultados de tests, hash de commits, incidencias.

---

## Baseline oficial (Fase 0)

| Métrica | Valor |
|---|---|
| Fecha | 17 de diciembre de 2026 |
| Rama | `refactor/plan-auditoria` (desde `esp32-p4-guition` @ `8f4f3e1`) |
| Build | Limpio (`.pio/build` borrado), `pio run` → SUCCESS en 55,3 s |
| **Warnings totales** | **609** |
| RAM | 16,8 % (54.972 / 327.680 B) |
| Flash | 89,4 % (1.171.690 / 1.310.720 B) |
| `firmware.bin` | 1.200.752 B |
| Log de build | `docs/refactor/baseline-build.log` |
| Log de arranque | `docs/refactor/baseline-boot.log` |

### Desglose de los 609 warnings

| Clase | Cantidad | Se corrige en |
|---|---|---|
| `multiple common of X` (linker, definiciones tentativas) | 354 | Fases 1–4 |
| `command-line option '-Wno-*' ... valid for C/ObjC but not for C++` | 192 | Fase 11 (retirar flags) |
| `-Waddress-of-packed-member` (MAVLink generado) | 30 | Fase 12 (excepción documentada) |
| `-Wbuiltin-declaration-mismatch` (sin/cos/atan2/sqrt/pow/round/asin/fmod/sprintf) | 16 | Fase 3 (includes `<math.h>`/`<stdio.h>`) |
| common overridden/overriding (`azimuth`, `distance`, `sats`, `telemetry_fixes`, `telemetry_millis`) | 5 | Fase 4 |
| `conflicting types` (`gps_encodeTargetData`, `displayCliMode`, `updateEPSParams`) | 3 | Fase 3 (prototipos) |
| `redefined` (`radians`, `degrees`, `sq` — `tracker/Arduino.h`) | 3 | Fase 14 |
| `-Wvolatile` | 2 | Fase 11 |
| `-Wdiscarded-qualifiers` | 2 | Fase 11 |
| `useless storage class specifier in empty declaration` (`tracker/main.c:210,280`) | 2 | Fase 2 (typedef anónimos) |

> **Nota sobre la cifra 521 de la auditoría:** provenía de un log de build
> incremental con líneas truncadas por la consola. El baseline oficial es el
> **build limpio: 609 warnings**. Para que T3 (delta de warnings) sea
> comparable entre fases, **medir siempre con build limpio**: borrar
> `.pio/build` antes de `pio run` (~55 s de coste, asumible).

### Log de arranque verificado (T5)

```
[u360gts-p4] Booting... reset_reason=11
[audio] ES8311 + NS4150 ready
[u360gts-p4] Initializing u360gts core...
E (5020) rpc_core: Response not received for [0x15e](Req_GetCoprocessorFwVersion)
[  5022][E][esp32-hal-hosted.c:83] hostedHasUpdate(): Could not get slave firmware version: ESP_FAIL
[wifi] AP u360gts-P4 UP (192.168.50.1)
[u360gts-p4] Ready!
```

Las 5 líneas esperadas del plan (§3.3) están presentes. Las dos líneas
`rpc_core` / `hostedHasUpdate` son **ruido benigno del coprocesador del P4**
(presentes en el baseline; no son regresión de ninguna fase).

---

## Entradas por fase

### Fase 0 — Baseline y seguridad git — COMPLETADA (17/12/2026)

**Commits:**
- `50411bd` — `fix(lcd): reorder designated initializers for ESP-IDF 5.5`
- `d3e7e59` — `build: add idf_component.yml manifest (idf >= 5.1)`
- `a0be101` — `docs: add code audit and refactoring plan`
- (siguiente) — `docs(refactor): baseline de build/arranque y registro de fases`

**Cambios realizados:**
- Rama `refactor/plan-auditoria` creada desde `esp32-p4-guition` (`8f4f3e1`,
  etiquetada `fase-0-inicio`). La rama original queda intacta.
- Commit del fix pendiente de `src/lcd/st7701_lcd.cpp` (necesario para
  ESP-IDF 5.5, ya verificado en sesión anterior).
- Commit de `src/idf_component.yml` (manifest estándar, criterio por
  defecto del plan).
- Commit de la documentación (`docs/auditoría.md`, `docs/plan-refactorizacion.md`).
- Baseline de build limpio registrado (tabla superior) en
  `docs/refactor/baseline-build.log`.
- Flasqueo a COM49 + verificación de arranque (`docs/refactor/baseline-boot.log`).

**Tests:**
- T2 (compilación): SUCCESS, 55,3 s.
- T3 (warnings): baseline 609 registrado y desglosado (tabla superior).
- T4 (binario): RAM 16,8 %, flash 89,4 %, `firmware.bin` 1.200.752 B.
- T5 (flasqueo + arranque): OK; log completo con las 5 líneas esperadas.

**Warnings antes/después:** n/a (esta fase define el baseline).

**Incidencias:** ninguna. La diferencia entre la cifra de la auditoría (521)
y el baseline real (609) queda explicada: el log viejo era incremental y
tenía líneas truncadas. Los bins son idénticos (mismas métricas de RAM/flash).

**Siguiente fase:** Fase 1 — Globales fuera de cabeceras (extern).

### Fase 1 — Globales fuera de cabeceras (extern) — COMPLETADA (17/12/2026)

**Ficheros modificados:**
- `config/config.h`: las 6 definiciones tentativas (`pwmPanPin`, `pwmPan0`,
  `pwmPanCalibrationPulse`, `OFFSET`, `OFFSET_TRIM`, `DECLINATION`) → `extern`.
- `config/config.c`: definiciones reales de esas 6 variables (grupo de
  globales, junto a `masterConfig`). **Nota:** el fichero no es UTF-8
  válido (bytes cp1252 heredados en comentarios); se editó con round-trip
  byte-preservante (ISO-8859-1) y el bloque insertado es ASCII.
- `tracker/TinyGPS.h`: guarda de inclusión `TRACKER_TINYGPS_H` +
  `#include <stdint.h>/<stdbool.h>` (cabecera autocontenida); las 36
  definiciones tentativas → `extern`; eliminada la línea
  `static const float GPS_INVALID_F_*` (movida al .c).
- `tracker/TinyGPS.c`: las 36 definiciones reales + centinelas
  `static const float GPS_INVALID_F_ANGLE/ALTITUDE/SPEED = 0.0` (conservan
  el valor vigente; los originales 1000.0/1000000.0/-1.0 quedan comentados
  arriba para que la Fase 3 los restaure).
- `tracker/gps_estimation.h`: guarda `TRACKER_GPS_ESTIMATION_H`;
  `targetLast`/`targetCurrent`/`targetEstimated` → `extern`.
- `tracker/gps_estimation.c`: las 3 definiciones reales.
- `src/hud_bridge.c`: eliminados los `extern` redundantes de
  `pwmPan0`/`pwmPanCalibrationPulse` (la cabecera ya los declara).
- `tracker/main.c`: eliminados los `extern` redundantes de
  `targetLast`/`targetCurrent`/`targetEstimated` (ídem).

**Tests:**
- T1: las 3 cabeceras no contienen definiciones sin `extern` (grep);
  definiciones únicas en los `.c` correspondientes.
- T2: SUCCESS en 46,7 s; **0 errores "multiple definition"**.
- T3: **285 warnings** (baseline 609; **−324 exactos**: 192 config.h +
  108 TinyGPS.h + 24 gps_estimation.h). "multiple common": 354 → **30**
  (restantes: 19× `inputSource_e` → Fase 2; 11 variables de parsers
  `alt`/`fix`/`NS`/`EW`/`lat_*`/`lon_*`/`sats` → Fase 4). Sin clases nuevas.
- T4: RAM 16,8 % (54.972 B), flash 89,4 % (1.171.690 B), `firmware.bin`
  1.200.752 B — idénticos al baseline (semántica inalterada, solo cambia
  la resolución de símbolos).
- T5: flasqueo + arranque OK; log idéntico al baseline
  (`docs/refactor/fase1-boot.log`).
- T6: CLI por TCP 23 **no ejecutable** (máquina de desarrollo no conectada
  a la AP 192.168.50.x); HUD en LCD sin cámara. Arranque del núcleo
  verificado vía USB COM49.

**Warnings antes/después:** 609 → 285.

**Incidencias:** `config.c` no es UTF-8 válido → edición byte-preservante
(vía PowerShell/ISO-8859-1), contenido original intacto. Los `extern`
redundantes de `runtime_config.h:115`, `imu.c:76`, `compass.c:86-88` y
`display.c:93` se dejan tal cual (declaraciones duplicadas legales; su
limpieza fina corresponde a fases posteriores).

**Siguiente fase:** Fase 2 — Enums colgantes y typedef anónimos.

### Fase 2 — Enums colgantes y typedef anónimos — COMPLETADA (17/12/2026)

**Ficheros modificados:**
- `flight/mixer.h:98-115`: `enum { ... } inputSource_e;` → `typedef enum { ... }
  inputSource_e;`. Antes declaraba una **variable COMMON** `inputSource_e` en
  los 19 .o que incluyen la cabecera; ahora es un tipo.
- `io/gps.c:789-806`: `} ubx_protocol_bytes;` → `typedef enum { ... }
  ubx_protocol_bytes_t;`
- `io/gps.c:808-815`: `} ubs_nav_fix_type;` → `typedef enum { ... }
  ubx_nav_fix_type_t;` (corrige el typo `ubs` → `ubx`).
- `io/gps.c:817-819`: `} ubx_nav_status_bits;` → `typedef enum { ... }
  ubx_nav_status_bits_t;`
- `tracker/main.c:203-210`: `typedef enum { ... };` (typedef sin
  declarador → warning "useless storage class specifier in empty
  declaration") → `... } pwmPanState_t;`
- `tracker/main.c:275-280`: ídem → `... } trimState_t;`

**Verificación previa (T1):** grep confirmó que los 4 nombres NO se usaban
como tipo ni como variable en ningún sitio (sólo existían en sus propias
declaraciones) — conversión segura. Los enumeradores (`PREAMBLE1`,
`FIX_NONE`, `TRIM_STATE_*`, `PWMPAN0_*`, `INPUT_*`) no cambian.

**Tests:**
- T1: `nm firmware.elf` → los símbolos `inputSource_e`, `ubx_protocol_bytes`,
  `ubs_nav_fix_type`, `ubx_nav_status_bits` **ya no existen**.
- T2: SUCCESS en 47,0 s.
- T3: **264 warnings** (285 → 264; −19 "multiple common of inputSource_e" y
  −2 "useless storage class specifier"). "multiple common" restantes: **11**
  (todos variables de parsers → Fase 4).
- T4: RAM 16,8 % (54.960 B, **−12 B** al eliminarse los COMMON fantasma),
  flash 89,4 % idéntica, `firmware.bin` 1.200.752 B idéntico.
- T5: flasqueo + arranque OK; log idéntico al baseline
  (`docs/refactor/fase2-boot.log`).

**Warnings antes/después:** 285 → 264.

**Incidencias:** ninguna.

**Siguiente fase:** Fase 3 — Bugs funcionales TinyGPS + includes + prototipos.

### Fase 3 — Bugs funcionales TinyGPS + includes + prototipos — COMPLETADA (17/12/2026)

**Correcciones de bugs funcionales (`tracker/TinyGPS.c`):**
1. **Centinelas restaurados:** `GPS_INVALID_F_ANGLE = 1000.0`,
   `GPS_INVALID_F_ALTITUDE = 1000000.0`, `GPS_INVALID_F_SPEED = -1.0`
   (estaban a 0.0 por venir de definiciones tentativas sin inicializador;
   desde la Fase 1 viven como `static const` en TinyGPS.c). Efecto:
   `f_speed_mph/mps/kmph` propagan bien el centinela — una velocidad real
   de 0 ya no se confunde con inválida.
2. **`f_hdop()` sin `return`** (~línea 490): añadido el `return` que
   faltaba. Antes devolvía basura (UB) que se asignaba a `telemetry_hdop`
   (`tracker/telemetry.c:144`). Bug real corregido.
3. **`f_get_position()` lat/lon** (~línea 432): la rama de la longitud
   comprobaba `lat == GPS_INVALID_ANGLE` en vez de `lon`. Corregido.
   (La versión entera `get_position` no tenía este bug.)

**Includes añadidos:**
- `<math.h>`: `TinyGPS.c` (sin/cos/sqrt/atan2), `gps_estimation.c`
  (asin/sin/cos/atan2/fmod), `pitlab.c` (round), `frskyx.c` (pow — no
  listado en el plan pero misma clase de warning), `main.c` (atan).
- `<stdio.h>`: `telemetry/mfd.c` (sprintf).

**Prototipos explícitos (fin de "conflicting types"):**
- `void displayCliMode(void);` en `io/serial_cli.c` (antes del uso ~1850 y
  la definición ~2773).
- `void updateEPSParams(void);` en `tracker/main.c` (bloque de prototipos,
  junto a `setEpsMode`).
- `void gps_encodeTargetData(uint8_t c);` en `tracker/telemetry.h` +
  `#include "tracker/telemetry.h"` en `protocol_detection.c` (la llamaba
  sin declaración alguna).

**Tests:**
- T1: grep confirma includes (5× math.h, 1× stdio.h), 3 prototipos,
  centinelas restauradas y `return` de f_hdop.
- T2: SUCCESS en 46,7 s.
- T3: **245 warnings** (264 → 245; −16 `-Wbuiltin-declaration-mismatch` y
  −3 `conflicting types`). "implicit declaration": **0**. "multiple
  common": 11 (sin cambios, parsers → Fase 4).
- T4: RAM 16,8 % (54.960 B) idéntica; flash 89,4 % (1.171.770 B,
  **+80 B** por el código real de f_hdop y las constantes restauradas);
  `firmware.bin` 1.200.832 B (+80 B).
- T5: flasqueo + arranque OK; log idéntico al baseline
  (`docs/refactor/fase3-boot.log`).
- T6: **no ejecutable** — sin módulo GPS confirmado en UART2 (49/50), la
  CLI solo responde por TCP 23 (máquina de desarrollo no conectada a la
  AP `u360gts-P4`) y COM49 (USB-JTAG) es solo salida. Correcciones
  verificadas estáticamente + compilación + arranque; la validación
  runtime de datos NMEA queda pendiente de hardware.

**Warnings antes/después:** 264 → 245.

**Incidencias:** (1) `frskyx.c` no estaba en el alcance del plan pero tenía
un warning `pow` implícito — incluido (misma clase de corrección).
(2) La sonda CLI por COM49 usó `BaseStream.Flush()` (el método `Flush()`
de `SerialPort` no existe en .NET Framework/PS 5.1).

**Nota de riesgo materializada (esperada):** `telemetry_course` y
`telemetry_speed` pueden recibir ahora los centinelas 1000.0 / -1.0 cuando
los campos NMEA son inválidos con fix fresco (antes recibían 0.0,
indistinguible de un valor válido). La guarda principal de `telemetry.c`
es `fix_age`; los consumidores downstream ven ahora marcadores explícitos
de inválido en vez de ceros falsos — es el comportamiento original de
TinyGPS restaurado.

**Siguiente fase:** Fase 4 — Separación estado RX/TX + variables de parsers + retirar `-fcommon`.

### Fase 4 — Separación estado RX/TX + variables de parsers + retirar `-fcommon` — COMPLETADA (17/12/2026)

Ejecutada con 4 sub-commits (estrategia exigida por el plan para esta fase
de riesgo ALTO). Escaneo previo de usos entre ficheros de los 16 símbolos en
colisión (11 "multiple common" + 5 "overriding") antes de tocar nada.

**4.1 — Separación RXTX MFD (`azimuth`/`distance`)** — commit 50827fe:
- `tracker/mfd.c` (parser RX): `azimuth` renombrado a `mfd_rx_azimuth`
  (10 ocurrencias; consistente con `mfd_distance`). Fichero no válido UTF-8
  (cp1252) → round-trip ISO-8859-1 preservando bytes, comentarios solo ASCII
  (misma técnica que config.c/Fase 1).
- `telemetry/mfd.c` (TX): `distance` y `azimuth` → `static` (estado TX,
  exclusivo del fichero). `altitude` PERMANECE global: `telemetry.c:133-134`
  invoca implícitamente `altitude()` (no existe definición C en todo el
  árbol) y hoy enlaza contra esa variable — bug latente preexistente
  documentado abajo (fix diferido a Fase 13); hacerlo static rompería el
  enlace.
- `tracker/main.c`: eliminada la global tentativa `distance` y su única
  escritura (`distance = getDistance();` en `updateTargetPosition`). Era un
  almacenamiento muerto: la escritura iba al símbolo TX fusionado, y el TX
  sobreescribe `distance` antes de serializar en el mismo ciclo cooperativo
  (misma función, sin intercalado) → la eliminación es behavior-preserving.
  `getDistance()` sigue consumiéndose en `updateMFD()`.
- **Efecto de comportamiento (intencional, según plan):** se rompe el lazo
  auto-referencial — antes, con MFD-TX activo, `getAzimuth()` devolvía el
  valor del TX (`targetPosition.heading/10`) en vez del azimut RX parseado,
  corrompiendo el rumbo.

**4.2 — Parsers frskyd/frskyx → `static`** — commit 0b463b6:
- `alt`, `NS`, `EW`, `sats`, `fix`, `lat_bp`, `lon_bp`, `lat_ap`, `lon_ap`
  (9 por fichero). Escaneo previo: sin usos cruzados (el `sats` de
  mavlink.c:94 es una variable local; la hipótesis del plan sobre `sats` en
  telemetry.c no se materializó — el aviso era rvosd haciendo overriding
  del common de frskyd).

**4.3 — rvosd + tracker/mfd + telemetry.c + main.c** — commit 5014737:
- `rvosd.c`: `alt`, `sats` → `static` (ambas sin usar en ese fichero;
  round-trip latin1 por no ser UTF-8 válido).
- `tracker/mfd.c`: `alt` → `static`.
- `telemetry.c`: eliminada `a` (global sin usos ni declaracao en todo el
  árbol — verificado con grep en .c/.h y ausencia de `extern`);
  `LOCAL_GPS`, `chars`, `sentences` → `static` (scratch local de
  `gps_encodeTargetData`); eliminados los locales sobrantes que
  sombreaban a `chars`/`sentences` en `encodeTargetData()`.
- `main.c`: `telemetry_fixes`/`telemetry_millis` → `extern` (las
  definiciones strong ya estaban en `telemetry.c`).

**4.4 — Retirar `-fcommon`** (platformio.ini:22) — commit f21016d:
- Clean build SUCCESS con 0 errores "multiple definition": el mapeo de
  colisiones era completo (las 4.1-4.3 resolvieron las 16). No fue
  necesario el fallback del plan (dejar `-fcommon` puesto).

**Tests:**
- T1: `nm firmware.elf` — **0 símbolos comunes**; únicos globales previstos
  (`altitude`, `mfd_distance`, `mfd_rx_azimuth`, `telemetry_fixes`,
  `telemetry_millis`); los static aparecen como locales (`b`). El
  compilador eliminó además los static sin uso real (`fix` en frskyd/frskyx
  — solo escritas; `alt` en frskyx — patrón escribir-leer-inmediato;
  `alt`/`sats` en rvosd — sin usar).
- T2: clean build SUCCESS en 50,0 s.
- T3: **229 warnings** (245 → 229; −11 "multiple common" y −5 "overriding").
  Por clase: "multiple common" **0**, "overriding" **0**, "implicit
  declaration" **0**, "multiple definition" **0**.
- T4: RAM 16,7 % (54.772 B, **−188 B**); flash 89,4 % (1.171.426 B,
  **−344 B**); `firmware.bin` 1.200.496 B. Ninguna crece: globals sin uso y
  escrituras muertas eliminadas + cambio de reserva de los símbolos
  tentativos al retirarse -fcommon (desglose exacto no reconstruido: el ELF
  de fase 3 fue sobrescrito por el clean build).
- T5: flasqueo (43,9 s) + arranque OK; log idéntico al baseline
  (`docs/refactor/fase4-boot.log`).
- T6: **no ejecutable** — sin hardware RX de telemetría (MFD/FrSky); la CLI
  solo responde por TCP 23 (máquina de desarrollo fuera de la red de la AP).
  La corrección RXTX queda verificada estáticamente (nm + código: el TX ya
  no escribe estado del RX); la validación runtime de telemetría de objetivo
  queda pendiente de hardware.

**Warnings antes/después:** 245 → 229.

**Hallazgos nuevos (documentados, no corregidos en esta fase):**
1. **`telemetry.c:133-134` — llamada implícita a `altitude()`**: no existe
   definición C en todo el árbol (`TinyGPS.h:101` es un inline dentro de una
   clase C++). Hoy enlaza contra la variable `altitude` de
   `telemetry/mfd.c` (datos): si la ruta `TP_GPS_TELEMETRY` se ejecuta con
   fix fresco, salta a datos (crash latente). Enmascarado por
   `-Wno-implicit-function-declaration` (se retira en Fase 11) y por la
   ausencia de hardware GPS. → Corregir en Fase 13 (probablemente
   `f_altitude()` o un wrapper C). Por eso `altitude` sigue siendo global.
2. **Globales aún únicas pero no file-local** (sin colisión; candidatas para
   Fases 9/14 por alcance del plan): `state`, `read_checksum`,
   `calc_checksum`, `alt_neg`, `mfd_distance`, `mfd_rx_azimuth`
   (tracker/mfd.c), `numBytes` (frskyd.c), entre otras.

**Incidencias:** (1) `tracker/mfd.c` y `rvosd.c` no son UTF-8 válidos →
round-trip ISO-8859-1 con comentarios ASCII. (2) Los logs intermedios de
sub-commit (fase4-sc1/sc2/sc3.log) se eliminaron tras verificar cada grupo;
la evidencia oficial son `fase4-build.log`/`fase4-boot.log`. (3) Verificado
que ningún header declara `a` ni `extern uint8_t a` antes de eliminarla.

**Aceptación (plan §Fase 4):** build SUCCESS sin -fcommon ✓; 0 avisos
"multiple common" ✓; upload + arranque OK ✓; telemetría de objetivo estable
con hardware RX: pendiente (no disponible).

**Siguiente fase:** Fase 5 — Símbolos huérfanos (PPM, mw.h, acceleration).

### Fase 5 — Símbolos huérfanos (PPM, mw.h, acceleration) — COMPLETADA (17/12/2026)

**Objetivo:** que no quede ninguna llamada/referencia a funciones o variables
sin definición en el árbol, de modo que el enlazado no dependa de
`--gc-sections` (hoy las cadenas muertas las protegen; cualquier
reactivación produciría "undefined reference").

**Cambios:**
1. **Stubs PPM** (`src/drivers_esp32p4/pwm_esp32p4.c`):
   `isPPMDataBeingReceived()` → `false` y `resetPPMDataReceivedState()` →
   vacía con comentario, junto al stub ya existente `isPWMDataBeingReceived`.
   Estaban declaradas en `drivers/pwm_rx.h:35-36` y son llamadas por
   `rx/rx.c:348,352` — código ACTIVO (el bloque de comentarios cierra en el
   `{*/` de la línea 347), pero la función contenedora nunca se invoca:
   cadena muerta. Se siguió la opción recomendada por el plan (stubs, no
   borrar el bloque de rx.c — se conserva código upstream).
2. **Nuevo `src/u360gts/io/mw_stubs.c`**: definiciones no-op de `mwDisarm`,
   `mwArm`, `applyAndSaveAccelerometerTrimsDelta` y
   `handleInflightCalibrationStickPosition` (declaradas en `mw.h:22-26`;
   llamadas desde cadenas muertas: `processRcStickPositions` de
   `io/rc_controls.c` nunca se invoca — verificado con grep — y
   `flight/failsafe.c:249` también queda gc'd). El orden de includes sigue a
   `io/rc_controls.c` (TU que ya compila `mw.h`): `acceleration.h` NO es
   autocontenido (necesita `sensor_align_e`/`flightDynamicsTrims_t` de
   `sensors/sensors.h`, `acc_t` de `drivers/accgyro.h` y `XYZ_AXIS_COUNT` de
   `common/axis.h`).
3. **`sensors/acceleration.c`**: las 5 variables que estaban solo como
   extern sin definición en todo el árbol (`InflightcalibratingA`,
   `AccInflightCalibrationArmed`, `AccInflightCalibrationMeasurementDone`,
   `AccInflightCalibrationSavetoEEProm`, `AccInflightCalibrationActive`) se
   definen ahora con valores seguros (0 / false). Su única usuaria,
   `performInflightAccelerationCalibration`, tiene la llamada comentada
   (acceleration.c:183-185) → cadena muerta.
4. **`flight/imu.h:63`**: eliminada la declaración de `imuUpdate` (sin
   definición ni llamadas).
5. **`tracker/math.h:9-10`**: eliminadas las declaraciones de
   `calcTargetDistanceAndHeading` y `setHome` (sin definición ni llamadas;
   verificada la palabra exacta con grep — `setHomeByLocalGps` y compañía
   son otras funciones).

**Verificado y NO tocado:** `magHold` (`mw.h:20`) SÍ tiene definición en
`io/serial.c:80` — no es huérfano. La declaración duplicada de `mwDisarm` en
`config/runtime_config.h:137` se deja (inocua; candidata fase 9/13).

**Tests:**
- T1: `nm` — en los OBJETOS los stubs existen como `T` (2 en
  pwm_esp32p4.c.o, 4 en mw_stubs.c.o) y las 5 variables como `B` en
  acceleration.c.o; en el ELF final las gc-sections elimina todas (las
  cadenas siguen muertas: footprint runtime cero, tal como anticipaba el
  plan). Sin símbolos indefinidos (SUCCESS lo prueba).
- T2: clean build SUCCESS.
- T3: **229 warnings** (sin cambios), "multiple common" 0.
- T4: RAM 54.772 B / flash 1.171.426 B / bin 1.200.496 — IDÉNTICOS a fase 4
  (los stubs y variables no referenciados son eliminados por gc-sections).
- T5: flasqueo (37,1 s) + arranque OK; log idéntico al baseline
  (`docs/refactor/fase5-boot.log`).
- T6: no aplica — sin cambios funcionales (cadenas muertas).

**Warnings antes/después:** 229 → 229.

**Incidencias:** (1) El primer build falló: mw_stubs.c incluía solo
`acceleration.h` + `mw.h` y `acceleration.h` no es autocontenido → corregido
el orden de includes siguiendo rc_controls.c. (2) La llamada a
`performInflightAccelerationCalibration` (acceleration.c:184) está dentro de
un bloque comentado — verificada leyendo el contexto, no es una llamada
activa.

**Aceptación (plan §Fase 5):** build SUCCESS ✓; ningún undefined symbol ✓;
upload + arranque OK ✓.

**Siguiente fase:** Fase 6 — Robustez runtime I (failureMode, Serial0,
blinkLeds, delay de batería).

### Fase 6 — Robustez runtime I (failureMode, Serial0, blinkLeds, delay batería) — COMPLETADA (17/12/2026)

**Objetivo:** eliminar los modos de fallo que congelan o bloquean el lazo de
control. Ejecutada con 4 sub-commits (compilar + flashear + captura de
arranque tras cada uno), más el punto 5 (WDT) diferido por defecto según el
plan.

**Cambios (sub-commits):**

1. **`3471648` (6.1) — `failureMode`** (`src/drivers_esp32p4/system_esp32p4.c`):
   el `while(1) vTaskDelay(200)` silencioso se sustituye por: log del motivo
   (`ESP_LOGE`, tabla `FAILURE_MODE_NAMES` con los 7 valores de
   `failureMode_e`), contador de fallos consecutivos en NVS (namespace
   `"u360gts"`, clave `fail_count`, mismo namespace que
   `eeprom_nvs_esp32p4.c`) y `esp_restart()`. Tras **3 fallos consecutivos**
   se queda en un loop de error **con feedback** (log periodico + parpadeo de
   LED0 GPIO 52 configurado localmente, porque `readEEPROM` puede fallar
   antes de `ledInit()`). El contador se limpia al completar el arranque
   (`src/main.cpp`, al final de `setup()`).
   *Desviación del plan documentada:* el plan proponía "más de 3 reinicios en
   <60 s"; en el punto del arranque donde corre `failureMode` no hay reloj de
   tiempo real (sin SNTP/RTC) → se usa contador de fallos consecutivos
   (equivalente funcional: se limpia en cada arranque completado con éxito).
   *Llamadores revisados (no editados):* `config.c:1077` (`readEEPROM`,
   contenido EEPROM inválido) y `config.c:1135,1169` (`writeEEPROM`,
   `FAILURE_FLASH_WRITE_FAILED`; :1169 está en la rama `#else` no-ESP32P4,
   muerta en este target). `failureMode` loguea el motivo él mismo, no
   requiere cambios en los llamadores. NVS ya está inicializado en las rutas
   reales (`esp32_nvs_load/save` preceden a los 3 llamadores); si `nvs_open`
   fallara, el código degrada a reinicio simple sin escribir flash.
   *Ruta no ejecitada en hardware:* inyectar un fallo de EEPROM/flash
   requiere CLI (TCP 23, inalcanzable desde la máquina de desarrollo) → la
   lógica se revisó estáticamente; el arranque normal no dispara
   `failureMode` (verificado: sin líneas "FALLO CRITICO" en el log).
2. **`6c6b469` (6.2) — `Serial0.setTxTimeoutMs(0)`: SIN APLICACIÓN (premisa
   del plan errónea, documentada en `main.cpp`):** el método pertenece a la
   clase CDC (`Serial` = HWCDC, ya protegido desde el baseline en
   `main.cpp:23-24`); el `HardwareSerial` de este core NO tiene
   `setTxTimeoutMs` (compilación lo prueba; solo tiene `setRxTimeout`). Su TX
   (`uart_write_bytes`) es una UART física que se drena a la baudrate sin
   depender del host — el bloqueo está acotado a la FIFO (~11 ms a 115200).
   Evidencia adicional: la línea de arranque exclusiva de `Serial0`
   ("Ready! (CLI: send RRR)") nunca llega a COM49 → COM49 es la ruta CDC,
   ya cubierta. Sin cambio de código (solo comentario).
3. **`25ddcd3` (6.3) — `blinkLeds` no bloqueante** (`tracker/main.c`):
   máquina de estados con `millis()` (`ledBlinkHalfCyclesLeft`/
   `ledBlinkNextToggleMs`/`ledBlinkLit`, semiperiodos de 250 ms con comparación
   anti-desbordamiento `(int32_t)(millis() - next) < 0`), procesada desde
   `tracker_loop` (`updateLedBlinks()`). Únicamente llamador:
   `tracker_setup` (:367, `blinkLeds(3)`) — verificado que nada después
   depende del estado de los LEDs. **LED0 es real** (GPIO 52,
   `target.h:41-45`); LED1 no está definido en este target (macros no-op,
   se mantienen por simetría con el original). Efecto medido: el arranque
   ahorra los 1,5 s del parpadeo síncrono (timestamp `rpc_core` del log:
   5020 → 3521 ms).
4. **`2f776d9` (6.4) — `updateBattery` sin `delay`** (`sensors/battery.c`):
   el `delay(VBATTERY_STABLE_DELAY)` (40 ms) se sustituye por cálculo de
   celdas **diferido**: en la transición de conexión se marca
   `batteryStabiliseDueMs = millis() + 40`; el cálculo (lectura fresca +
   celdas + voltajes de warning/critical) se ejecuta en la primera llamada
   posterior a la ventana, con guardas `batteryState == BATTERY_OK` y
   cancelación en la transición de desconexión. *Matiz vs el plan:* el delay
   original SOLO se activaba en la transición de conexión de la batería (no
   en cada iteración, como sugería el plan); `updateBattery` ya estaba
   throttleado por `VBATINTERVAL` (21000 µs ≈ 21 ms, `tracker/main.c:274`) —
   la resolución del diferido es sobrada para una ventana de 40 ms.
   Criterio de aceptación "updateBattery sin delay": cumplido (las 2
   coincidencias restantes de "delay(" en el fichero son comentarios).
5. **6.5 WDT — DIFERIDO (decisión por defecto del plan):** se pospone a la
   fase 15. Tras 6.1-6.4 el lazo no tiene bloqueos conocidos, pero el WDT
   requiere habilitarse solo al final del `setup()` y probarse con calma
   (riesgo de boot-loop con inits largos); sin observabilidad runtime
   suficiente en este entorno (CLI inalcanzable) no es seguro activarlo.

**Tests:**
- T2: clean build SUCCESS (47 s) tras los 4 sub-commits.
- T3: **229 → 229 warnings** (sin cambios; 0 "multiple common", 0
  "implicit declaration"). Evidencia: `docs/refactor/fase6-build.log`.
- T4: RAM 54.780 B (+8 B: estáticos de blinkLeds y batteryStabiliseDueMs),
  flash 1.172.826 B (+1.398 B: tabla de nombres + código NVS/error-loop +
  máquina de estados + diferido de batería), bin 1.202.032 B (+1.536 B).
  Ninguna métrica disminuye de forma sospechosa.
- T5: flasqueo + arranque tras CADA sub-paso (6.1, 6.3, 6.4; 6.2 es solo
  comentario): log idéntico al baseline en los 3 (359 chars). Evidencia:
  `docs/refactor/fase6-boot.log` (captura final; binario del clean build
  idéntico al de la imagen flasheada).
- T6: CLI por USB inalcanzable (solo TCP 23, fuera de la red de desarrollo)
  → no verificable; el HUD/servos no tienen cambios de comportamiento
  esperables (failureMode no se dispara en arranque normal; blinkLeds y el
  diferido de batería no tocan lazo de control salvo el parpadeo de LED0,
  que ahora ocurre en background). Ruta de error de failureMode no
  inyectable sin hardware/CLI (ver 6.1).

**Warnings antes/después:** 229 → 229.

**Incidencias:** (1) El sub-paso 6.2 falló al compilar: `HardwareSerial` no
tiene `setTxTimeoutMs` en este core → investigación del core
(`HardwareSerial.cpp` → `uartWriteBuf` → `uart_write_bytes`) y
documentación de la premisa errónea del plan en `main.cpp` (commit solo de
comentario). (2) Los timestamps de `rpc_core` en el log de arranque cambiaron
(5020 → 3521 ms) tras 6.3 — esperado, es el ahorro del parpadeo bloqueante.

**Aceptación (plan §Fase 6):** build SUCCESS ✓; arranque OK ✓; ningún
`while(1)` silencioso en `failureMode` ✓ (loop de error con feedback tras 3
fallos); `updateBattery` sin `delay` ✓. CLI responsive: no verificable (sin
acceso a la CLI) — documentado.

**Siguiente fase:** Fase 7 — Robustez runtime II: pines LCD + I2C 400 kHz.
Recordar: antes de la Fase 8 hay que consultar al usuario las decisiones
D1-D4 (plan §4).

### Fase 7 — Robustez runtime II: pines LCD + I2C 400 kHz — COMPLETADA (17/12/2026)

**Objetivo:** fuente única de verdad para los pines del LCD y frecuencia I2C
correcta para la brújula. Dos sub-commits (7.1 pines LCD, 7.2 I2C), flasheo
+ captura de arranque tras cada uno.

**Verificación previa (paso 1 del plan):**
- **Croquis** (`docs/wiring_jc4880p443.html/.svg`): cubre SOLO JP1
  (periféricos externos: GPS 49/50, brújula RM3100 en 30/31 — etiquetados
  explícitamente "RM3100 SDA/SCL", servos 28/29, TLM 32/33, BEEP 51, LED 52)
  y alimentación; el panel LCD integrado NO aparece en el croquis.
- **Pines LCD**: fuente autoritativa = comentario de `target.h:6` (mapeo de
  la placa: "Avoid MIPI-DSI, GT911 I2C (7,8), Backlight (23), LCD_RST (5),
  SDMMC (39-44)") + los valores hardcoded vigentes en `st7701_lcd.cpp`
  (reset `GPIO_NUM_5`, backlight `GPIO_NUM_23`) que ya funcionaban. El
  cambio es **conserva-comportamiento** (mismos valores, ahora con fuente
  única) → riesgo ~0.
- **Brújula**: RM3100 confirmado (croquis + auditoría §5.9). Su user guide
  (verificado por búsqueda) lista soporte I2C **standard, fast, fast-plus y
  high-speed** → 400 kHz holgadamente soportado.

**Cambios:**

1. **`310788c` (7.1) — Pines LCD con fuente única de verdad:**
   - `include/pins_config.h`: `LCD_RST -1` → `5`, `LCD_LED -1` → `23`
     (con comentario de procedencia).
   - `src/lcd/st7701_lcd.cpp`: el constructor ya guardaba `_lcd_rst` pero
     NUNCA lo usaba — `panel_config.reset_gpio_num` ahora usa
     `(gpio_num_t)_lcd_rst` en vez del literal `GPIO_NUM_5` (valores
     negativos desactivan el reset hardware, convención esp_lcd). El
     backlight: `EXAMPLE_PIN_NUM_BK_LIGHT` pasa a ser `LCD_LED` en vez de
     `GPIO_NUM_23`; `BSP_LCD_BACKLIGHT` (replicaba el literal y no se usaba
     en ninguna parte — verificado con grep) eliminado. Añadido
     `#include "pins_config.h"`.
   - `main.cpp`: sin cambios — `st7701_lcd lcd(LCD_RST)` ya pasa el pin
     correcto automáticamente (paso 4 del plan).
2. **`9546257` (7.2) — Bus I2C de la brújula a 400 kHz:**
   - `src/drivers_esp32p4/bus_i2c_esp32p4.c:13`: `i2cFreqHz` pasa de 50000
     a `I2C_EXT_FREQ_HZ` (400000, `target.h:16`) — la define del target que
     la auditoría §5.9 señalaba como ignorada ahora se usa.
   - `i2cSetOverclock`: **decisión de interpretación documentada** — el plan
     dice "mantener i2cSetOverclock como conmutador runtime existente", pero
     su único llamador (`u360gts_init.c:88`) pasa `masterConfig.i2c_overclock`
     con **default 0** (`config.c:524`), y el estado "off" legacy (50 kHz)
     habría degradado el bus de nuevo, anulant el objetivo de la fase en
     silencio. Se conserva la función y su punto de llamada (compatibilidad
     de API) pero ya no degrada: ambos estados usan la frecuencia nominal.
     **Rollback** (si la brújula diera errores a 400 kHz): restaurar
     `i2cFreqHz = OverClock ? 400000 : 50000;` (comentario en el código).
   - El bus del táctil GT911 (`Wire`, GPIO 7/8, 100 kHz) es otro puerto
     físico (`I2C_NUM_0` vs `I2C_NUM_1`; auditoría línea 451: "dos stacks
     I2C paralelos, buses físicos distintos") → no se ve afectado.

**Tests:**
- T2: clean build SUCCESS (49 s).
- T3: **229 → 229 warnings** (sin cambios), 0 "multiple common". Evidencia:
  `docs/refactor/fase7-build.log`.
- T4: RAM 54.780 B (idéntica), flash 1.172.822 B (−2 B, shuffle de código),
  bin 1.202.032 B (idéntico).
- T5: flasqueo + arranque tras CADA sub-paso: log idéntico al baseline
  (359 chars). La ruta de init del panel (`ESP_ERROR_CHECK(esp_lcd_panel_
  reset/init)`) se completa sin abortos → evidencia indirecta de que el
  panel inicializa. Evidencia: `docs/refactor/fase7-boot.log`.
- T6: **parcial — requiere confirmación visual del usuario** (la pantalla y
  el rumbo solo son observables en el HUD físico; la CLI es inalcanzable):
  (a) la pantalla enciende y muestra el HUD; (b) el rumbo de brújula es
  coherente y estable al girar el tracker (a 400 kHz). Si (b) falla:
  rollback de una línea documentado en 7.2. La imagen flasheada ya incluye
  ambos cambios.
  **Actualización (confirmación del usuario):** (a) CONFIRMADO — "la
  pantalla muestra todo" (HUD completo tras 7.1/7.2). (b) DIFERIDA a la
  sesión de pruebas de hardware: en el momento del flasheo NO hay MAG
  conectado en la placa, así que el rumbo no es verificable. Procedimiento
  pendiente para cuando se empiece a probar hardware: (1) conectar MAG,
  (2) flashear la imagen actual (bus a 400 kHz), (3) girar el tracker y
  comprobar rumbo coherente y estable en el HUD. Si da errores: rollback de
  una línea documentado en el código de `i2cSetOverclock`
  (`bus_i2c_esp32p4.c`: restaurar `i2cFreqHz = OverClock ? 400000 : 50000;`
  y el default de `:13` a 50000 si se prefiere el estado previo completo).
  El probe de `sensorsAutodetect` durante este período (sin MAG) no se ve
  afectado: el bus a 400 kHz simplemente no encuentra dispositivos.

**Warnings antes/después:** 229 → 229.

**Incidencias:** (1) El build de 7.1 falló con
"invalid conversion from 'int' to 'gpio_num_t'" — `LCD_LED` (23, literal
entero) pasado a `gpio_set_level` en C++ no convierte implícitamente a enum;
corregido con cast `(gpio_num_t)` en el punto de uso. (2) El croquis no
cubre el panel LCD (solo JP1) — documentada la fuente alternativa
(target.h:6 + hardcoded vigentes funcionales).

**Aceptación (plan §Fase 7):** build SUCCESS ✓; LCD inicializa (ruta MIPI
completa, reset con pin del constructor) ✓ pendiente confirmación visual;
brújula a 400 kHz sin errores en el arranque ✓ (el probe de `sensorsAutodetect`
corre a 400 kHz y el boot completa) — pendiente confirmación de rumbo por
usuario; upload + arranque OK ✓.

**Siguiente fase:** Fase 8 — Decisiones MSP-RX y batería. **PREVIA OBLIGATORIA:
consultar al usuario las decisiones D1-D4 (plan §4) antes de ejecutar.**

### Decisiones previas de la Fase 8 (D1-D4) — CONFIRMADAS por el usuario (17/12/2026)

Consultadas tras completar la Fase 7 (plan §4). El usuario eligió las cuatro
opciones recomendadas:

- **D1 = (a) Quitar el monitoreo de batería:** eliminar las llamadas del lazo
  de control y dejar el módulo `sensors/battery.c` bajo `#ifdef
  BATTERY_MONITOR` (no definido por defecto). La Fase 6 ya quitó el
  `delay(40)`; `updateRSSI` se conserva (independiente del ADC stub — se
  verificará si también lee `adcGetChannel`, en cuyo caso queda inerte y se
  documenta).
- **D2 = (a) MSP solo-TX:** eliminar de `io/serial_msp.c` el código muerto de
  RX (`mspInit`, ambas versiones de `mspProcess`, `rxMsp*`, ~1.400-1.500
  líneas) y eliminar `rx/msp.c`; conservar `sendMspTelemetry` (TX vivo),
  `mspSetTelemetryPort`, `mspReleasePortIfAllocated` y `processOutCommand`;
  documentar la decisión en el código/docs.
- **D3 = (a) Eliminar los protocolos RX serial** (sbus/sumd/sumh/xbus/
  spektrum, ~1.450 líneas muertas — Fase 10). Git conserva la historia.
- **D4 = (a) Mantener todos los parsers RX del tracker** (MFD/FrSky/RVOSD/
  LTM/Crossfire/PITLab, ~4.900 líneas) — soporte completo; revisar si la
  flash se queda corta (hoy 89,5 % usada).

**Siguiente fase:** Fase 8 — Decisiones MSP-RX y batería (decisiones ya
tomadas; ejecutar según plan §Fase 8).

### Fase 8 — Decisiones MSP-RX y batería — COMPLETADA (17/12/2026)

Ejecutada con 3 sub-commits de código (8.1 MSP-RX en `serial_msp.c`, 8.2
`rx/msp.*`, 8.3 batería) más el commit de documentación/evidencias (8.4).
Decisiones D1-D4 ya confirmadas por el usuario (sección anterior): las cuatro
en opción recomendada.

**Commits:**
- `88bcc0f` — 8.1: cadena RX muerta de `serial_msp.c` fuera (MSP solo-TX).
- `ac127f3` — 8.2: `rx/msp.c` + `rx/msp.h` eliminados.
- `5ba6b9f` — 8.3: monitoreo de batería bajo `#ifdef BATTERY_MONITOR`.
- (siguiente) — 8.4: documentación, evidencias y tag `fase-8-fin`.

**Cambios:**

1. **8.1 — `io/serial_msp.c` solo-TX (decisión D2a):** eliminada la cadena RX
   muerta (~692 líneas; el fichero pasa de 1.959 a 1.265): `mspInit`, ambas
   versiones de `mspProcess`, `processInCommand`, `mspProcessReceivedCommand`,
   `mspProcessReceivedData`, `headSerialError`, `read16`/`read32`,
   `findBoxByPermenantId` y los `rxMsp*`; eliminadas `motor_disarmed` e
   `isRebootScheduled`; quitado el `#include "rx/msp.h"`; limpiadas las
   declaraciones muertas de `serial_msp.h`; eliminadas las llamadas
   comentadas a `mspProcess()` de `io/serial.c` (`handleSerial` queda effectively
   como estaba: rama CLI + nota de la decisión). **Verificación previa
   (re-confirmation exigida por el plan):** `nm firmware.elf` + grep en todo
   el árbol — ninguno de los símbolos eliminados tenía llamador vivo; las
   rutas de entrada (`SERIAL_RX` en `serial.c`, `rx_process` en `rx.c`) ya
   estaban comentadas o muertas. **Conservados** (exigencia del plan):
   `sendMspTelemetry` (TX vivo), `mspSetTelemetryPort`,
   `mspReleasePortIfAllocated`, `processOutCommand`. También se conservan
   `mspAllocateSerialPorts` + `extern trackerSerial` porque
   `blackbox/blackbox_io.c:590` aún los referencia (blackbox es subsistema
   muerto gc'd del ELF, se retirará en fase posterior; quitarlos ahora
   arriesgaría un error de enlace). Cabecera de `serial_msp.c` documenta la
   decisión con cita a la auditoría §5.15.
2. **8.2 — `rx/msp.c` + `rx/msp.h` eliminados (decisión D2a):** 73 líneas de
   RX MSP (símbolos `rxMsp*` ya ausentes del ELF). Includes de
   `rx/msp.h` quitados de `rx/rx.c`, `blackbox/blackbox.c`,
   `blackbox/blackbox_io.c` y `telemetry/smartport.c` (ninguno usaba las
   declaraciones del header); eliminado el prototipo suelto de `rxMspInit` en
   `rx.c`; los dos bloques comentados que referenciaban `rxMspInit`/
   `rxMspFrameComplete` sustituidos por notas de la decisión — el código vivo
   interleaved (`rxRefreshRate`/`rxPwmInit` e `isPPMDataBeingReceived`) queda
   intacto y el bloque PARALLEL_PWM comentado (ajeno a MSP) no se toca.
3. **8.3 — batería bajo `#ifdef BATTERY_MONITOR` (decisión D1a):** el cuerpo
   del monitoreo en `sensors/battery.c` (`updateBatteryVoltage`,
   `updateBattery`, defines `VBATTERY_STABLE_DELAY`/`VBATT_HYSTERESIS` y los
   estáticos de uso exclusivo `lowpassFilter`/`batteryStabiliseDueMs` —
   movidos dentro del guard para no generar warnings "defined but not
   used") queda tras `#ifdef BATTERY_MONITOR` (no definido). `#else`: stub
   no-op de `updateBattery` — opción explícita del plan ("dejar stubs que no
   bloqueen"), por lo que `updateBatteryStatus` (`tracker/main.c:862`) y el
   lazo no requieren cambios ni gates adicionales. **`batteryInit` sigue
   activo:** `batteryConfig` queda válido y las globales
   `vbat`/`amperage`/`mAhDrawn`/`batteryCellCount` NO se gatean porque las
   consumen lectores vivos: MSP_ANALOG (`serial_msp.c`), `io/display.c`
   (página de batería), `serial_cli.c`, `frsky.c`, `hott.c`, `ledstrip.c`.
4. **`updateRSSI` conservado (paso 3 del plan D1a):** vive en `rx/rx.c`, no
   en `battery.c`. `updateRSSIPWM` lee `rcData` (independiente del ADC);
   `updateRSSIADC` ya estaba inerte bajo `#ifndef USE_ADC` (`USE_ADC` no se
   define en este target) — documentado, sin cambios necesarios.

**Tests:**
- T1 (grep/nm): las únicas referencias supervivientes a `mspInit`/
  `mspProcess`/`rxMsp*`/`processInCommand`/`headSerialError`/
  `findBoxByPermenantId` son comentarios que documentan la decisión
  (`serial.c:407`, `serial_msp.c:19-21`, `serial_msp.h:27`, `rx.c:330`);
  cero `#include "rx/msp.h"`; `rx/msp.c`+`rx/msp.h` borrados;
  `BATTERY_MONITOR` NO definido en `platformio.ini`.
- T2: clean build SUCCESS en 48,0 s; tras el comentario final de cabecera,
  rebuild incremental SUCCESS en 11,7 s (métricas idénticas).
- T3: **229 → 229 warnings** (sin cambios). Desglose: 192
  `command-line option '-Wno-*'` (→ Fase 11) + 30
  `-Waddress-of-packed-member` MAVLink generado (→ Fase 12) + 7 restantes
  (3 `redefined` → Fase 14; 2 `-Wvolatile` + 2 `-Wdiscarded-qualifiers` →
  Fase 11). "multiple common"/"multiple definition"/"implicit declaration":
  **0**. Ningún warning nuevo en los ficheros de la fase (`serial_msp.c`,
  `rx.c`, `battery.c`, `serial.c`, blackbox, smartport): los 6 avisos
  "battery" del log son del header generado `mavlink_msg_battery_status.h`
  (preexistentes). Evidencia: `docs/refactor/fase8-build.log`.
- T4: RAM 16,7 % (54.612 B, **−168 B** desde Fase 6/7: −16 B en 8.1, −152 B
  en 8.3); flash 89,3 % (1.170.470 B, **−2.352 B**: −546 B en 8.1, −1.806 B
  en 8.3, 8.2 sin cambio); `firmware.bin` 1.199.680 B (**−2.352 B**). La
  reducción la explica código real que antes vivía en el binario: `updateBattery`
  era vivo (llamada vía `updateBatteryStatus`) y pasa a no-op stub en 8.3; en
  8.1 parte de lo eliminado tampoco estaba gc'd (el RX de `rx/msp.c` sí lo
  estaba: 8.2 no cambió métricas). Desglose exacto por sub-elemento no
  reconstruido (mismo criterio que Fase 4). Ninguna métrica crece.
- T5: flasqueo SUCCESS en 36,4 s (1.199.680 B escritos, hash verificado —
  coincide con `firmware.bin`); tras el hard reset, arranque completo con las
  7 líneas del baseline (las 5 esperadas del plan §3.3 + las 2 de ruido
  benigno del coprocesador P4, timestamp `rpc_core` 3520 ms como desde
  Fase 6). Evidencia: `docs/refactor/fase8-boot.log`.
- T6: TX de telemetría MSP intacto (verificado estáticamente:
  `sendMspTelemetry` y su ruta de puertos no se tocaron); HUD sin crash por
  batería (`updateBattery` es no-op; la página de batería del display lee
  `vbat` = 0, igual que hoy en la práctica porque FEATURE_VBAT no está
  activo); CLI no verificable (TCP 23 inalcanzable desde la máquina de
  desarrollo). Validación hardware pendiente junto con T6(b) de Fase 7.

**Warnings antes/después:** 229 → 229.

**Incidencias:** (1) La cita de auditoría del comentario de cabecera de
`serial_msp.c` se escribió como §5.14 y se corrigió a §5.15 (§5.14 es
batería, §5.15 es MSP-RX) antes del commit de cierre. (2) El primer intento
de flasqueo de la fase quedó huérfano por un reinicio de sesión (esptool
esperando sync, matado a mano); el relanzamiento falló con
`UnicodeEncodeError` (codepage cp1252 al imprimir por pipe) → se resolvó con
`PYTHONIOENCODING=utf-8` + `chcp 65001`; upload SUCCESS en 36,4 s. **Para
fases futuras: flashear siempre con esas dos variables de codificación.**
(3) Abrir COM49 con DTR/RTS assertados resetea el P4 hacia el modo download
(sin salida de arranque; solo se ve el banner del coprocesador C6
"Build:Jul 10 2024", que no es del firmware u360gts — no hay esa cadena en
`src/`); un `esptool --after hard-reset` lo deja arrancando con normalidad.
Artefacto del método de captura, no una regresión.

**Aceptación (plan §Fase 8):** build SUCCESS ✓; decisiones D1/D2 aplicadas y
documentadas ✓ (código + esta entrada); upload + arranque OK ✓; TX de
telemetría intacto ✓ (estáticamente; validación hardware pendiente).

**Siguiente fase:** Fase 9 — Código muerto del núcleo (tracker/, flight/,
common/). Recordatorio del plan: re-verificar `GPS_set_next_wp` (la llamada
viva señalada estaba en `serial_msp.c:1595`, zona tocada en 8.1).

### Fase 9 — Código muerto del núcleo (tracker/, flight/, common/) — COMPLETADA (17/12/2026)

Ejecutada con 7 sub-commits de código (9.1-9.7, uno por paso/grupo del plan)
más el commit de documentación/evidencias (9.8). Regla de la fase cumplida:
**ningún fichero se borró sin grep previo de referencias vivas**, y cada
sub-commit es revertible de forma independiente. Total: 41 ficheros,
+22/−1373 líneas (neto −1351).

**Commits:**
- `3523ca7` — 9.1: ficheros vacíos del tracker fuera + includes de config.
- `f9f7060` — 9.2: `hott.cpp`, `gtune.c/h`, `colorconversion.c/h`.
- `70af52d` — 9.3: recorte de `altitudehold.c/h` a la superficie viva.
- `ce819f9` — 9.4: funciones muertas de `flight/` (mixer/navigation).
- `37bd08d` — 9.5: macros TIME_SECTION de `debug.h`/`debug.c`.
- `788a181` — 9.6: `build_config` conservado + `calculateThrottleStatus`.
- `ebb630e` — 9.7: bloques de código comentado (rx/mavlink).
- (siguiente) — 9.8: documentación, evidencias y tag `fase-9-fin`.

**Cambios:**

1. **9.1 (paso 1):** borrados 6 ficheros tracker vacíos (`gps.c`, `compass.c`,
   `compass.h`, `frsky.h`, `servos.h`, `config.h`); 11 `#include "config.h"`
   desnudos → `"config/config.h"`; 5 includes explícitos de ficheros borrados
   retirados (imu.c, sensors/compass.c, main.c); `config/config.h` hecho
   autocontenido (+`<stdint.h>`/`<stdbool.h>` — los parsers fallaban con
   "unknown type name 'uint8_t'"; se invocó el "el build decide" del plan).
   Desviaciones anotadas en el commit: el plan decía 10 includes, había 11.
2. **9.2 (pasos 2, 3, 6):** `tracker/hott.cpp` (cuerpo íntegro bajo
   `#ifdef HOTT` nunca definido; mina de redefiniciones de `encodeTargetData`/
   `getTarget*` señalada por la auditoría; no existe `hott.h`); `flight/gtune.c`
   + `gtune.h` (cuerpo bajo `#ifdef GTUNE`; `init_Gtune` sin llamadores,
   `calculate_Gtune` solo bajo GTUNE; include retirado de `pid.c:45`; los
   bloques `#ifdef GTUNE` de pid.c/config.c se dejan como limpieza futura);
   `common/colorconversion.c` + `.h` (`hsvToRgb24` sin llamadores; los tipos
   `hsvColor_t`/`rgbColor24bpp_t` que usan otros ficheros vienen de
   `common/color.h`). −468 líneas.
3. **9.3 (paso 4):** `altitudehold.c` 336→76 líneas. La opción "borrar el
   fichero" del plan no aplicaba (referencias vivas a la superficie mínima):
   se aplicó la alternativa "dejarlo con los globales mínimos". Eliminado el
   bloque `BARO||SONAR` completo (nunca se compiló) y los globales de uso
   exclusivo del bloque (`setVelocity`, `velocityControl`, `errorVelocityI`,
   `altHoldThrottleAdjustment` — verificado sin usos externos). Conservados:
   `AltHold` y `vario` (leídos por `serial_msp.c:991` y `:804`) y
   `configureAltitudeHold` (llamada viva desde `config.c:941`). `altitudehold.h`
   recortado (4 declaraciones muertas fuera). −274 líneas.
4. **9.4 (paso 5):** `navigation.c` 736→617 y `mixer.c` 907→597. Re-verificación
   nm+grep previa (el plan pedía re-confirmar `GPS_set_next_wp` tras la fase 8):
   `GPS_reset_nav`, `updateGpsStateForHomeAndHoldMode`,
   `updateGpsWaypointsAndMode` sin llamadores (nm: ausentes del ELF);
   `GPS_set_next_wp` huérfano (sus llamadores :678/:702 estaban dentro de
   `updateGpsWaypointsAndMode`; la llamada de `serial_msp.c:1595` cayó en 8.1)
   → eliminada también, con los estáticos huérfanos `posholdPID[2]` y
   `nav_rated[2]`. En mixer.c, cascada exclusiva documentada como desviación:
   `mixTable`, `servoMixer` (+guarda vacía), bloque `USE_SERVOS` completo
   (`forwardAuxChannelsToServos` —su único llamador estaba comentado dentro de
   `writeServos`—, `updateGimbalServos`, `writeServos`) y
   `determineServoMiddleOrForwardFromChannel`. Conservados tras verificación:
   `GPS_angle` (lo leen `pid.c:144/258/395` y `display.c:1042`), `servoDirection`
   (llamador vivo `serial_cli.c:1819` bajo `USE_CLI`), `nav`/`heading`
   (vivos), `check_missed_wp`, `GPS_distance_cm_bearing`, `GPS_calc_location_error`,
   `GPS_calc_longitude_scaling`, `loadCustomServoMixer`/`currentServoMixer`/
   `useServo`/`servoConf` (usos vivos). Cabeceras `navigation.h` (4) y `mixer.h`
   (2) limpiadas. −435 líneas.
5. **9.5 (paso 7):** `TIME_SECTION_BEGIN/END`, `DEBUG_SECTION_TIMES` y
   `sectionTimes[2][4]` fuera (cero usuarios fuera de debug.h/c; la rama `#else`
   era inalcanzable). Conservados `debug[0..3]` (los leen `display.c:1049/1184`
   y `serial_msp.c:1008-1014`). −26 líneas.
6. **9.6 (pasos 8-9):** `build_config.c/h` **conservados** — la condición del
   plan no se cumple (30 includers de `build_config.h`, `UNUSED(` 54 usos, y
   `build_config.c` ejecuta asserts de compilación motores/servos).
   `calculateThrottleStatus` (rc_controls.c) eliminada: cuerpo íntegramente
   comentado, sin `return` (devolvía indeterminado, oculto por
   `-Wno-return-type`). Sus 3 llamadas (el plan listaba 2; `frsky.c` no estaba
   y su referencia habría roto el enlace): `failsafe.c:188` (bloque if fuera —
   la comparación se evaluaba contra un valor indeterminado; `throttleLowPeriod`
   conserva sus rutas deterministas :61/:217/:275), `battery.c:226` y
   `frsky.c:201` (resultado usado solo dentro de `/*...*/` → variable muerta;
   cero cambio de comportamiento). Declaración de `rc_controls.h:151` fuera.
   Residuo anotado: `deadband3dThrottle` (failsafe.c:54/:82) queda write-only.
   −21 líneas.
7. **9.7 (paso 10):** `rx/rx.c` — fragmento puro-comentario del handling PWM
   fuera (auditoría 337-362 → numeración actual 337-345; el fragmento MSP ya
   fue reemplazado en fase 8 por la nota de :330; el handling PPM vivo intacto;
   el bloque `SERIAL_RX` con FEATURE_RX_SERIAL comentado es alcance de fase 10).
   `telemetry/mavlink.c` — 10 líneas de comentario fuera (descripciones de
   parámetros y llamadas alternativas de los cinco `sendMavlink*`). NOTA: el
   rango "106-110" de la auditoría incluye la línea VIVA 109
   (`mavlink_msg_global_position_int_pack`) — se borró solo lo comentado puro,
   verificado por script que las 5 llamadas vivas siguen en el fichero.
   `tracker/TinyGPS.c` **sin acción**: el ítem 59-61 (centinelas
   `GPS_INVALID_F_*` comentados) ya se resolvió en fase 3 (valores restaurados
   como código vivo); el ítem "80-82" no casa con código comentado en ninguna
   revisión (en el base son líneas vivas de `TinyGPS_encode`) — discrepancia de
   la auditoría. Residuos anotados: bloque `/*void sendBatteryVoltage() {...*/`
   de mavlink.c y `rc_controls.c:94-100` (listados en auditoría, fuera del
   alcance textual del paso 10). −19 líneas.

**Tests:**
- T1 (grep): cero referencias vivas a los símbolos eliminados (stubs HOTT,
  `init_Gtune`/`calculate_Gtune`, `hsvToRgb24`, `applyAltHold`/
  `updateAltHoldState`/`updateSonarAltHoldState`/
  `altitudeHoldGetEstimatedAltitude`/`calculateAltHoldThrottleAdjustment`,
  `mixTable`/`writeServos`/`servoMixer`/`updateGimbalServos`/
  `forwardAuxChannelsToServos`/`determineServoMiddleOrForwardFromChannel`,
  `GPS_reset_nav`/`GPS_set_next_wp`/`updateGps*`, `posholdPID`/`nav_rated`,
  `TIME_SECTION_*`/`sectionTimes`, `calculateThrottleStatus`). Los
  supervivientes son nombres distintos (`posholdPID_PARAM`, `customServoMixer`,
  `servoMixers`, `loadCustomServoMixer`) o comentarios que documentan decisiones.
- T2: build SUCCESS tras cada sub-commit (9.1: 32,5 s; 9.2: 46,4 s; 9.3: 14,5 s;
  9.4: 16,1 s; 9.5+9.6: 11,4 s; 9.7: 14,0 s). Repo compilable en todo momento.
- T3: clean build SUCCESS en 46,2 s. **229 → 225 warnings (−4, todo explicado):**
  la diferencia son 4 `command-line option '-Wno-*'` de cc1plus que emitía
  `hott.cpp` (único TU C++ eliminado; estos avisos se emiten por TU para las
  opciones -Wno inválidas en C++). Los 37 warnings de código reales son
  idénticos (192+30+7 → 188+30+7; la única diferencia aparente en el diff es
  el wrapping de línea del mismo `esp32-hal-spi.c:582`). "multiple common"/
  "multiple definition"/"implicit declaration": **0**. Ningún warning nuevo en
  los ficheros de la fase. Evidencia: `docs/refactor/fase9-build.log`.
- T4: RAM 16,7 % (54.596 B, **−16 B**: −8 en 9.4 por los estáticos
  `posholdPID`/`nav_rated`, −8 en 9.5+9.6); flash 89,3 % (1.170.426 B,
  **−44 B**: −10 en 9.4, −34 en 9.6 — `calculateThrottleStatus` sí estaba
  enlazada en el ELF); `firmware.bin` 1.199.632 B (**−48 B**). 9.1/9.2/9.3/9.7
  sin cambio de métricas (peso muerto solo de fuente o nunca compilado).
  Ninguna métrica crece.
- T5: flasqueo SUCCESS en 37,1 s (1.199.632 B escritos, hash verificado —
  coincide con `firmware.bin`). Captura de arranque con RTS-only assertado en
  COM49 (variante de com_listen que evita el modo download de DTR+RTS ambos):
  reset `rst:0x17 (CHIP_USB_UART_RESET)`, boot `SPI_FAST_FLASH_BOOT`, y las 7
  líneas esperadas (las 5 del plan §3.3 + las 2 de ruido benigno del
  coprocesador; timestamp `rpc_core` 3520 ms como desde Fase 6). Evidencia:
  `docs/refactor/fase9-boot.log`.
- T6: verificación estática — HUD lee `debug[0..3]` (intactos), `GPS_angle`
  (conservado), CLI/MSP sin cambios funcionales; `failsafe` conserva sus rutas
  deterministas de `throttleLowPeriod`. Validación hardware pendiente junto con
  T6(b) de Fase 7 (rumbo brújula a 400 kHz, necesita MAG conectado).

**Warnings antes/después:** 229 → 225 (−4 explicados; 0 nuevos).

**Incidencias:** (1) `Select-Object -First` en el pipeline de build mató a
`pio run` a mitad (exit 1 artefacto) → captura completa con `Out-String` y
filtro posterior. (2) La primera versión del script de 9.4 tenía un bug (M23
borraba también el `#endif` de la guarda USE_SERVOS) — detectado en revisión
previa a la ejecución y corregido; ningún fichero se modificó con el bug.
(3) El rango de auditoría "mavlink.c:106-110" incluye una línea viva —
resuelto por contenido (solo comentario puro) + verificación script de las
llamadas vivas. (4) "TinyGPS.c:80-82" de la auditoría no corresponde a código
comentado en ninguna revisión — documentado, sin acción. (5) La captura de
arranque DTR+RTS-ambos (procedimiento antiguo) vuelve a confirmar el modo
download; el método RTS-only es el estable.

**Aceptación (plan §Fase 9):** build SUCCESS ✓; ficheros/funciones muertos
eliminados ✓ (10 pasos del plan ejecutados; 2 verificados "sin acción"
documentados); upload + arranque OK ✓; HUD/CLI/brújula/GPS: verificación
estática ✓ + hardware pendiente.

**Siguiente fase:** Fase 10 — Código muerto de I/O/sensores/RX (decisión D3:
protocolos RX serial sbus/sumd/sumh/xbus/spektrum, ~1.450 líneas).

### Fase 10 — Código muerto de I/O/sensores/RX — COMPLETADA (17/12/2026)

Ejecutada con 8 sub-commits de código (10.1-10.8, uno por paso/grupo del
plan) más el commit de documentación/evidencias. Regla de la fase (riesgo
ALTO): grep+nm antes de cada borrado y sub-commits por grupo para que cada
parte sea revertible de forma independiente. Total: 49 ficheros,
+25/−7118 líneas (neto −7093).

**Commits:**
- `25770b1` — 10.1: subsistema blackbox.
- `1637291` — 10.2: subsistema ledstrip/ws2811.
- `22189de` — 10.3: subsistemas serial_1wire + flashfs.
- `d358f8d` — 10.4: subsistema sonar + recorte de barometer.
- `553ce03` — 10.5: pipeline RX serial + superficie muerta de rx.c
  (decisión D3=a).
- `7c83f3a` — 10.6: statusindicator (warningLed).
- `57f88b0` — 10.7: bloques `#if 0` y comentados de display.c.
- `01021d8` — 10.8: ramas de boards muertos en config.c.
- (siguiente) — documentación, evidencias y tag `fase-10-fin`.

**Cambios:**

1. **10.1 (paso 1):** borrado `blackbox/` completo (5 ficheros:
   `blackbox.c/h`, `blackbox_io.c/h`, `blackbox_fielddefs.h`; −2446) e
   includes fuera. Eliminados `mspAllocateSerialPorts` + `extern
   trackerSerial` (su único llamador era `blackbox_io.c`). Conservados:
   `resetMspPort`, `FEATURE_BLACKBOX`, `blackbox_baudrateIndex`, `BOXBLACKBOX`
   (infraestructura de configuración serial) y los bloques `#ifdef BLACKBOX`
   inactivos de pid.c/serial_cli.c/config.c (nunca compilaron; mismo criterio
   que fase 9: limpieza futura).
2. **10.2 (paso 2):** borrados `io/ledstrip.c/h` +
   `drivers/light_ws2811strip.h` (−1213); includes fuera de 7 ficheros.
   Conservados los defines `MSP_LED_*`/`MSP_DATAFLASH_*`/`MSP_SET_1WIRE`
   como constantes numeradas del protocolo MSP y
   `FEATURE_LED_STRIP`/`useLEDStrip`/`NVIC_PRIO_WS2811_DMA` para fase 13.
   `drivers/light_led.h` se conserva: 12 consumidores vivos.
3. **10.3 (paso 3):** borrados `io/serial_1wire.c/h` + `io/flashfs.c/h`
   (911 líneas). Fuera el bloque de comentario del cmdTable de serial_cli
   (:265-272); fuera el bloque CLI de flashfs dentro de un comentario largo
   conservando su cerrador `#endif*/`; `serializeDataflashSummaryReply`
   colapsado a rama cero. +2/−1096.
4. **10.4 (paso 4):** borrados `sensors/sonar.c/h` +
   `drivers/sonar_hcsr04.h`. `barometer.c` 180→39 y `barometer.h` 49→35 a la
   superficie BaroAlt-only (lectores vivos: frsky.c/smartport.c); fuera
   `baro`/`calibratingB`/`baroPressure`/`baroTemperature`. Conservada la
   enum `SENSOR_SONAR` (viva en serial_msp.c:634); macro muerta
   `CALIBRATING_BARO_CYCLES` conservada (residuo anotado). Casos
   `MSP_ALTITUDE`/`MSP_SONAR_ALTITUDE` colapsados a `serialize32(0)`
   (casos vivos, valor cero). +9/−383.
5. **10.5 (paso 5, decisión D3=a):** fuera 10 ficheros de protocolos RX
   serial (`rx/sbus`, `rx/spektrum`, `rx/sumd`, `rx/sumh`, `rx/xbus` en .c/.h;
   ~1.238 líneas). `rx.c` 605→212: pipeline muerto + helpers + estado fuera;
   superficie viva conservada (`rxInit`, `rxPwmInit`, `ppmRead`,
   `useRxConfig`, `resetAllRxChannelRangeConfigurations`, `parseRcChannels`,
   `suspendRxSignal`/`resumeRxSignal`, superficie RSSI, `nullReadRawRC`,
   `rcReadRawFunc`, `rcData`). `rx.h`: enums, constantes `PARALLEL_PWM` y
   declaraciones muertas fuera; **conservadas con comentario** las
   declaraciones de `rxIsReceivingSignal`/`rxAreFlightChannelsValid` (las
   únicas referencias restantes viven en cadenas muertas de rc_controls.c —
   fase 13). Fuera `pwmReadRawRC` de pwm.c; 7 declaraciones muertas de
   pwm_rx.h; los 4 stubs PPM de fase 5 de pwm_esp32p4.c (los vivos
   `ppmRead`/`pwmRxInit` se quedan); `updateRxStatus` fuera de display.c;
   include de `rx/spektrum.h` fuera de serial_cli.c + math.c. Conservados:
   `MAX_AUX_CHANNEL_COUNT` (serial_cli.c), `PWM_RANGE_ZERO`/`PWM_RANGE_MIDDLE`
   (fase 13), `DEFAULT_SERVO_*` (config.c/mixer.c), campos `serialrx_provider`/
   `spektrum_sat_bind` de rxConfig (config persistida, serializada por MSP y
   referenciada por CLI). Residuo anotado: `suspendRxSignalUntil`/
   `skipRxSamples` quedan write-only (fase 13). +10/−1701.
6. **10.6 (paso 6):** borrados `io/statusindicator.c/h` (−122). Fuera las 6
   llamadas no-op de beeper.c (`beeperSilence`/`beeperUpdate`) + include;
   fuera el include vestigial de gyro.c. Las macros `LED0_*`/`LED1_*` de
   light_led.h se conservan (usuarios vivos: io/gps.c, compass_hmc5883l.c,
   sensors/compass.c, tracker/main.c). Ver incidentes (1): la premisa del
   plan era parcialmente falsa pero el efecto funcional era cero.
7. **10.7 (paso 7):** display.c (−52): fuera el bloque `#if 0` de
   `fillScreenWithCharacters`, el bloque `#if 0` de debug[0..3] (dentro de la
   página GPS), el callsite comentado `/*if (!armedState) {...}*/` y la
   definición comentada de `updateFailsafeStatus` (su único callsite era ese
   bloque). El fichero se conserva: `updateDisplay` está vivo (lo llaman
   tracker/main.c:504 e io/gps.c:1063); la limpieza profunda queda como
   trabajo futuro documentado (FEATURE_DISPLAY apagado en runtime, auditoría
   §6.2).
8. **10.8 (paso 8):** config.c (−105; fichero cp1252 — round-trip
   ISO-8859-1 con aserciones de contenido por índice y unicidad de
   marcadores antes de borrar). Fuera ramas con macros no definidas en todo
   el repo: bloque CJMCU/SPARKY/COLIBRI_RACE/MOTOLAB y
   BOARD_HAS_VOLTAGE_DIVIDER (cuerpos solo-comentados), rama COLIBRI_RACE
   (activaba FEATURE_LED_STRIP/FEATURE_FAILSAFE inexistentes) y
   ALIENWII32+ALIENWIIF3 (activaba FEATURE_RX_SERIAL —pipeline eliminado en
   10.5— y 8 customMotorMixer). Conservadas las estructuras CC3D y
   BRUSHED_MOTORS: son if/else con `#else` vivo (defaults de mixerMode/
   motor_pwm_rate de este target), no ramas muertas. `pid.c:315`
   (`#ifdef ALIENWII32`) queda fuera del alcance de este paso; anotado para
   fase 13. Cambio de comportamiento: cero (las ramas nunca compilaron).

**Tests:**
- T1 (grep+nm por grupo): cero referencias vivas antes de cada borrado
  (`blackbox*`/`mspAllocateSerialPorts`, `ledstrip`/`ws2811`,
  `serial_1wire`/`flashfs`, `sonar`/`baro*`, protocolos RX, `warningLed*`,
  `updateRxStatus`, macros de boards). Caveats de nm documentados en los
  commits: cadenas muertas gc-sectioned sin errores de enlace.
- T2: build SUCCESS tras cada sub-commit (10.5: 45,3 s; 10.6: 45,1 s;
  10.7: 13,3 s; 10.8: 13,4 s; 10.1-10.4 verificados en su momento). Repo
  compilable en todo momento.
- T3: clean build SUCCESS en 44,9 s. **225 → 225 warnings (Δ0)**: 188
  command-line `-Wno-*` + 37 de código real (idénticos desde fase 4, mismos
  ficheros). "multiple common"/"multiple definition"/"implicit declaration":
  **0**. Ningún warning nuevo en ficheros tocados por la fase. Evidencia:
  `docs/refactor/fase10-build.log`.
- T4: RAM 16,6 % (54.516 B, **−80**: −72 en 10.5 — `rcInvalidPulsPeriod`
  18×uint32 que nadie leía — y −8 en 10.6); flash 89,3 % (1.170.256 B,
  **−170**: −110 en 10.5, −60 en 10.6); `firmware.bin` 1.199.472 B
  (**−160**). 10.1-10.4/10.7/10.8 sin cambio de métricas (peso muerto solo
  de fuente o nunca compilado). Ninguna métrica crece.
- T5: flasqueo SUCCESS en 36,6 s (1.199.472 B escritos, hash verificado).
  Captura de arranque RTS-only en COM49: reset `rst:0x17
  (CHIP_USB_UART_RESET)`, boot `SPI_FAST_FLASH_BOOT` y todas las líneas
  esperadas (las 5 del plan §3.3 + las 2 de ruido benigno del coprocesador;
  timestamp `rpc_core` 3520 ms igual que en fase 6/9). Evidencia:
  `docs/refactor/fase10-boot.log`.
- T6: verificación estática — superficie RX viva intacta (rxInit/rxPwmInit/
  ppmRead/parseRcChannels…), `updateDisplay` intacto, servos y CLI/MSP sin
  cambios funcionales (casos MSP colapsados a cero siguen vivos).
  Validación hardware pendiente junto con T6(b) de Fase 7 (rumbo brújula a
  400 kHz, necesita MAG conectado).

**Warnings antes/después:** 225 → 225 (Δ0, ninguno nuevo).

**Incidencias:** (1) La premisa del paso 6 del plan ("warningLed* no está
enlazado") era parcialmente falsa: nm muestra `warningLedEnable/
Disable/Refresh` enlazados (los llamaba beeper.c). Resolución: LED1 no está
definido en este target (tracker/main.c:686 lo documenta) → las macros
`LED1_*` son no-op → la cadena entera carece de efecto observable; se
eliminó según la intención del plan. (2) Desplazamientos de numeración
entre la auditoría y el estado actual (p. ej. display.c −12 tras eliminar
`updateRxStatus` en 10.5): remapeados antes de cada paso. (3) config.c es
cp1252: edición vía round-trip ISO-8859-1 con aserciones de contenido por
índice y unicidad de marcadores antes de borrar.

**Aceptación (plan §Fase 10):** build SUCCESS ✓; ~4.000+ líneas eliminadas:
**−7.093 neto** (umbral superado en un 77 %) ✓; upload + arranque OK ✓;
T6 funcional (GPS/brújula/HUD/CLI/servos): verificación estática ✓ +
hardware pendiente.

**Siguiente fase:** Fase 11 - Higiene de build (retirar los 9 flags
`-Wno-*` de platformio.ini:22-30).

### Fase 11 — Higiene de build: retirar los 9 flags `-Wno-*` — COMPLETADA (17/12/2026)

Ejecutada en 7 sub-ciclos (un commit por flag/grupo), cada sub-ciclo
verificado con build (T2) y con tests de hardware (T5) tras los
sub-ciclos 3-4 y al cierre de fase. Método del plan: retirar un flag →
compilar → clasificar → corregir de raíz (sin supresiones) → recompilar
hasta 0 de esa clase. Las clases no activas por defecto en GCC (format,
unused-\*, sign-compare, pointer-sign) se verificaron con la forma
positiva como herramienta temporal de enumeración, retirada del estado
final de cada sub-ciclo (el plan retira flags, no añade).

**Commits:**
- `ae50ff4` — 11.1: `-Wno-implicit-function-declaration` (22 llamadas sin
  declaración corregidas; GCC 14 trata esta clase como ERROR por defecto).
- `f01da0e` — 11.2: `-Wno-return-type` (0 diagnósticos: clase ya limpia
  en fases 3/10).
- `c046063` — 11.3: `-Wno-format` (2 bugs reales de formato corregidos).
- `e669e2d` — 11.4: `-Wno-unused-variable`/`-Wno-unused-but-set-variable`
  (14 warnings corregidos).
- `357f697` — 11.5: `-Wno-sign-compare` (0 diagnósticos; clase verificada
  limpia con test de control en el toolchain).
- `f5481a8` — 11.6: `-Wno-pointer-sign` (2 corregidos + overflow de
  `get_datetime`).
- `1732ac8` — 11.7: `-Wno-incompatible-pointer-types`/`-Wno-int-conversion`
  (7 errores corregidos; GCC 14 trata ambas clases como ERROR).
- (siguiente) — documentación, evidencias y tag `fase-11-fin`.

**Trayectoria de warnings:** 225 (fase-10-fin) → 178 (11.1) → 178 → 178 →
178 → 178 → 131 (11.6) → **37** (11.7). CLI: 141 → 0 (los avisos
"valid for C/ObjC but not for C++" desaparecieron con los flags). Total
respecto del baseline: 521 → 37 (−93 %). Los 37 restantes son ajenos a
las 9 clases de la fase: MAVLink generado packed-member (~30; no se
añadió `-Wno-address-of-packed-member` porque no fue necesario — el plan
lo admite solo "si fuera necesario"), Arduino.h redefiniciones (3),
typeconversion.c discarded-qualifiers (1), wifi_manager.cpp volatile (3).

**Detalle por sub-ciclo:**

1. **11.1:** GCC 14 hace de implicit-function-declaration ERROR por
   defecto; las 22 llamadas se enumeraron con un temporal
   `-Wno-error=implicit-function-declaration` (retirado antes de
   commitear). Fixes de raíz: decl de `cliEnter` en serial_cli.h; include
   de `drivers/pwm_output.h` en serial_cli.c/main.c (`pwmWriteServo`);
   forward-decl de `gpsstrcmp` en TinyGPS.c; 8 decls
   `*_encodeTargetData` en tracker/telemetry.h; decl de `TinyGPS_stats`
   en TinyGPS.h; `millis()` vía platform.h + drivers/system.h (TinyGPS.c,
   gps_estimation.c, protocol_detection.c). Warnings 225→178 (−47 CLI;
   37 reales, 0 nuevos).
2. **11.2:** 0 diagnósticos (la clase ya estaba limpia: `f_hdop` arreglada
   en fase 3, `isRxDataDriven` eliminada en fase 10). 178 sin cambios.
3. **11.3:** `-Wformat` no está activa por defecto (requiere -Wall): el
   retiro es un no-op; se usó como herramienta temporal y solo dio 4
   artefactos de nanoprintf.h (header vendorizado: common/printf.h
   redirige `printf`→`tfp_printf` y corrompe el atributo
   `format(printf,...)`). Los 2 bugs reales los encontró la lectura de
   código (auditoría): el `%` colgante de `cliRssi` (serial_cli.c) y
   `serialize16` en telemetry/mfd.c (`%u\0` + `temp[5]` que desbordaba
   con valores negativos/5 dígitos → `%d` + `temp[8]`). Documentado para
   fase 13: `tfp_printf`/`tfp_sprintf` se declaran SIN atributo `format`
   → `-Wformat` es ciego a las llamadas redirigidas.
4. **11.4:** forma positiva como herramienta temporal: 14 warnings, todos
   en código del proyecto (sin avalancha). Fixes de raíz: config.c
   (`status`/`wordOffset`/`attemptsRemaining` movidas dentro de la rama
   `#else` non-ESP32P4, su único consumidor), mixer.c (`int i` huérfano),
   serial_cli.c (`buf` sin usar; `lookupTableBlackboxDevice` envuelta en
   `#ifdef BLACKBOX`, consistente con el patrón GPS y con su único uso),
   forward.c (`CYCLETIME` + `lastCycleTime`/`cycleNum`), ltm.c (residuos
   nmea + `yaw`), rvosd.c (static `alt`/`sats`), st7701_lcd.cpp (`TAG`
   marcado `[[maybe_unused]]`: solo lo consumen `ESP_LOGI` que la
   configuración de log del framework expande a no-ops).
5. **11.5:** 0 diagnósticos con la forma positiva; la clase se verificó
   funcionando con un test de control (comparación int32_t < uint32_t
   dispara el aviso con el flag y no dispara sin él). El proyecto está
   realmente limpio en esta clase.
6. **11.6:** 2 diagnósticos (`get_datetime` en telemetry.c):
   `telemetry_date`/`telemetry_time` int32_t→uint32_t (en este toolchain
   `uint32_t` == `unsigned long`; ddmmyy/hhmmsscc son no negativos). Bug
   real descubierto de paso: el tercer argumento `&telemetry_age`
   (`int16_t*`) recibía una escritura de 4 bytes (overflow sobre la
   global contigua); `telemetry_age` nunca se leía → eliminada y se pasa
   NULL (la API lo tolera). CLI 141→94.
7. **11.7:** 7 errores (sin avalancha). (a) serial_cli.c:
   `cliCalibrateCompass`/`cliCalibratePan` eran `void(void)` pero
   cmdTable espera `void (*)(char*)` → alineadas a la firma estándar con
   `UNUSED(cmdline)`; además 3 funciones más de la tabla
   (`cliDumpTracker`, `cliBootMode`, `cliRssi`) tenían declaraciones K&R
   de paréntesis vacíos (compatibles solo por tolerancia del estándar) →
   alineadas también. (b) nmea.c + position_estimation_log.c (mismo bug
   por copiar/pegar): `addNMEA_int8`/`addPOSEST_int8` serializaban
   `data` (entero→puntero) en vez de `temp` → corregido a
   `serialize(temp)`; ninguna de las dos funciones tiene llamadores
   actuales (candidatas a borrado en un futuro barrido de código muerto).
   (c) telemetry.c: `TinyGPS_stats` — scratch `chars`/`sentences` muertos
   (nunca se leían; recibían escrituras de 4 y 2 bytes → overflows)
   eliminados, se pasa NULL; `telemetry_failed_cs` uint8_t→uint16_t
   (recibía un `unsigned short`: overflow + truncación del contador de 16
   bits de TinyGPS `_failed_checksum`; externs actualizados en
   telemetry.h y display.c:75; los 6 protocolos que lo incrementan y
   display.c siguen compatibles). CLI 94→0.

**Tests:** T2 en todos los sub-ciclos (build SUCCESS). T3 al cierre:
clean build SUCCESS 45,1 s (164 unidades), 37 warnings (0 CLI + 37
reales, 0 nuevos). T4: RAM 16,6 % (54.516 B, invariable), flash 89,3 %
(1.170.262 B, **+6 B** vs fase-10-fin: +4 en 11.1, +20 en 11.3, −6 en
11.6, −12 en 11.7), `firmware.bin` 1.199.472 B (invariable). T5:
flasqueo SUCCESS 36,7 s (1.199.472 B escritos, hash verificado);
captura de arranque RTS-only en COM49: reset `rst:0x17
(CHIP_USB_UART_RESET)`, boot `SPI_FAST_FLASH_BOOT`, líneas esperadas
(`Booting...`, ES8311, core, AP, `Ready!`) + las 2 de ruido benigno del
coprocesador (idénticas a fases previas). T5 intermedio también tras
11.4 (flasqueo 36,3 s + arranque OK). Evidencia:
`docs/refactor/fase11-build.log` y `docs/refactor/fase11-boot.log`.

**Incidencias:** (1) Sub-ciclo 5: errata en la edición de reversión —
escribió `-Wno-pointer-sign` en vez de restaurar `-Wno-sign-compare`,
generando un flag duplicado; detectada al releer platformio.ini antes de
11.6 y corregida con `--amend` (`357f697` es exactamente "1 deletion").
(2) ltm.c figuraba como cp1252 en registros previos pero es UTF-8: el
round-trip ISO-8859-1 es byte-exacto en ambos casos; verificado con git
diff (solo las líneas previstas). (3) El plan (§Fase 11, ítem 6)
anticipaba el shim de punteros GPIO de platform.h como origen de
pointer-sign; los diagnósticos reales estaban en telemetry.c (la
hipótesis no se materializó). Ítem 7: el shim STM32 no requirió ajustes
(los errores estaban en código del proyecto). (4) Ningún sub-ciclo
superó el umbral de avalancha (>100): máximos fueron 22 (11.1), 14
(11.4) y 7 errores (11.7).

**Aceptación (plan §Fase 11):** 9 flags retirados de platformio.ini ✓;
build SUCCESS ✓; log de warnings registrado: 225 → 37 (−84 % vs Fase 10;
−93 % vs baseline 521) ✓; upload + arranque OK ✓.

**Siguiente fase:** Fase 12 — MAVLink vendorizado + excluir LCD RGB.

### Fase 12 — MAVLink vendorizado + excluir LCD RGB — COMPLETADA (17/12/2026)

Ejecutada en 2 sub-commits (uno por tema, como pide el plan) más el
commit de documentación/evidencias. Total: 261 ficheros, +7/−116.747
líneas (neto −116.740).

**Commits:**
- `1e77dc4` — 12.1: purga del árbol mavlink vendorizado (256 ficheros,
  −116.292 líneas).
- `da07db8` — 12.2: exclusión de la ruta RGB del ST7701 (5 ficheros,
  neto −448).
- (siguiente) — documentación, evidencias y tag `fase-12-fin`.

**12.1 — MAVLink:** el árbol `src/u360gts/telemetry/mavlink/` tenía 491
ficheros / 224.397 líneas pero solo se alcanza desde
`telemetry/mavlink.c:41` (`#include "telemetry/mavlink/common/mavlink.h"`).
Se trazó el grafo real de includes y se conservó SOLO lo alcanzable:
- `common/` completo MENOS `testsuite.h` (14.895 líneas de tests del
  generador): common.h, mavlink.h, version.h + 221 `mavlink_msg_*.h`
  (sin includes propios).
- Raíz: los 7 .h necesarios (protocol.h, mavlink_types.h,
  mavlink_helpers.h, checksum.h, mavlink_conversions.h,
  mavlink_sha256.h y mavlink_get_info.h — este último incluido por
  common.h:2944 bajo `COMMON_XML_HASH == PRIMARY_XML_HASH`, que es TRUE:
  ambos valen 9100490121178045632).
- **DESVIACIÓN del plan (documentada):** `standard/` y `minimal/`
  figuraban en la lista de dialectos a borrar, pero common.h:2937
  incluye `../standard/standard.h` SIN condiciones y standard.h:52
  incluye `../minimal/minimal.h` SIN condiciones; borrarlos rompe el
  build. Se conservaron 4 ficheros pequeños (~1.174 líneas):
  standard.h, minimal.h + mavlink_msg_heartbeat.h +
  mavlink_msg_protocol_version.h. El propio plan dicta "el grafo real
  lo dicta" y su verificación crítica la hace el build.
- Fuera: 16 directorios completos (all, ardupilotmega, ASLUAV, AVSSUAS,
  csAirLink, cubepilot, development, icarous, matrixpilot,
  message_definitions, paparazzi, python_array_test, storm32, test,
  ualberta, uAvionix) + testsuite.h de common/standard/minimal +
  mavlink.h/version.h de standard/minimal = 256 ficheros, 116.292
  líneas. El árbol queda en 235 ficheros / 108.105 líneas.
- `MAVLINK_COMMAND_24BIT` y los defines de protocolo los aporta
  common/mavlink.h (guardas `#ifndef`), no los dialectos borrados. Sin
  cambios en platformio.ini (no hay src_filter ni flags mavlink) ni en
  cabeceras vendorizadas.

**12.2 — LCD RGB:** el panel del proyecto es MIPI-DSI (st7701_lcd.cpp
fija `.use_mipi_interface = 1` siempre) pero la ruta RGB del driver
vendorizado ST7701 de Espressif se compilaba y quedaba en el firmware
(auditoría §6.2: `nm` encuentra esp_lcd_new_panel_st7701_rgb).
- esp_lcd_st7701.c (despachador): fuera la rama RGB (`#if
  SOC_LCD_RGB_SUPPORTED`); queda solo MIPI.
- esp_lcd_st7701_rgb.c: borrado (386 líneas).
- esp_lcd_st7701_interface.h: fuera la declaración de
  esp_lcd_new_panel_st7701_rgb.
- esp_lcd_st7701.h: fuera las macros muertas
  ST7701_PANEL_IO_3WIRE_SPI_CONFIG y
  ST7701_480_480_PANEL_60HZ_RGB_TIMING (con sus banners y docblocks);
  renombrada ST7701_480_360_PANEL_60HZ_DPI_CONFIG →
  ST7701_480_800_PANEL_60HZ_DPI_CONFIG: la macro configura h_size=480 /
  v_size=800 ("360" era errata — auditoría §6.2; el código usa 480x800
  de forma consistente: st7701_lcd.cpp:21-22 y pins_config.h:3-4).
  Callsite actualizado en st7701_lcd.cpp.
- Fuera de alcance (anotado en el commit): el miembro rgb_config de la
  struct vendor y los flags mirror_by_cmd/enable_io_multiplex
  (solo-RGB) siguen en esp_lcd_st7701.h; el bloque comentado de
  esp_lcd_st7701.c:19 corresponde a la fase 13.

**Tests:** T1 grep: todos los includes restantes resuelven dentro del
árbol conservado; sin referencias a testsuite/dialectos borrados (los
hits de "storm32/ardupilot/paparazzi" son enums/comentarios de
common.h/minimal.h, no includes). T2 clean build SUCCESS en ambos
sub-ciclos. T3 al cierre: clean build SUCCESS 46,1 s, 163 unidades (−1:
rgb.c), 37 warnings (idénticos a fase-11-fin: la purga no añade
ninguno; los ~30 MAVLink packed-member provienen del código generado
conservado). T4: RAM 53.712 B (−804 B vs fase-11-fin) y flash
1.152.992 B (−17.270 B); firmware.bin 1.182.192 B (−17.280 B) — rgb.c
dejaba código en el firmware, como señalaba la auditoría. T5: flasqueo
SUCCESS 36,5 s (1.182.192 B escritos, hash verificado); arranque
RTS-only en COM49: secuencia completa hasta `Ready!` (mismo ruido
benigno rpc_core/hosted de fases previas). T6: `lcd.begin()`
(main.cpp:39) se ejecuta ANTES de `Ready!` (main.cpp:62), de modo que
el arranque completo prueba que la ruta MIPI (DSI bus → DBI → DPI →
panel → reset → init, todo con ESP_ERROR_CHECK) inicializa sin
panic; la confirmación visual del HUD queda para el usuario. Evidencia:
`docs/refactor/fase12-build.log` y `docs/refactor/fase12-boot.log`.

**Aceptación (plan §Fase 12):** build SUCCESS ✓; ~107.900 líneas menos
en el repo ✓ (real: −116.740 neto — la estimación del plan no incluía
common/testsuite.h (14.895) ni la ruta RGB); LCD MIPI funciona ✓ (boot
sin panic + orden de init; visual pendiente de usuario); upload +
arranque OK ✓.

**Siguiente fase:** Fase 13 — Micro-fixes + higiene del repo + documentación.

### Fase 13 - Micro-fixes + higiene del repo + documentación - COMPLETADA (17/12/2026)

Ejecutada en 4 sub-commits (13.1-13.4) + commit de cierre (log + evidencias).
De los 12 pasos del plan: pasos 1+6 → 13.1; pasos 3+5 → 13.2; paso 12 → 13.3;
pasos 8+9+11 → 13.4; pasos 2, 4, 7 y 10 → no-ops/decisiones verificadas (abajo).

**13.1 (ee0b36e) - pasos 1 y 6 (typos):**
- io/serial.c:265: guard `USE_SOFTSERIAL1` → `USE_SOFTSERIAL2` (el bloque es
  el SoftSerial2; guard inactivo en este target - target.h define
  USE_VCP/USE_USART*, ninguna de las dos guardas se activaba nunca;
  verificado).
- telemetry/mavlink.c: `MAVLIN_TELEMETRY_FIX` → `MAVLINK_TELEMETRY_FIX`
  (5 sitios: :55, :216, :220, :221, :226). `MAVLIN_` restante en src: 0.

**13.2 (145e05d) - pasos 3 y 5:**
- magHold (int16_t): definición movida de io/serial.c:80 a
  flight/navigation.c (su único usuario real: :335, :337, :344 - mantenimiento
  de rumbo); fuera el extern redundante de mw.h:20 (grep en todo src: nadie
  más lo usa).
- DECLINATION: global muerto eliminado de raíz - 4 sitios (definición
  config.c:157, dead-store config.c:645 en resetConf(), externs config.h:58 e
  imu.c:74). Nunca leído (grep en src + CLI); el rumbo vivo usa
  magneticDeclination (imu.c:63, consumido en :164; calculada desde
  mag_declination en initialisation.c). config.c es cp1252: round-trip
  ISO-8859-1 (byte-exacto, verificado: 0 ocurrencias restantes, codificación
  intacta); comentario nuevo ASCII-only.

**13.3 (3d2a20e) - paso 12 (barrido de código comentado, 127 líneas, puras
eliminaciones):**
- lcd/esp_lcd_st7701_mipi.c (-102): secuencias init alternativas comentadas
  dentro de vendor_specific_init_default[]; la secuencia viva queda intacta.
- lcd/st7701_lcd.cpp (-12): llamada comentada example_bsp_set_lcd_backlight
  (OFF), designadores .init_cmds/.init_cmds_size comentados y bloque LVGL de
  callbacks DPI. Los comentarios documentales chinos se conservan.
- touch/gt911_touch.cpp (-12): bloque I2C legacy comentado (API vieja
  i2c_config_t/i2c_param_config/i2c_driver_install; el código vivo usa
  i2c_master_bus_handle_t). El fichero vive en src/touch/ (la auditoría lo
  listaba bajo src/lcd/).
- lcd/esp_lcd_st7701.c (-1): ESP_LOGI de versión comentado que referenciaba
  macros inexistentes (ESP_LCD_ST7701_VER_*).
- Fuera de alcance (anotado): el bloque CLI comentado de serial_cli.c
  (:481-512, incluye i2c_overclock) figura en auditoría §6.1 pero el paso 12
  del plan lo acota a drivers → decisión pendiente. esp_lcd_st7701_rgb.c:201-203
  ya fue borrado en fase 12.2.

**13.4 (6395e42) - pasos 8, 9 y 11 (documentación):**
- LICENSE: texto GPL-3.0 completo y verbatim (ASCII).
- README.md: tabla de hardware con pines verificados (target.h,
  pins_config.h, audio_ui.cpp, wifi_manager.cpp), build/flash PlatformIO,
  conexiones (USB CDC 115200, espejo UART0, AP u360gts-P4 @ 192.168.50.1,
  CLI TCP 23, UDP ELRS 5005 / MLRS 14550 / FWD 14555), estructura del repo y
  enlaces a docs/.
- docs/arquitectura.md: los dos sistemas paralelos (tracker/* RX vs
  telemetry/flight/io/sensors framework TX Cleanflight) y sus puntos de
  acoplamiento verificados (io/gps.c → tracker/main.c:1163/1217/1228-1247;
  telemetry → tracker/defines.h + telemetry.h); cadena de ejecución y modelo
  de tareas (loop cooperativo + única tarea FreeRTOS audio_ui + rings
  UDP/TCP); mapa de puertos; estado compartido legacy (fases 1-4); MAVLink
  vendorizado. Todos los hechos grep-verificados antes de escribirlos
  (incluidos los 30 warnings address-of-packed-member de
  docs/refactor/fase12-build.log).

**No-ops / decisiones (pasos 2, 4, 7 y 10):**
- Paso 2 (rename performAcclerationCalibration) y paso 4 (isRxDataDriven):
  los símbolos ya no existen (eliminados en fase 10; grep vacío en src).
  No-op verificado.
- Paso 7 (nanoprintf): MANTENER npf_snprintf - 30+ callsites con `%f` en
  sensors/compass.c (debug de calibración de brújula); único incluyente.
- Paso 10 (idf_component.yml): ya commiteado (d3e7e59) y en uso (idf >= 5.1).
  Keep.

**Tests:** T2 build SUCCESS en cada sub-ciclo (13.1: 2 unidades; 13.2: 44
unidades - headers ampliamente incluidos mw.h/config.h; 13.3: 4 unidades).
T3 al cierre: clean build SUCCESS 46,9 s, 163 unidades, 0 errores, 37
warnings (idénticos a fase-12-fin: el barrido no añade ninguno). T4: RAM
53.712 B (invariable); flash 1.152.984 B (-8 B vs fase-12-fin,
DECLINATION); firmware.bin 1.182.192 B (invariable); src/: 448 ficheros
fuente / 132.011 líneas (-127 de 13.3). T5: flasqueo SUCCESS 36,5 s
(1.182.192 B escritos, hash verificado); arranque RTS-only en COM49:
secuencia completa hasta `Ready!` (Booting → audio ES8311+NS4150 → core →
AP u360gts-P4 UP; mismo ruido benigno rpc_core/hosted de fases previas).
Evidencia: `docs/refactor/fase13-build.log` y `docs/refactor/fase13-boot.log`.

**Aceptación (plan «Fase 13»):** build SUCCESS ✓; LICENSE + README +
docs/arquitectura.md ✓; typos corregidos ✓ (MAVLIN_ restante: 0; guard
corregido); upload + arranque OK ✓.

**Siguiente fase:** Fase 14 - Refactorización estructural (auditoría §6.2,
§6.3, §6.4, P2-16..P2-21).

---

## Fase 14 - Refactorización estructural (tag `fase-14-fin`)

Branch `refactor/plan-auditoria`, tag de inicio `fase-14-inicio` (en
`db38838` = fase-13-fin). 7 sub-commits (uno por paso del plan; el paso 5
se partió en 5a/5b porque la tabla de botones del HUD es el único punto
con riesgo de regresión funcional y debe poder revertirse aislado).

**14.1 (9bb7039) - paso 1, pines únicos (P2-16):**
- `include/pins_config.h`: añadidos los 5 pines de audio
  (AUDIO_I2S_MCLK 13, BCLK 12, WS 10, DOUT 9, PA_EN 11), movidos de
  audio_ui.cpp:7-11. El croquis docs/wiring_jc4880p443 cubre solo JP1;
  los valores provienen del código vigente y están verificados en
  hardware (log de arranque "ES8311 + NS4150 ready", repetido en el
  arranque de esta fase).
- audio_ui.cpp ahora incluye pins_config.h (ES8311_ADDR/SAMPLE_RATE se
  quedan: no son pines).
- hud.cpp (Diag): las 3 cadenas de pinout JP1 ("PAN:28  TILT:29
  BEEP:51", "MAG I2C: 30/31   LED:52", "TLM UART:32/33   GPS:49/50") se
  generan con snprintf desde los macros de target.h; salida en pantalla
  idéntica (mismo espaciado), ya sin texto literal que se desincronice.
- LCD/backlight/táctil ya leían de pins_config.h desde la fase 7.
- Build T2: SUCCESS (4 unidades). Flash +104 B (cadenas de formato).

**14.2 (3e99868) - paso 2, esp32_glue.h (P2-17):**
- Nuevo `include/esp32_glue.h`: prototipos compartidos núcleo C ↔ capa
  ESP32-P4 (esp32_usb_* ×5, esp32_tcp_* ×3, esp32_udp_telemetry_push,
  esp32_udp_out_write, extern cliMode) con guardas extern "C" y
  comentarios de propiedad de cada símbolo.
- Fuera las copias duplicadas: bloque extern de serial_esp32p4.c:12-22
  (10 símbolos) y los 2 extern de wifi_manager.cpp:7-8. usb_cdc_bridge.cpp
  (fichero de definición de esp32_usb_*) también la incluye para que el
  compilador verifique definición vs prototipo.
- Build T2: SUCCESS full rebuild (163 unidades), 0 errores, 37 warnings
  (la cabecera no añade ninguno). Métricas invariantes.

**14.3 (dd2979c) - paso 3, constantes centralizadas (P2-18):**
- Resolución LCD única (LCD_H_RES/LCD_V_RES de pins_config.h): fuera la
  redefinición idéntica de st7701_lcd.cpp:21-22 (y los literales 480/"20
  bloques" de fillScreen), los CONFIG_LCD_HRES/VRES de gt911_touch.cpp y
  los LCD_NAT_W/H de hud.cpp (18 usos; HUD_W/HUD_H derivadas: lienzo
  lógico apaisado rotado 90°).
- Tamaño EEPROM 0x1000: nuevo `include/eeprom_nvs.h` con
  U360GTS_EEPROM_SIZE; eeprom_nvs_esp32p4.c y config.c (round-trip
  ISO-8859-1 verificado) usan la macro en vez del literal.
  FLASH_TO_RESERVE_FOR_CONFIG NO se toca: no es el tamaño del buffer, lo
  consumen los BUILD_BUG_ON de initEEPROM/writeEEPROM (:960/:1009).
- UDP_PORT_ELRS (5005)/UDP_PORT_MLRS (14550) movidos a wifi_manager.h;
  la cadena "UDP RX: %lu (5005/14550)" del HUD se genera con los macros.
  UDP_PORT_FWD (14555) y TCP_CLI_PORT (23) siguen en el .cpp (expuestos
  vía getters). Umbral RSSI del icono Wi-Fi → WIFI_RSSI_GOOD_DBM (-75,
  2 usos).
- Build T2: SUCCESS full rebuild, 0 errores, 37 warnings. Flash +4 B.

**14.4 (8e7a402) - paso 4, borrar tracker/Arduino.h (P2-19):**
- Borrados tracker/Arduino.h y Arduino.c (solo licencia; 163 → 162
  unidades compiladas).
- tracker/defines.h (cp1252, round-trip ISO-8859-1): `#include
  "Arduino.h"` → `<math.h>` + las macros propias del tracker con guardas
  #ifndef (PI, DEG_TO_RAD, RAD_TO_DEG, TWO_PI, radians, degrees, sq).
  Las guardas permiten convivir con el Arduino.h del framework en
  unidades C++ (hud.cpp lo incluye en la línea 1): antes eso provocaba
  los 3 warnings "redefined" que la tabla de warnings del refactor-log
  asignaba a esta fase. HALF_PI/EULER sin usos (grep: solo prosa en
  comentarios) → eliminados. sq coincide textualmente con
  common/maths.h.
- Includes actualizados en los 5 consumidores: gps_estimation.c (fuera,
  redundante), TinyGPS.c/tracker-ltm.c/tracker-mavlink.c (→
  "defines.h"), telemetry/ltm.c (fuera "tracker/Arduino.h": sus macros
  no se usaban; defines.h ya se incluía a continuación).
- st7701_lcd.cpp:15 conserva `#include "Arduino.h"`: resuelve al del
  framework (unidad C++); el del tracker vivía en tracker/ y ninguna
  ruta -I lo alcanzaba con include pelado.
- Build T2: SUCCESS full rebuild (162 unidades), 0 errores, warnings
  37 → 34 (desaparecen los 3 "redefined"; grep del log: 0 restantes).

**14.5 (abe8838) - paso 5a, helpers wifi + audio (P2-21):**
- wifi_manager.cpp: `pump_udp(WiFiUDP&, uint32_t&)` (el drenaje UDP →
  ring de telemetría estaba duplicado para udpElrs/udpMlrs) y
  `wifi_begin_current_target()` (la selección ELRS/mLRS estaba
  duplicada en wifi_mgr_reconnect() y en el reintento periódico de
  wifi_mgr_loop()).
- audio_ui.cpp: `audio_play(uint8_t snd)` (el envío a la cola estaba
  duplicado en audio_play_tap/audio_play_confirm; ids 1/2 los consume
  audio_task()).
- Sin cambios de comportamiento (mismos buffers, mismo orden, mismos
  conteos). Build T2: SUCCESS (2 unidades). Flash −108 B.

**14.6 (09659f7) - paso 5b, tabla de botones del HUD (P2-21):**
- La geometría de los 35 botones táctiles estaba duplicada (una vez en
  hit() para el estado pressed, otra en draw_button()/draw_toggle()).
  Nuevo `hud_btn_t {x,y,w,h,id}` + `btn_pressed()`/`btn_draw()`/
  `toggle_draw()`; la tabla (35 entradas agrupadas por página: HUD,
  MENU, SETTINGS, DIAG, WIFI) vive en un bloque único comentado.
- **Desviación documentada:** las acciones siguen en el if/else de cada
  página en vez de una tabla de callbacks, porque el early-return de
  navegación (`currentPage = PAGE_X; return;`) no compone con callbacks.
- fill_round_rect/draw_round_rect ya eran comunes: sin duplicación de
  helpers de dibujo más allá de esto (verificado).
- Build T2: SUCCESS (1 unidad), 0 errores, 0 warnings. Flash −160 B.
- Punto de reversión aislado si la T6 detecta regresión de UI/táctil.

**14.7 (b770773) - paso 6, features_e vs HUD_FEAT_* (P2-18 bis):**
- Los 4 #define HUD_FEAT_* de hud.cpp duplicaban literalmente
  features_e de config/config.h (verificado uno a uno: 1<<9, 1<<10,
  1<<12, 1<<14; solo hud.cpp los usaba). El comentario antiguo decía que
  config.h "no es C++-safe", pero desde la Fase 1 lo es (pragma once,
  solo stdint/stdbool + enum/extern/prototipos) y ya llegaba a hud.cpp
  transitivamente vía tracker/defines.h:35.
- Fuera el bloque; los 8 usos (4 toggle + 4 enabled en SETTINGS) pasan
  a FEATURE_EASING/NOPID/EPS/AUTODETECT.
- Build T2: SUCCESS (1 unidad), 0 errores, 0 warnings. Métricas
  invariantes.

**Tests:** T2 build SUCCESS en los 7 sub-ciclos (14.1: 4 unidades; 14.2:
163; 14.3: 163; 14.4: 162; 14.5: 2; 14.6: 1; 14.7: 1). T3 al cierre:
clean build SUCCESS 46,8 s, 162 unidades, 0 errores, 34 warnings
(−3 vs fase-13-fin: los "redefined" de 14.4). T4: RAM 53.712 B
(invariable); flash 1.152.824 B (−160 B vs fase-13-fin: +104 en 14.1,
+4 en 14.3, −108 en 14.5, −160 en 14.6); firmware.bin 1.182.176 B
(−16 B); repo: 490 ficheros trackeados (+2 cabeceras nuevas, −2
Arduino); src/: 446 ficheros fuente / 132.082 líneas. T5: flasqueo
SUCCESS 36,7 s (1.182.176 B escritos, hash verificado); arranque
RTS-only en COM49: secuencia completa hasta `Ready!` (Booting → audio
ES8311+NS4150 → core → AP u360gts-P4 UP; mismo ruido benigno
rpc_core/hosted de fases previas). Evidencia:
`docs/refactor/fase14-build.log` y `docs/refactor/fase14-boot.log`.

**Aceptación (plan «Fase 14»):** build SUCCESS ✓; pines y constantes
centralizadas (pins_config.h, esp32_glue.h, eeprom_nvs.h, wifi_manager.h)
✓; helpers duplicados extraídos (wifi/audio/tabla de botones) ✓; upload +
arranque OK ✓. **T6:** solicitada al usuario (HUD, táctil, audio, WiFi
AP+STA, CLI, servos, brújula).

**T6 - confirmación parcial del usuario (2026-12-17):** "de momento todo
lo que he tocado ha ido relativamente bien" - sin regresiones en lo
probado hasta el momento (navegación HUD/táctil, audio, WiFi AP). El
usuario continuará con el resto del listado; el punto de reversión
aislado de la tabla de botones (09659f7) sigue disponible por si acaso.

**Siguiente fase:** Fase 15 (plan :517-534).

---

## Fase 15 - Robustez P3 (tag `fase-15-fin`) - CIERRE DEL PLAN

Branch `refactor/plan-auditoria`, tag de inicio `fase-15-inicio` (en
`af08918`). 3 sub-commits de código (pasos 1-3 del plan) + 2 decisiones
documentadas (pasos 4-5).

**15.1 (33bcebf) - paso 1, GT911 doble dirección (P3-29):**
- gt911_touch.cpp::begin() prueba 0x5D y 0x14 (el GT911 latchea su
  dirección según el pin INT en el arranque del chip; antes solo se
  probaba 0x5D con ESP_ERROR_CHECK = abort si no respondía). La que
  responda se queda (el init lee el PRODUCT_ID 0x8140 y falla con NACK
  si la dirección no existe); en la ruta de error se libera el panel IO
  antes de reintentar. Fail-fast si ambas fallan. En la JC4880P443
  TP_RST/TP_INT son -1 (el driver ni resetea ni muestrea INT): el
  fallback cubre el chip latched en la otra dirección.

**15.2 (36113d4) - paso 2, botón virtual desacoplado (P3-30):**
- esp32_virtual_home_btn se escribe ahora en hud_update en el mismo
  ciclo del polling de táctil (~30 ms), no en render_hud_page (que
  dependía del throttle de repintado de 250 ms + latencia del blit
  rotado). Solo se asesta en la página HUD; otras páginas → 0 (cada
  ciclo, no solo al redibujar: tapa un latente de diag/wifi, que no
  llegaban a escribir el botón). esp32_virtual_menu_btn: todos sus
  writes eran 0 (nunca se asestaba) → eliminados.
- Feedback del long-press de SET HOME: el núcleo dispara RESET HOME al
  soltar con >2000 ms mantenido (tracker/main.c:1166), hoy no evidente.
  Tracking homeHoldActive/homeHoldStartMs en hud_update; al cruzar el
  umbral (HOME_RESET_HOLD_MS=2000) se fuerza repintado inmediato y el
  botón se dibuja en C_RED con "RESET HOME!".
- **15.2 bis (81a010a) - fix post-T6:** la T6 de la fase 15 (usuario,
  placa en banco) confirmó que el feedback funciona textualmente, pero
  el borde rojo quedaba enmascarado: draw_button pinta C_CYAN mientras
  el botón está "pressed" y durante el mantenimiento siempre lo está.
  Fix: parámetro opcional forceBorder (defecto false, resto de botones
  sin cambio) para usar el acento como borde aunque esté pulsado.
  Build SUCCESS, +90 B; arranque OK (Ready 5148 ms). Confirmado por
  el usuario (2026-12-17): el borde rojo se ve.
- T6 funcional (usuario, 2026-12-17, placa sola en banco): táctil OK
  en todas las páginas; long-press HOME → texto "RESET HOME!" OK; tap
  HOME → flash verde OK. SET HOME/RESET HOME son no-op en banco por
  diseño del núcleo (requieren telemetría con sats o GPS local,
  tracker/main.c:1159-1163/1167); única validación pendiente de la
  fase, aplazada hasta reconectar el setup real (receptor/GPS o
  telemetría). El usuario no puede validarlo con la placa sola. El "mensaje de error" que el usuario vio una
  vez al arrancar no se reprodujo con ninguna acción ni en capturas
  de serie posteriores (arranque limpio hasta Ready!); se da por
  transitorio.

**15.3 (089ca92) - paso 3, delays de arranque (P3-33):**
- Metodología: instrumentación temporal [F15DBG] (esp_timer + printf
  IDF; retirada antes del commit) + script de medición con marcas de
  tiempo (t0=apertura de puerto que resetea la placa).
- Datos: u360gts_init completo = 96 ms; detectMag = 23 ms (rm3100 fail
  1 ms, qmc5883l fail 22 ms, hmc5883l fail 0 ms - los "~1,35 s" de la
  auditoría NO se materializan sin chip: NACK I2C inmediato). El cuello
  real es wifi_mgr_init = ~3,7 s (timeout RPC coprocesador hosted
  ~2,86 s + softAP ~0,84 s) - plataforma, fuera de alcance.
- Cambios: main.cpp delay(200)→delay(50) (-150 ms) y fuera el
  delay(50) tras ledInit en u360gts_init.c (-50 ms; ledInit es pura
  config GPIO en ESP32P4). Ambos residuales del port 9068537.
- Medición antes/después (Ready!): 5355 ms → ~5101-5129 ms (-200..-250
  ms). Cruce independiente: el rpc_core error sale a IDF 3320 ms vs
  3519/3536 ms (-200 ms exactos).
- Sin cambio (documentado): delays del panel ST7701 (secuencia vendor);
  GT911 10ms x2 (no se ejecutan: TP_RST=-1); display.c 2x200ms (fuera
  de la ruta de arranque); hmc5883l (medido 0 ms sin chip); RM3100
  delay(1..2) de reintentos (medidos ~0-1 ms en ruta de fallo; son
  histéresis de recuperación del bus - se conservan pese a la sugerencia
  del plan, con datos).

**Paso 4 (watchdog) - DIFERIDO DE NUEVO (decisión documentada):**
- La fase 6.5 lo pospuso a esta fase "reintentando con la lección
  aprendida" (solo al final del setup, timeout generoso, probar
  boot-loops). Las premisas no se cumplen: (a) "probar boot-loops"
  requiere inyección deliberada de colgos + observabilidad que este
  entorno no tiene (CLI inalcanzable, motivo original del aplazamiento);
  (b) failureMode (fase 6) NO cubre un boot-loop de WDT (cada arranque
  tiene éxito y limpia fail_count); (c) el usuario estaba en mitad de la T6 de
  la fase 14 - un WDT que se disparase repetidamente se viviría como
  "reinicios aleatorios". No hay infraestructura WDT en src (grep vacío)
  y no hay bloqueos conocidos en el lazo (objetivo de la fase 6).
- Decisión del usuario (2026-12-17): **dejar el WDT diferido** - el plan
  se cierra sin watchdog. Propuesta registrada por si se retoma como
  mejora suelta: WDT de tarea de 10 s al final del setup + contador de
  arranques con reset_reason de WDT.

**Paso 5 (P3-34, filtrado condicional de parsers RX) - NO-OP:**
- El plan lo condiciona a D4=b "y que la flash lo exija". D4 por
  defecto = (a) mantener todos los parsers, y la flash está en 88,0 %
  (1.153.100/1.310.720 B) con margen holgado. No se hace.

**Tests:** T2 build SUCCESS en los 3 sub-ciclos (15.1: 4 unidades;
15.2: 1; 15.3: 2). T3 al cierre: clean build SUCCESS 47,2 s, 162
unidades, 0 errores, 34 warnings (idénticos a fase-14-fin). T4: RAM
53.720 B (+8 B: estáticos del long-press); flash 1.153.100 B (+168 B:
fallback GT911 + long-press, neto de los delays eliminados);
firmware.bin 1.182.464 B. T5: flasqueo SUCCESS + arranque completo
hasta Ready! (evidencia `docs/refactor/fase15-boot.log`). Medición de
arranque (T6 de la fase): antes 5355 ms → después ~5101-5129 ms
(evidencias `docs/refactor/fase15-boot-antes.log` y
`docs/refactor/fase15-boot-despues.log`). T6 funcional completa:
pendiente de usuario (táctil ambas direcciones, SET HOME tap y
long-press con feedback, arranque).

**Criterios de cierre del plan (§6):**
1. Tags fase-0-inicio..fase-15-fin: ✓ (este tag cierra la serie).
2. platformio.ini sin -fcommon ni flags -Wno-*: ✓ (verificado, grep
   vacío).
3. Warnings muy por debajo del baseline: ✓ 34 vs 521; "multiple
   common" 0; "implicit declaration" 0 (verificado en
   `docs/refactor/fase15-build.log`).
4. Firmware flashea y arranca con el log esperado: ✓ (T5; secuencia
   Booting → audio ES8311+NS4150 → core → AP u360gts-P4 UP → Ready!).
5. refactor-log completo baseline → cada fase: ✓ (este fichero).
6. LICENSE + README + docs de arquitectura: ✓ (fase 13, 6395e42).

**Plan de refactorización: COMPLETADO** (fases 0-15, con las fases
diferidas/parciales documentadas: WDT diferido por decisión del
usuario, T6(b) compass 400 kHz de fase 7 pendiente de hardware MAG,
confirmación visual HUD fase 12 opcional).

---

## Fase 16 - Watchdog (WDT) de la task del loop + guard de boot-loop (tag `fase-16-fin`)

Fase **fuera del plan original**, añadida tras el cierre por petición
explícita del usuario (2026-12-17). Retoma la propuesta registrada como
mejora suelta en el paso 4 de fase 15 («WDT de tarea de 10 s al final del
setup + contador de arranques con reset_reason de WDT»), diferida
entonces por decisión del usuario.

### Investigación (hallazgos que dimensionan el cambio)

- El task WDT **ya viene inicializado** por la plataforma en ESP32-P4
  (sdkconfig de los libs: `CONFIG_ESP_TASK_WDT_INIT=y`, timeout 5 s,
  `CONFIG_ESP_TASK_WDT_PANIC=y`, idle CPU0 subscrita). Hasta ahora solo
  vigilaba la idle task; el loop NO estaba vigilado.
- El core de Arduino expone `enableLoopWDT()`/`disableLoopWDT()`/
  `feedLoopWDT()` (`esp32-hal.h:118-121`): `enableLoopWDT()` suscribe
  `loopTask` (`loopTaskHandle`) y activa el feed automático
  (`esp_task_wdt_reset()` en cada iteración del `while` del loopTask del
  core, `cores/esp32/main.cpp:79-82`).
- El loop es 100 % no bloqueante (verificado): `tracker_loop` es máquina
  de estados (`tracker/main.c:442`), la calibración decrementa por ciclo
  (`acceleration.c:43`) y `wifi_mgr_loop` throttlea con `millis()`
  (`wifi_manager.cpp:269`). Un timeout generoso no produce falsos
  disparos.
- Detección del reset: con `trigger_panic=true`, `task_wdt.c:381` hace
  `esp_reset_reason_set_hint(ESP_RST_TASK_WDT)` antes del abort, y
  `reset_reason.c` mapea CPU0_SW+hint → `ESP_RST_TASK_WDT` (6).
  **Verificado en banco**: el boot tras el disparo muestra
  `reset_reason=6`.
- **Nivel de log de la plataforma**: `CONFIG_LOG_DEFAULT_LEVEL_ERROR=y` y
  `CONFIG_LOG_MAXIMUM_LEVEL=1` → `ESP_LOGW/I/D/V` quedan FUERA en compile
  time; solo `ESP_LOGE` se ve. Coherente con lo observado en fases
  anteriores: los mensajes visibles del proyecto son `Serial.printf`
  (`[wifi]`, `[wdt]`, `[audio]`) o `ESP_LOGE` (failureMode).

### 16.1 - Núcleo WDT (`9148c63`)

`src/main.cpp`, al final del `setup()` (antes de «Ready!»):
- `esp_task_wdt_reconfigure()` con `timeout_ms=10000`,
  `idle_core_mask=0x01` (CPU0, igual que la config de plataforma) y
  `trigger_panic=true`. Si la reconfiguración fallara, se mantiene el
  timeout de plataforma (5 s) y se loguea un aviso (degrada sin romper el
  arranque).
- `enableLoopWDT()` para suscribir `loopTask` + feed automático.
- Log `[wdt] watchdog de la task del loop activo (timeout 10 s)`.

### 16.2 - Guard de boot-loop (`a2d75ee`)

`u360gtsWdtBootGuard()` en `src/drivers_esp32p4/system_esp32p4.c` (junto
a `failureMode`): espejo de la filosofía de failureMode (fase 6) pero
para cuelgues del loop en runtime, que failureMode no ve (cada arranque
llega a «Ready!» antes de colgarse).
- Lee `esp_reset_reason()`; si el arranque anterior fue por WDT
  (`ESP_RST_TASK_WDT` o `ESP_RST_INT_WDT`), incrementa `wdt_count` en NVS
  (namespace `u360gts`); un arranque no-WDT (power-on, USB, SW) lo borra.
- Tras **3 reinicios por WDT consecutivos**: halt con feedback (log
  periódico + parpadeo LED0, patrón `failureMode`) en vez de boot-loop
  infinito. Degrada sin romper si NVS no está disponible.
- Llamada en `setup()` después de `u360gts_init()` (NVS ya listo vía
  `esp32_nvs_load`) y antes de `wifi_mgr_init()` (corta el boot-loop antes
  de la init lenta de WiFi, ~3,7 s). Declaración `extern "C"` en main.cpp
  (mismo patrón que `u360gts_init`/`tracker_loop`).

### 16.2 bis - Diagnóstico visible (`bda3320`)

Descubierto durante el test de disparo: la línea de diagnóstico del guard
(«Reinicio por WATCHDOG detectado... consecutivos: N») usaba `ESP_LOGW`,
que la plataforma compila fuera (ver Investigación). Cambiado a
`ESP_LOGE` (un reset por WDT es un error real; mismo nivel que
failureMode y que el mensaje de halt). Evidencia de la causa: en la
captura del boot-loop el halt (`ESP_LOGE`) se veía y el `ESP_LOGW`
inmediatamente anterior no.

### Test de disparo en banco (2026-12-17)

Test temporal (colgar `loopTask` 12 s > timeout 10 s en la primera
iteración de cada arranque), **revertido antes del commit final**.
Captura serie robusta a la reenumeración USB-CDC (script temporal
`com_capture_robust.ps1` en `AppData\Local\Temp\opencode`: al resetear la
placa el handle .NET queda obsoleto y hay que reabrir el puerto;
advertencia: el constructor de 5 argumentos de `SerialPort` no convierte
los enums en PowerShell, usar el de 2 argumentos). Secuencia completa
verificada (`docs/refactor/fase16-wdt-secuencia.log`):

1. **Boot A**: `reset_reason=11` (USB, tras reflashear) → el guard limpia
   `wdt_count` → arranque normal → cuelgue → a los exactamente 10 s:
   `task_wdt: Task watchdog got triggered ... loopTask (CPU 1)` →
   `Aborting.` → panic/reset.
2. **Boot B**: `reset_reason=6` (ESP_RST_TASK_WDT) → contador 1 (< 3) →
   continúa → cuelga de nuevo → WDT.
3. **Boot C**: `reset_reason=6` → contador 2 → continúa → cuelga → WDT.
4. **Boot D**: `reset_reason=6` → contador 3 → **halt**: «BOOT-LOOP por
   WDT: 3 reinicios consecutivos...» + log repetido cada 500 ms
   (parpadeo LED0). La placa queda estable, sin boot-loop infinito.

La limpieza del contador en arranque no-WDT queda probada de rebote: si
el boot A no la hubiera hecho, el boot B habría incrementado de 3 a 4 y
se habría detenido.

Nota de timing: los boots B/C tardaron ~3,3 s en `u360gts_init` (timeout
de `rpc_core`, `Req_GetCoprocessorFwVersion`); en el boot D la init fue
rápida (<0,1 s, esa línea no apareció) y el guard se alcanzó ~100 ms
después de «Initializing u360gts core...». El guard se ejecuta después de
`u360gts_init` en todos los casos; solo varía la duración de la init.

Artefacto NVS: la primera versión del test (gateada por clave `wdt_test`)
llegó a flashear una vez y dejó `wdt_test=1` en NVS. La versión final no
lee esa clave: es data muerta inofensiva (~30 B). No se borra (no merece
una herramienta externa de partición NVS).

### Recuperación y build final

Reflashed el build final (sin test): la placa se recuperó del halt y
arrancó normal (`docs/refactor/fase16-final-boot.log`): `reset_reason=11`
→ el guard limpia el contador → `[wdt] watchdog ... activo` → «Ready!» en
5178 ms (referencia fase 15: 5148 ms; sin regresión).

### Tests

- **T2** por sub-ciclo: 16.1 SUCCESS (1 unidad, 0 errores, 0 warnings);
  16.2 SUCCESS (2 unidades, 0/0); 16.2 bis SUCCESS (2 unidades, 0/0).
- **T3** al cierre: clean build SUCCESS 44,9 s, 162 unidades, 0 errores,
  34 warnings (idénticos a fase-15-fin;
  `docs/refactor/fase16-build.log`).
- **T4**: RAM 53.720 B (sin cambio); flash 1.155.466 B / 1.310.720 B
  (88,2 %; +2.366 B sobre el 1.153.100 B registrado en fase 15:
  `esp_task_wdt_reconfigure` + `enableLoopWDT` + guard + strings);
  firmware.bin 1.184.848 B (fase 15: 1.182.464 B).
- **T5**: flasqueo SUCCESS + arranque completo hasta «Ready!»
  (`docs/refactor/fase16-boot-normal.log` tras 16.1+16.2 y
  `docs/refactor/fase16-final-boot.log` tras el fix bis).
- **T6** funcional: test de disparo del WDT completo (arriba), incluido
  el halt tras 3 reinicios consecutivos y la recuperación posterior.

### Commits

| Commit | Contenido |
|---|---|
| `9148c63` | 16.1: watchdog de la task del loop (reconfigure 10 s + enableLoopWDT) |
| `a2d75ee` | 16.2: guard de boot-loop (contador NVS + halt tras 3) |
| `bda3320` | 16.2 bis: diagnóstico del guard a ESP_LOGE |
| (este commit) | 16.3: cierre - refactor-log + evidencias + tag `fase-16-fin` |

---

## Fase 17 - Bus táctil GT911: timeout finito + recuperación automática (tag `fase-17-fin`)

Bug **reportado por el usuario** (2026-12-17), fuera del plan original:
«cuando la pantalla lleva mucho tiempo encendida, se queda como congelada,
no se puede navegar ni darle a nada hasta reiniciar». Aclaraciones del
usuario: observado **en banco** (placa sola), se recupera solo con **corte
total de alimentación**, y la imagen parece **totalmente parada**.

### Diagnóstico

Revisión de código (main.cpp, hud.cpp, gt911_touch.cpp, driver vendored
esp_lcd_touch_gt911.c, bus_i2c_esp32p4.c, audio_ui.cpp) + fuente del IDF:

1. **Causa raíz**: el driver vendored dialoga con el GT911 vía
   `esp_lcd_panel_io_i2c`, que en IDF 5.2 (`esp_lcd_panel_io_i2c_v2.c:141`
   y `:176`) hace **todas** las transacciones con **timeout -1
   (INFINITO)**. Si el bus se cuelga (ESD/ruido, esclavo dejando SDA en
   bajo, transacción interrumpida - p.ej. un panic-reset del WDT a media
   transacción) o el chip se cuelga, la lectura **bloquea loopTask para
   siempre**: pantalla congelada y sin recuperación (pre-fase-16) -
   cuadra con el síntoma («totalmente parada», solo el corte de
   alimentación la recupera). El WDT de fase 16 cubría ese caso como
   panic-reset, pero no como recuperación.
2. **Cero higiene en la vía táctil**: el wrapper (`gt911_touch::getTouch`)
   ignoraba el resultado de `esp_lcd_touch_read_data()`; sin contador de
   errores, sin recuperación, sin visibilidad. Contraste con el bus del
   MAG (`bus_i2c_esp32p4.c`): contador + `i2c_master_bus_reset()` en
   timeout + display «I2C ERR» en DIAG.
3. **Sin reset hardware posible**: el GT911 de esta placa no tiene
   TP_RST/TP_INT (pins -1): si el chip mismo se cuelga, software no puede
   resetearlo. Lo máximo: mantener el sistema vivo, visible y reintentando.
4. Descartados: máquina de estados del HUD (derivada de la señal viva, no
   puede atascarse), fugas de heap (sin String/malloc por frame; WiFi
   manager limpio), overflow de millis() (deltas con signo/sin signo).

### 17.1 - Reescritura del driver (`576925e`)

`src/touch/gt911_touch.cpp` (API pública intacta salvo `set_rotation`,
eliminado por no tener llamadores - hud_update aplica su propia
transformación de coordenadas):
- Diálogo **directo** con el GT911 vía `i2c_master` (device sobre el bus 0
  de Wire) con **timeout finito de 50 ms** en toda transacción (mismo
  patrón que el bus del MAG). Mismo protocolo y aritmética de bytes que el
  vendored (registro 0x814E, puntos desde 0x814F, clear, punto de 8
  bytes).
- **Salud**: contadores de errores totales y consecutivos. A los 30
  consecutivos (y cada 30) se dispara la escalera de recuperación:
  `i2c_master_bus_reset()` (flush de bus colgado: 9 relojes SCL + STOP) +
  retiro del device + reinicio en ambas direcciones (0x5D/0x14) validando
  PRODUCT_ID (0x8140). Logs vía `Serial.printf` (prefijo `[touch]`;
  ESP_LOG* por debajo de ERROR se compila fuera - fase 16.2 bis).
- **Modo degradado en vez de panic**: si el GT911 no responde al arrancar
  (antes: `ESP_ERROR_CHECK`), el sistema arranca igual (tracking/CLI/WiFi
  siguen funcionando) y la recuperación reintenta en background.
- Getters `gt911TouchGetTotalErrors/GetRecoveries`; línea «TP: ERR:%lu
  REC:%lu» en la página DIAG (verde si la vía nunca ha dado errores),
  gemela del contador I2C del bus MAG.

### 17.2 - Retirada de vendored (`4fb4c73`)

`src/touch/esp_lcd_touch.{c,h}` y `src/touch/esp_lcd_touch_gt911.{c,h}`
(934 líneas): sin ni una referencia funcional tras 17.1 (verificado por
grep; los `esp_lcd_st7701*` del LCD NO se tocan: usan `esp_lcd_panel_io`
del framework por DBI/MIPI). Quedan en el historial de git por si se
necesita volver atrás.

### 17.3 - Test de inyección de fallos (temporal, revertido)

Ventana de 6 s de «GT911 muerto» simulado en `getTouch` (NACK): ejercita
contadores y la escalera completa (bus_reset + reinit reales sobre bus
sano). Captura (`docs/refactor/fase17-inyeccion.log`):
- Arranque: `[touch] GT911 OK en 0x5D` (chip real, driver nuevo).
- 30 errores simulados → `recuperación OK en 0x5D` (×2, ~1 s de
  intervalo): contador, bus_reset, reinit y log verificados.
- Fin de ventana → `[F17TEST] lectura real del GT911 OK tras
  recuperación`: las lecturas reales se reanudan. El sistema nunca se
  congeló; el WDT no intervino.
- Nota de timing: el primer `getTouch` es el `hud_update` del setup
  (~419 ms en tiempo de app); el error `rpc_core` (3,3 s) pertenece a
  `wifi_mgr_init` (coprocesador WiFi hosted), artefacto preexistente de
  banco - `u360gts_init` es rápido. Sin llamadores ocultos de `getTouch`
  (verificado por grep).

### Build final y flasqueo

Inyección revertida; build final flasheado. Arranque normal
(`docs/refactor/fase17-final-boot.log`): `[touch] GT911 OK en 0x5D`, WDT
activo, «Ready!» en 5152 ms (referencia 5148 ms, sin regresión).
**Confirmado por el usuario** (2026-12-17): el táctil físico responde con
normalidad (toques, navegación entre páginas y la línea «TP: ERR:0 REC:0»
en DIAG). La vía I2C al chip también quedó probada por la inyección y la
aritmética de bytes se copió literal del driver vendored.

### Tests

- **T2** por sub-ciclo: 17.1 SUCCESS (3 unidades, 0 errores, 0 warnings);
  17.2 build completo SUCCESS 46,8 s (160 unidades, 0/0).
- **T3** al cierre: clean build SUCCESS 46,4 s, 160 unidades, 0 errores,
  34 warnings (baseline idéntico; `docs/refactor/fase17-build.log`).
- **T4**: RAM 53.728 B (+8: estáticos de salud); flash 1.151.296 B
  (87,8 %; −4.170 B vs fase 16: esp_lcd_touch/panel_io_i2c descartados
  por el linker y retirados); firmware.bin 1.180.848 B (−4.000 B).
- **T5**: flasqueo SUCCESS + arranque completo hasta «Ready!» (arriba).
- **T6**: test de inyección de fallos (arriba). Táctil físico:
  confirmado por el usuario (toques + navegación + línea DIAG «TP»).

### Commits

| Commit | Contenido |
|---|---|
| `576925e` | 17.1: GT911 vía i2c_master con timeout finito + recuperación automática + DIAG |
| `4fb4c73` | 17.2: retirar drivers vendored esp_lcd_touch sin usadores |
| `a604171` | 17.4: cierre - refactor-log + evidencias + tag `fase-17-fin` |
| (este commit) | confirmación por el usuario del táctil físico (T6 completa) |

## Fase 18 - Reducción de flash: poda de código muerto arrastrado del port

Solicitud del usuario tras el cierre de la fase 17: auditar el código innecesario
arrastrado del port u360gts→ESP32 y optimizar para ESP32 **sin perder
funcionalidades**. Punto de partida medido: de los 1.151.296 B de flash, `src/`
aporta 137.561 B (el resto es ESP-IDF/Arduino/WiFi); `-Os` ya es el default de
pioarduino y la PSRAM ya se usa (framebuffer del HUD). La poda real viene de
módulos de Cleanflight que el tracker nunca ejecuta en runtime: vivencia
verificada por grep de llamadores + contribución real del mapa de enlace (nm
pre-gc sobreestima: p.ej. rc_controls 3.033 B nm vs 473 B reales).

Alcance aprobado (usuario, 2026-12-17): **18.1 + 18.2 variante segura** —
`masterConfig` se conserva intacto (los campos quedan sin usar pero la layout
NVS no cambia → cero pérdida de settings del usuario). MAVLink no se poda: la
fase 12 ya purgó 491→235 ficheros y los 221 headers `common/` restantes los
incluye `common.h` incondicionalmente sin emitir código (ahorro: 0 B).

### 18.1 - Renderer OLED + driver UG-2864HSWEG01

**Motivo**: la pantalla de esta placa es el LCD ST7701 + táctil GT911
(`hud.cpp`); la OLED 128x64 original del bus I2C compartido no existe.
`displayInit` no tenía llamadores y `FEATURE_DISPLAY` estaba apagado por
defecto, pero la CLI podía activarlo (`feature DISPLAY +`) → el loop emitiría
tráfico I2C a un panel inexistente en cada iteración (bug latente que queda
eliminado con la poda).

**Eliminado** (68.601 B de fuente; −9.848 B de flash):
- `src/u360gts/io/display.c` / `display.h` (renderer de páginas OLED)
- `src/u360gts/drivers/display_ug2864hsweg01.c` / `.h` (driver del panel)

**Limpieza de referencias** (main.c, serial_cli.c, compass.c, gps.c,
rc_controls.c): `updateFixedPages()`, `displayPageIndex`,
`detection_title_updated`, `displayCliMode()`, `notifyUpdateAt`,
`calib_rotation` y bloques `#ifdef DISPLAY` (`DISPLAY` nunca se definía:
código muerto ya). La tabla `featureNames` se conserva intacta: el mapeo es
posicional (`mask = 1 << i`) y está casado con `features_e`; quitar «DISPLAY»
desplazaría los bits de las features siguientes.

**Reubicaciones** (funcionalidad viva; no se pierde nada):
- Los enums de la máquina de estados del menú (`MENU_*`/`OP_*`) vivían en
  `display.h` → nuevo `src/u360gts/io/menu.h` (único consumidor: main.c).
  El primer build falló con `MENU_ROOT undeclared` y lo hizo visible.
- `menuState`/`indexMenuOption` se definían en `display.c` → ahora se definen
  en main.c (errores `undefined reference` en el enlace; único consumidor:
  main.c, 72 líneas). `maxMenuOptions` no tenía lectores: murió con display.c.
- `telemetry_failed_cs` (tracker/telemetry.c): el reset que hacía display.c era
  irrelevante — `TinyGPS_stats` lo sobrescribe con `_failed_checksum` en cada
  carácter GPS. Semántica conservada.

**Tests**:
- **T2**: build incremental SUCCESS; clean build SUCCESS 45,75 s, **158
  unidades** (−2), 0 errores, **34 warnings (baseline idéntico)**
  (`docs/refactor/fase18.1-build.log`).
- **T4**: RAM 53.376 B (−352); flash **1.141.448 B (87,1 %; −9.848 B vs
  1.151.296)**; firmware.bin 1.171.008 B (−9.840 B).
- **T5**: flasqueo SUCCESS (35,26 s, hash verificado) + arranque hasta
  «Ready!» en **5.138 ms** (referencia 5.152 ms, sin regresión;
  `docs/refactor/fase18.1-boot.log`). Nota de banco: el primer intento de
  flasqueo se colgó 44 min con la placa en pantalla negra (modo bootloader):
  `UnicodeEncodeError` de PlatformIO al volcar por pipe cp1252 sin
  `PYTHONIOENCODING=utf-8`. Muerta la cadena de procesos y reintentado con la
  variable exportada: OK.

### 18.2 - Variante segura: poda de pid/mixer/failsafe (layout NVS intacto)

**Motivo**: módulos arrastrados del port que el tracker nunca ejecuta en
runtime — sin máquina de vuelo: no hay motores, ni lazo PID, ni máquina de
estados de failsafe.

**Eliminados** (1.371 líneas de fuente; −4.622 B de flash):
- `flight/pid.c` (489 l): `pid_controller` nunca se invocaba. La global
  `heading` (la leen frsky.c, MSP_ATTITUDE de serial_msp.c y el status de la
  CLI) se **traslada a imu.c** junto a `inclination`; ningún código vivo la
  escribía (su único escritor estaba en código muerto): vale 0, idéntico a
  antes.
- `flight/mixer.c` (596 l): sin motores ni mezcla de servos; los servos
  pan/tilt los controla `pwmInit` (pwm_esp32p4.c) vía LEDC. `motor[]`/`servo[]`
  nunca se escribían: MSP_MOTOR/MSP_SERVO emiten ahora ceros con **los mismos
  bytes en el aire** (MSP_SERVO sí está en la secuencia TX de
  `sendMspTelemetry`; `s_struct` ya era headSerialReply + bytes crudos).
- `flight/failsafe.c` (286 l): `failsafeUpdateState` sin llamadores; la
  máquina de estados nunca corrió.

**Conservados tras revalidar contra llamadores reales** (el catálogo inicial
los daba por muertos erróneamente):
- `flight/gps_conversion.c`: gps.c llama a `GPS_coord_to_degrees` — su
  supuesta «copia static» está dentro de un bloque de comentario
  (`/* Alex optimization`). El primer build lo hizo visible
  (`undefined reference`) → restaurado.
- `io/rc_curves.c`: config.c:777-779 llama a `generatePitchRollCurve` /
  `generateYawCurve` / `generateThrottleCurve`.
- **Todos los headers** (mixer.h/pid.h/failsafe.h/gps_conversion.h/
  rc_curves.h): `config_master.h`/`config_profile.h` usan motorMixer_t /
  servoMixer_t / failsafeConfig_t / pidProfile_t para definir el layout de
  `master_t`/`profile_t` → **masterConfig intacto, cero pérdida de settings
  del usuario** (requisito de la variante segura).
- Resto del catálogo revalidado y vivo (se conserva): rx.c, battery.c,
  navigation.c (HoTT lee `GPS_distanceToHome`/`GPS_speed`), barometer.c
  (frsky/smartport leen `BaroAlt`), altitudehold.c, lowpass.c, rc_controls.c,
  gyro.c, acceleration.c, beeper.c, rx/pwm.c, mw_stubs.c.

**Ediciones** (todas comentadas «Fase 18.2»):
- `u360gts_init.c`: fuera las decls y llamadas de `mixerInit`/`failsafeInit` y
  el `pwm_params.useServos = isMixerUsingServos()` (pwmInit ESP32P4 ignora ese
  campo: configura siempre los 2 servos pan/tilt vía LEDC).
- `config.c`: fuera `pidSetController`, `useFailsafeConfig`, `mixerUseConfigs`
  y `StopPwmAllMotors` (este dentro de `handleOneshotFeatureChangeOnRestart`,
  función ya muerta: su único llamador está comentado).
- `rx.c`: fuera los avisos `failsafeOnRxSuspend`/`failsafeOnRxResume`; se
  conservan `suspendRxSignal`/`resumeRxSignal` (vivos vía readEEPROM/
  writeEEPROM de config.c).
- `serial_cli.c`: fuera el `mixerResetDisarmedMotors()` no-op de cliExit.
- `serial_msp.c`: MSP_MOTOR/MSP_SERVO → ceros preservando formato.
- `imu.c`: definición de `heading`.

**Arreglo incidental**: config.c contenía dos bytes 0xED huérfanos (una «í»
Latin-1 en comentarios `//////// Nueva Líneas`): el fichero no era UTF-8
válido y el editor se negaba a editarlo. Reparados a C3 AD (UTF-8); el diff
solo toca esas dos líneas de comentario.

**Tests**:
- **T2**: build incremental SUCCESS; clean build SUCCESS 44,03 s, **155
  unidades** (−3), 0 errores, **34 warnings (baseline idéntico)**
  (`docs/refactor/fase18.2-build.log`; incremental: `fase18.2-build-t2.log`).
- **T4**: RAM 52.984 B (−392); flash **1.136.826 B (86,7 %; −4.622 B vs
  18.1)**; firmware.bin 1.166.384 B.
- **T5**: flasqueo SUCCESS (36,67 s, hash verificado) + arranque hasta
  «Ready!» en **4.801 ms** (GT911 OK, audio OK, AP UP, WDT activo;
  `docs/refactor/fase18.2-boot.log`, flasqueo: `fase18.2-flash.log`). Nota de
  banco: en esta sesión `com_boot_measure.ps1` (mantiene RTS asertado) no
  reseteaba la placa; se usó un pulso de RTS de 300 ms
  (`com_boot_pulse.ps1`, en temp).

### Commits (fase 18)

| Commit | Contenido |
|---|---|
| `ecebe41` | 18.1: poda OLED + driver, reubicación menú (`io/menu.h`), log y evidencias |
| `69268fd` | 18.2: poda pid/mixer/failsafe (variante segura), `heading`→imu.c, MSP a ceros, log y evidencias; tag `fase-18-fin` |

## Fase 19 - Fix visual del HUD: bordes redondeados y rosa del rumbo

Solicitud del usuario tras el cierre de la fase 18: los bordes redondeados del
HUD (botones del menú y panel WiFi) presentaban defectos visuales en la
transición recta↔curva. Decisión del usuario: **fix en las primitivas
compartidas de `hud.cpp`** (fase nueva 19, sin módulo de componentes formal);
aceptación = verificación visual en banco.

**Diagnóstico** (lectura de `hud.cpp` + geometría):
1. `draw_round_rect` muestreaba las esquinas por fila con estampados 2×2 en
   dx calculado por fila: junto a la tangencia (r=14) el salto era de ~5,2 px
   por fila → **rotura diagonal** del borde.
2. `draw_circle` con paso fijo de 1°: para la rosa del rumbo (r=148) el arco
   por paso era de 2,58 px > estampado de 2 px → **huecos periódicos** de
   ~0,6 px en el círculo.
3. `fill_round_rect` no tenía huecos (rellena el span completo por fila): la
   clase de defecto estaba solo en el trazado.

**Primer intento (descartado visualmente por el usuario)**: `draw_round_rect`
reescrita como path de arco continuo a radio r−1 con estampados 2×2. Defecto
residual reportado: «escalón» en la tangencia recta↔curva — los estampados
centrados en el arco r−1 sobresalen hasta ~6 px fuera del canto del relleno en
la fila de tangencia (relleno y trazado rasterizan de forma distinta).

**Fix final (aprobado por el usuario en banco, 2026-12-17)**:
- Nuevo `draw_round_border(x, y, w, h, r, borderC, fillC)` (hud.cpp): borde
  por **resta de dos rellenos concéntricos** (técnica estándar sin AA):
  `fill_round_rect` exterior (r, color de borde) + interior (inset 2 px, radio
  r−2, centros de esquina concéntricos en x+r, y+r; color de relleno). El
  borde **es** el canto del relleno: misma primitiva, misma rasterización por
  filas → banda uniforme de 2 px sin huecos ni escalón en la tangencia;
  elimina toda la clase de defecto. Geometría verificada: botón mínimo 92×60
  → radio interior 12 encaja siempre; `fill_round_rect` ya clampéa r y
  `fill_rect` retorna con w/h ≤ 0 (casos degenerados seguros).
- `draw_circle` con **pasos adaptativos** (`n = r*6.5`, mín 64): cuerda ≤ ~1 px
  y estampados 2×2 consecutivos siempre se solapan → rosa del rumbo (r=148)
  continua. Se conserva del primer intento (no generó queja del usuario).
- `draw_round_rect` **eliminada** (muerta tras el refactor; sus dos únicos
  consumidores —`draw_button` y el panel WiFi de `render_wifi_page`— pasan ahora
  por `draw_round_border`). El comentario histórico de fase 14 (~línea 349) que
  la menciona se deja tal cual.
- Coste: el borde duplica el relleno por botón; irrelevante con el límite de
  redibujado de 250 ms (4 fps) + eventos táctiles de `hud_update`.

**Tests**:
- **T2**: clean build SUCCESS 44,55 s, **155 unidades** (idéntico a 18.2: la
  fase no añade/quita ficheros), 0 errores, **34 warnings (baseline idéntico)**
  (`docs/refactor/fase19-build.log`).
- **T4**: RAM 52.984 B (idéntica); flash **1.136.574 B (86,7 %; −252 B vs
  18.2)**; firmware.bin 1.166.064 B.
- **T5**: flasqueo SUCCESS (36,03 s; `Hash of data verified` en los 4
  segmentos; `docs/refactor/fase19-flash.log`) + arranque hasta «Ready!» en
  **≈4,1 s** desde el pulso de RTS de 300 ms (`com_boot_pulse.ps1`; GT911 OK,
  audio OK, AP UP, WDT activo; `docs/refactor/fase19-boot.log`). Ruido
  conocido de placa (no fase 19): `rpc_core`/`hostedHasUpdate` en el handshake
  del coprocesador — ya presente en el boot de 18.2.
- **Cadena de hash del binario**: el binario flasheado (SHA256 `4EEF063E…`)
  procede de la build incremental del fuente final; un rebuild posterior a un
  fix de comentario (typo «exactly»→«exactamente», sin efecto en código
  máquina) reprodujo **el mismo hash**. El clean rebuild regenera los
  metadatos del ELF y su firmware.bin lleva otro SHA (`3EAEE2BE…`) porque
  esptool incrusta el SHA256 del ELF en la imagen (`--elf-sha256-offset
  0xb0`); métricas de código idénticas.
- **Verificación visual del usuario** (aceptación): bordes de botones limpios
  (tangencia sin escalón ni rotura), rosa del rumbo continua, panel WiFi OK.

### Commits (fase 19)

| Commit | Contenido |
|---|---|
| `78ffcdc` | Fix visual HUD: `draw_round_border` (resta de rellenos), `draw_circle` adaptativo, log y evidencias; tag `fase-19-fin` |

### Nota: reescritura de autoría a noreply (GH007) — 2026-12-17

Para poder subir la rama al fork público `Amigache/u360gts` se reescribieron
los 89 commits de la rama (fases 0–19) con `git filter-branch`: el
author/committer pasó de `amigache@hotmail.com` (correo privado en GitHub; el
push a un repo público se rechazaba con GH007) a
`26549315+Amigache@users.noreply.github.com`. Consecuencias:

- Todos los hashes de la rama cambiaron (punta de la fase 19 reescrita:
  `78ffcdc`, era `2c9ac36`); las referencias de este log se actualizaron a los
  hashes nuevos.
- Los tags `fase-*` señalan ahora los commits reescritos (mismos nombres).
- La historia anterior al puerto ESP32-P4 (Guillesan/upstream) no se tocó: su
  borde (`8f4f3e1`) y hashes siguen siendo válidos.
- Los ficheros de evidencia (`docs/refactor/*.log`) son registros del momento
  de la prueba: no se alteraron.

---

## Port de la UI al sistema LVGL (rama `feat/ui-lvgl`)

Continuación post-fases (fuera del plan original): sustitución del HUD
artesanal (`hud.cpp`, ~1.150 líneas de rasterización manual sobre
framebuffers PSRAM) por **LVGL 9.6.1**, con port fiel de la UI existente:
mismas páginas (HUD, MENU, SETTINGS, DIAG, WIFI, WIFI SCAN, PASS), misma
geometría (tabla `hud_btn_t`), colores, interacción y sonidos; layout NVS
intacto → cero pérdida de settings. Predecesor: spike de viabilidad
(`docs/spike-lvgl.md`, rama `spike/lvgl-demo`, commits `b6f400d`/`7be0baa`).
Documentación completa del port: `docs/port-ui-lvgl.md`.

### Sub-commits

| Sub-commit | Hash | Contenido |
|---|---|---|
| C1 | `3e179ef` | Núcleo LVGL (`src/ui/`: `ui_lvgl.cpp/h`, `ui_internal.h`, `ui_pages.cpp`), página HUD; fuera el código del spike (`lvgl_spike.cpp/h`); enganche `ui_lvgl_init`/`ui_lvgl_loop` en `main.cpp` |
| C1 fix | `895ea33` | Dos bugs de render detectados en banco: stride de franjas en bytes (no píxeles) y buffers de canvas en RGB565 crudo (`uint16_t`) |
| C2 | `bf5d3e0` | Páginas MENU y SETTINGS (+ helpers de `ui_internal.h`, timers de página) |
| C3 | `6582172` | Páginas DIAG y WIFI (servos, contadores, acentos wifi) |
| C4 | `e2a4f68` | Páginas WIFI SCAN y PASS, teclado QWERTY (bucle de `lv_button`) y **fix del pool LVGL en PSRAM** (`u360_lv_mem_pool_alloc`, 192 KB) |
| C5 | `89f5fe2` | Limpieza: fuera `hud.cpp`/`hud.h` (1.164 líneas, dead code), docs del port, corrección de comentarios |
| C6 | `777ef7c` | Podado de restos de la vieja UI: 6 métodos muertos del wrapper LCD + comentarios obsoletos (métricas idénticas) |

### Decisiones clave (detalles en `docs/port-ui-lvgl.md`)

- Display `lv_display_create(480,800)` + `lv_display_set_rotation(90)` →
  lienzo lógico 800×480. La rotación por matriz de 9.6 solo existe en
  DIRECT/FULL, así que el render es **PARTIAL** (franjas lógicas 800×24 =
  38.400 B de RAM interna) y el `flush_cb` rota cada franja
  lógica→física con la misma transformación que `blit_rotated()` del HUD
  artesanal (CCW default: `px=479-ly`, `py=lx`; CW flip: `px=ly`,
  `py=799-lx`), bliteando con `lcd_draw_bitmap`.
- Táctil: coords crudas del GT911; `lv_indev_set_ccw` (CCW, orientación
  por defecto) / `lv_indev_clear_ccw` (CW, flip 180). `ui_set_flip180()`
  invalida la screen entera: sin ello quedaban artefactos fantasma al
  rotar (bug de C2).
- Rosa de los vientos (canvas 300×300, 180 KB PSRAM) e icono wifi
  (44×44): buffers `uint16_t` RGB565 crudos, redraw gateado por cambio
  (rumbo ≥0,2° / estado wifi).
- Refresco gateado por cambio: en 9.6 los setters de label/estilo
  invalidan siempre → `ui_label_set_if_changed` + cachés por página;
  `ui_button_set_accent()` es no-op mientras el botón flashea; los
  callbacks de página **no** pre-sincronizan las cachés del timer
  (bug del label AP congelado, C2).
- Fuentes Montserrat 16/20/28 (mapean los scales 2/3/4 del font 5×7);
  la 14 apagada. Widgets: button/label/canvas; bar/slider desactivados.
- Sonidos fieles al antiguo `trigger_flash`: confirmación solo id 16, el
  resto tap (incl. SAVE de CFG id 49).

### C4 — crash por agotamiento del pool builtin (diagnóstico y fix)

El pool TLSF builtin de LVGL 9.6 es un array estático de 64 KB en .bss
interna (`work_mem_int`, `LV_MEM_SIZE` default 65536). SCAN+PASS (~120
objetos nuevos, contados: SCAN 33 + PASS 90; el teclado QWERTY solo
~76) lo agotaban: el `lv_malloc` de las máscaras de radio del renderer SW
devolvía NULL (sin comprobar en `lv_draw_sw_fill.c:85`) y
`lv_memset(NULL)` crasheaba — Guru Store access fault determinista ~0,4 s
después de Ready (`ui_lvgl_loop` corre en `loop()` tras setup; el primer
fill redondeado del primer redraw), MTVAL=0. Backtrace decodificado con
`riscv32-esp-elf-addr2line`: `lv_memset ← lv_draw_sw_fill ←
lv_draw_mask_radius`.

Fix: `LV_MEM_POOL_ALLOC` → `u360_lv_mem_pool_alloc()` con pool de 192 KB
en PSRAM (fallback interna). Bonus: libera los 64 KB de .bss para el heap
del sistema — RAM estática 96.768 → 54.992 B. Descartadas alternativas
(lazy-build de objetos, reducir el teclado) por innecesarias con PSRAM
sobrada.

### Tests y validación en banco

- **T2**: clean build SUCCESS 123,66 s, 0 errores, **34 warnings
  (baseline idéntico a 18.2/19**: MAVLink packed + volatile; **0 del
  módulo ui**), RAM **54.992 B (16,8 %)**, flash **1.416.606 B (21,6 %)**
  (`docs/refactor/ui-port-c5-build.log`). Nota: el clean build compila
  una fuente que difiere del commit final solo en dos comentarios
  (corregidos durante el build, sin efecto en el binario); el rebuild
  incremental posterior reproduce las mismas métricas (SUCCESS).
- **T5**: flasqueo + arranque post-limpieza (COM49, pulso RTS 300 ms):
  GT911 OK 1.020 ms, audio OK 1.050 ms, **UI LVGL init OK 1.174 ms**
  (lógico 800×480 rot90, buffer 38.400 B, partial), AP UP 4.844 ms,
  **Ready 4.906 ms**, WDT activo; 15 s de runtime sin crashes ni
  warnings de LVGL (ruido conocido de placa `rpc_core`/`hostedHasUpdate`
  a ~4,1 s) (`docs/refactor/ui-port-c5-boot.log`).
- **Validación visual por sub-commit** (usuario): C1 brújula + icono wifi
  (tras el fix de stride/canvas); C2 label AP y artefactos de rotación
  180° corregidos; C3 «todo bien, seguimos» (servos, acentos wifi,
  contadores); C4 «se ve todo correcto» (tras el fix del pool; sin Guru
  en 16 s).

### Métricas del port

| Métrica | Baseline `3f2b64b` (HUD artesanal) | Port UI LVGL | Delta |
|---|---|---|---|
| RAM interna | 53.624 B (16,4 %) | 54.992 B (16,8 %) | +1.368 B |
| Flash (programa) | 1.142.412 B | 1.416.606 B (21,6 % de 6,25 MB) | +274.194 B |
| PSRAM UI | 1,5 MB (2 framebuffers de 768 KB) | ~222 KB canvas + 38,4 KB franja + pool 192 KB | −1,5 MB |
| Arranque hasta «Ready!» | ~4,1 s | ~4,9 s | init LVGL instantáneo (1.174 ms); la diferencia es el handshake del coprocesador WiFi |

El delta de flash es el coste de LVGL + Montserrat 16/20/28; cabe con
holgura en la partición de app de 6,25 MB (`default_16MB.csv`, ver
`docs/spike-lvgl.md`). La RAM interna apenas sube porque el pool de LVGL
vive en PSRAM (y encima libera los 64 KB .bss del builtin).

### Borrado de `hud.cpp`/`hud.h` (C5)

Dead code completo tras C4: sus únicos símbolos no estáticos
(`hud_init`/`hud_update`) no los llamaba nadie (C1 enganchó
`ui_lvgl_init`/`ui_lvgl_loop`); todas las `hud_*` que consume la UI las
define `hud_bridge.c`; `get_proto_name` ya estaba portado a
`ui_pages.cpp`; el único includer de `hud.h` era `hud.cpp`. El linker ya
lo descartaba (métricas idénticas antes/después del borrado). 1.164
líneas fuera; `hud_bridge.c` sobrevive (define el puente con el núcleo).

### Podado final del wrapper LCD (C6)

Auditoría «cero restos de la vieja UI» pedida por el usuario tras C5.
Verificado con `nm` sobre `firmware.elf`: el binario ya estaba limpio
(los métodos muertos ya los descartaba el linker por gc-sections).
Fuera del fuente `st7701_lcd.cpp/h`: `draw16bitbergbbitmap`, `te_on`,
`te_off` (era del HUD artesanal: blit de bitmaps y sincronía tearing),
`width`, `height`, `get_handle` + struct `bsp_lcd_handles_t` (accesores
BSP sin llamadores). Sobrevive lo vivo: `begin`/`example_bsp_*`,
`lcd_draw_bitmap` (flush_cb de LVGL) y `fillScreen` (limpieza de
arranque en main.cpp). Comentarios obsoletos actualizados (main.cpp,
gt911_touch.h, platformio.ini, wifi_manager.h). Verificado que no hay
que podar: `hud_bridge.c` (16 funciones con llamadores en la UI),
`io/menu.h` (enums de la máquina de menús del núcleo — botones
físicos, linaje tracker), `audio_ui.h`, `pins_config.h`,
`UDP_PORT_ELRS/MLRS` (los muestra la página WIFI) y las asignaciones
PSRAM (solo las del port). Build SUCCESS con métricas **idénticas** a
C5 (RAM 54.992 B / flash 1.416.606 B): poda de fuente muerto, sin
cambio de código máquina.

### Investigación forense paralela — reinicio por Task WDT (18-dic)

Evento aislado «pantallazo celeste + reinicio» en reposo (página MENU), una vez,
con la build del port LVGL (`12d328b`). Investigación sin fases propias, en
paralelo al port. Veredicto: **pánico por Task Watchdog** (`loopTask` CPU 1 no
alimentó >10 s); descartados brownout (detector nivel 7 no disparó) y crash de
memoria. Decodificado el volcado de la partición coredump (0xFF0000, formato
ELF): las 13 tareas de trabajo estaban bloqueadas sanamente, IDLE0/1 en WFI y
`loopTask` a mitad de yield → firma de **colapso del planificador FreeRTOS**
(clase esp-idf#18743, WiFi STA de fondo), no bug de la aplicación. Descartado
el livelock de caché esp-idf#19369 (requiere IDF ≥6.1; el build es IDF 5.4.0).
Informe completo: `docs/forense-wdt-celeste.md`.

Mitigación aplicada en `src/wifi_manager.cpp`: **backoff exponencial de
reintentos del STA** 15 s → 30 s → 60 s (tope), reiniciado al conectar o en
reconexión del usuario; fuera el recorte de ~3 s que se hacía al perder el
enlace. La presión de fondo pasaba de ~4 a ~1 intentos/min en régimen estable
(el STA `DIGIFIBRA-xZYF` no existía: NO_AP_FOUND cíclico). Build SUCCESS,
RAM 54.992 B / flash 1.416.622 B (+16 B). El Task WDT se mantiene activo
(es la red de seguridad que funcionó).

### Pendiente (hardware, no bloqueante)

- SET/RESET HOME con setup real de antenas.
- Compass heading a 400 kHz (requiere MAG en JP1).
- Validación RX con telemetría real.
