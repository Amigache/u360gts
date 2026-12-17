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
- `7000fc7` — `fix(lcd): reorder designated initializers for ESP-IDF 5.5`
- `46fc315` — `build: add idf_component.yml manifest (idf >= 5.1)`
- `1602e08` — `docs: add code audit and refactoring plan`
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