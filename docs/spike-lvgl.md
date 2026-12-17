# Spike de viabilidad: LVGL en la Guition JC4880P443 (ESP32-P4)

Rama: `spike/lvgl-demo` (desde `3f2b64b`, merge de PR #1). Fecha: 2026-12-17.
Estado: **sustituido** — la migración real se hizo en la rama `feat/ui-lvgl`
(sub-commits C1-C5): la UI completa (HUD/MENU/SETTINGS/DIAG/WIFI/SCAN/PASS)
fue portada a LVGL y el HUD artesanal eliminado. Documentación del port:
`docs/port-ui-lvgl.md`. Este fichero queda como registro histórico del spike
de viabilidad.

## Objetivo

Medir el coste real (flash, RAM, arranque) y la fluidez de LVGL como toolkit
de widgets para sustituir el HUD artesanal (`hud.cpp`), sobre el panel
ST7701 480×800 (MIPI-DSI) y el táctil GT911 ya integrados.

## Qué se construyó

Integración manual mínima (sin `esp_lvgl_port`), sobre los drivers existentes:

- `include/lv_conf.h`: config reducida de LVGL 9.6.1 (RGB565, tick desde
  `millis()` vía `LV_TICK_CUSTOM`, subset de widgets button/label/bar/slider,
  una fuente Montserrat 14, log de warnings).
- `src/lvgl_spike.cpp/.h`: `lv_display_create(480, 800)` en orientación
  nativa vertical (sin rotación: el HUD artesanal rota 800×480→480×800, pero
  LVGL renderiza directo en portrait), render **partial** con buffer de
  480×40 líneas (38.400 B internal RAM), `flush_cb` = blit 1:1 con
  `lcd_draw_bitmap`, indev pointer envolviendo `gt911_touch::getTouch()`
  (las coords crudas del GT911 ya están en portrait 480×800; la
  transformación de `hud.cpp` solo existe porque el HUD es landscape).
- Demo de 2 páginas: contador + barra + slider + transición con animación
  `MOVE_LEFT`/`MOVE_RIGHT` + label de flashes/s (medición de fluidez).
- `src/main.cpp`: el spike toma la pantalla en vez del HUD (`hud_init` no se
  llama → se ahorran los 2 framebuffers PSRAM de 768 KB).
- `platformio.ini`: `lib_deps = lvgl/lvgl@9.6.1`, `-DLV_CONF_INCLUDE_SIMPLE`,
  `-I include`, `lib_ignore = SPI/SD/LittleFS`, y tabla de particiones
  `default_16MB.csv` + `board_upload.flash_size = 16MB` (ver más abajo).

## Mediciones

| Métrica | Baseline `3f2b64b` | Spike LVGL | Delta |
|---|---|---|---|
| Flash (programa) | 1.142.412 B (87,2 % de 1,25 MB) | 1.327.218 B (20,3 % de 6,25 MB) | **+184.806 B** |
| RAM (dram) | 53.624 B (16,4 %) | 96.912 B (29,6 %) | **+43.288 B** |
| PSRAM framebuffers | 768 KB (fb + fbOut del HUD) | 0 (el spike no los alloca) | −768 KB |
| Arranque hasta `Ready!` | ~4,1 s | ~4,75 s | +~0,6 s* |
| Boot-loop / WDT | no | no (15 s estables) | — |

\* El init de LVGL en sí es instantáneo (la línea `LVGL init OK` sale en la
misma marca que audio, ~1,05 s); la diferencia de `Ready!` cae del lado del
handshake del coprocesador WiFi (ruido conocido `rpc_core` a ~3,9 s), no de
LVGL.

Nota: el spike **conserva** `hud.cpp` compilado (~13 KB) aunque no se invoca;
en una migración real el HUD se sustituiría y ese coste se recuperaría. La
config del spike desactiva casi todos los widgets: con el set completo
(keyboard, list, chart, msgbox…) el coste de flash sería mayor.

### Tabla de particiones

La placa trae **16 MB de flash** (verificado con `esptool flash_id`), pero la
tabla por defecto de la plataforma (`default.csv`) solo usa 4 MB y deja
1,25 MB por slot de app: LVGL no cabía (+55 KB de overflow en checkprogsize).
Se usó `default_16MB.csv` (incluido en el core Arduino,
`tools/partitions/`), que mantiene `nvs @ 0x9000` y `otadata @ 0xE000`
**intactos** (cero pérdida de settings NVS) y amplía app0/app1 a 6,25 MB.
El proyecto no usa OTA ni SPIFFS, así que no hay riesgo funcional.

## Tropiezos encontrados (relevantes para la migración)

1. **Firma del flush_cb en 9.6.1**: `lv_display_flush_cb_t` es
   `(disp, const lv_area_t *area, uint8_t *px_map)` — NO la firma
   `(disp, buf, x1, y1, x2, y2)` de las docs de 9.0-9.2. El buffer llega
   tight-packed (stride = ancho del área), compatible con
   `esp_lcd_panel_draw_bitmap`.
2. **`LV_COLOR_DEPTH` deprecado** en 9.6: usar `LV_COLOR_FORMAT_DEFAULT`.
3. **Guards fuera de `lv_conf_internal.h`**: `LV_FONT_MONTSERRAT_14_ALIGNED`
   (fuente de benchmark, stride 16 B + FontAwesome, ~30 KB) trae default 1 en
   su propio `.c`; hay que apagarlo a mano en `lv_conf.h`.
4. **LDF escanea includes textualmente** (ignora `#if`): los glue files de
   LVGL (`lv_fs_arduino_sd.cpp` → `<SPI.h>`/`<SD.h>`,
   `lv_fs_arduino_esp_littlefs.cpp` → `<LittleFS.h>`) hacen que PlatformIO
   enlace esas libs; la librería Arduino SPI saca `esp32-hal-spi.c` del
   archive y **choca en el link** con los stubs
   `src/drivers_esp32p4/adc_spi_stubs_esp32p4.c` (multiple definition de
   `spiTransfer`/`spiTransferByte`). Solución: `lib_ignore = SPI SD
   LittleFS` (el proyecto no las usa).
5. **Dependencias de widgets**: desactivar un widget puede romper la config
   si otro depende de él (p. ej. SPINBOX→TEXTAREA, SCALE→LINE); hay que
   apagarlos de forma consistente.
6. **Widgets de fuentes/blend**: `LV_DRAW_SW_SUPPORT_RGB565_SWAPPED`,
   `ARGB8888(+PREMULTIPLIED)`, `XRGB8888` vienen de `LV_USE_DRAW_SW` (=1);
   apagarlos ahorró ~39 KB (con la fuente aligned).
7. **`lv_display_create()` crea una screen default vacía y la deja activa**
   (`lv_display.c`: `act_scr = lv_obj_create(NULL)`); las screens propias hay
   que cargarlas con `lv_screen_load()`. Síntoma: LVGL renderiza la screen
   default (fondo claro del tema) → **pantalla en blanco** aunque todo lo
   demás funcione.
8. **`LV_TICK_CUSTOM` ya no existe en 9.6** (define no-op silencioso): sin
   tick, ningún timer vence y no hay refresco. La API es
   `lv_tick_set_cb(cb)`; el spike engancha `millis()` desde código.
   (Verificado: `LV_USE_GPU` tampoco existe; el renderer SW es
   `LV_USE_DRAW_SW` y el PPA es `LV_USE_PPA`, default 0.)

### Diagnóstico en banco (serpiente serial)

El spike imprime `[lvgl-spike] flashes en 1 s: N` cada segundo (contador de
flushes). Patrones verificados con el fix:

- `0` el primer segundo (los timers no corren durante `setup()`; el primer
  `lv_timer_handler` ocurre al entrar en `loop()`).
- `20` el segundo siguiente: render inicial de pantalla completa = 20 franjas
  de 480×40 (800/40) → render partial + blit correctos.
- `1` por segundo en pantalla estática (solo se invalida el label de fps).
- Ráfgares >100/s corresponden a interacción táctil.

## Log de arranque verificado (banco, COM49)

```
   738 ms | [u360gts-p4] Booting... reset_reason=11
  1016 ms | [touch] GT911 OK en 0x5D
  1047 ms | [audio] ES8311 + NS4150 ready
  1047 ms | [lvgl-spike] LVGL init OK: 480x800 RGB565, buffer 38400 B, partial mode
  1047 ms | [u360gts-p4] Initializing u360gts core...
  3935 ms | E (3262) rpc_core: Response not received ... (ruido conocido)
  4723 ms | [wifi] AP u360gts-P4 UP (192.168.50.1)
  4754 ms | [u360gts-p4] Ready!
```

Sin warnings de LVGL (log de WARN activo), sin boot-loop, WDT alimentado.

## Pendiente

- [ ] Prueba física: respuesta del táctil (GT911 crudo directo a LVGL),
  fluidez de la transición animada, aspecto del render (stride del blit).
- [ ] Decisión de migración: con estos números, LVGL cabe con holgura en la
  flash de 16 MB (partición de app ampliada); el cuello de botella real
  (1,25 MB) era un artefacto de la tabla por defecto de 4 MB.
- [ ] Evaluar `esp_lvgl_port` v2.9 (MIPI-DSI full-refresh + PPA del P4) en
  una segunda iteración si la fluidez con render CPU puro se queda corta.