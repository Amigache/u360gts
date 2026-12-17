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