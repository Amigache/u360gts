# Port de la UI al sistema LVGL 9.6.1 — u360gts ESP32-P4

Rama: `feat/ui-lvgl` (desde `3f2b64b`, merge de PR #1). Fecha: 2026-12-17.
Estado: **completado (C1-C5) y validado en banco**. Predecesor: spike de
viabilidad (`docs/spike-lvgl.md`, rama `spike/lvgl-demo`).

## Objetivo y criterio de fidelidad

Sustituir el HUD artesanal (`hud.cpp`, ~1.150 líneas de rasterización manual
sobre framebuffers PSRAM) por **LVGL 9.6.1** sobre los mismos drivers
(ST7701 MIPI-DSI + táctil GT911), con **port fiel** de la UI existente:

- Las mismas páginas: HUD, MENU, SETTINGS, DIAG, WIFI, WIFI SCAN y PASS.
- Misma geometría (tabla `hud_btn_t` del HUD original), mismos colores,
  mismos acentos y banners, misma semántica de acción por botón.
- Misma lógica de interacción (feedback verde de pulsación, flash de
  confirmación, teclado QWERTY del campo PASS).
- Mismos sonidos: fieles al antiguo `trigger_flash` — beep de **confirmación
  solo en el id 16**; el resto son tap (incluido el SAVE de CFG, id 49).
- **Layout NVS intacto**: cero pérdida de settings al flashear.

## Arquitectura

### Display y rotación

El panel es un ST7701 de 480×800 (físico vertical); la UI es landscape
800×480 (el HUD artesanal rotaba el framebuffer a mano). Estrategia:

- `lv_display_create(480, 800)` + `lv_display_set_rotation(90)` → LVGL
  trabaja con un **lienzo lógico de 800×480**; el código de páginas escribe
  coordenadas lógicas sin ocuparse de la rotación.
- La rotación por matriz de LVGL 9.6 **solo existe en los modos DIRECT y
  FULL** (verificado en `lv_display.c`), incompatibles con el render partial
  por falta de RAM; por eso se usa render **PARTIAL** y la rotación se hace
  a mano en el `flush_cb`: cada franja lógica se transforma a coordenadas
  físicas con la misma transformación que usaba `blit_rotated()` del HUD
  artesanal (CCW default: `px = 479 - ly`, `py = lx`; CW flip: `px = ly`,
  `py = 799 - lx`) y se blita con `lcd_draw_bitmap`.
- Buffer de render: franjas lógicas de **800×24 = 38.400 B en RAM interna**
  (velocidad de render); buffer temporal de franja rotada del mismo tamaño
  máximo en **PSRAM** (el blit DMA del DSI ya leía de PSRAM en el HUD
  artesanal sin problema).

### Táctil

Las coords del GT911 llegan crudas en portrait 480×800 (ya no hay
transformación manual como en el HUD). LVGL las rota solo según el display;
el mapeo se fija con las APIs públicas de 9.6:

- `lv_indev_set_ccw(indev)` → mapeo CCW (`lx = ry`, `ly = 479 - rx`): la
  orientación por defecto del HUD.
- `lv_indev_clear_ccw(indev)` → mapeo CW (`lx = 799 - ry`, `ly = rx`): el
  flip 180°.

`ui_set_flip180()` cambia el mapeo del indev **e invalida la screen entera**:
sin la invalidación completiva quedaban artefactos fantasma de los frames
anteriores al rotar (bug detectado en C2).

### Canvas: rosa de los vientos e icono wifi

Los dos dibujos custom del HUD (rosa 300×300 centrada en (178,262) e icono
wifi 44×44 centrado en (664,34)) son `lv_canvas` con buffers `uint16_t`
RGB565 **crudos** en PSRAM (rosa: 180 KB; icono: 3,9 KB):

- Ojo: los buffers de canvas se rellenan con píxeles RGB565 crudos; `lv_color_t`
  es un struct de 3 bytes (b,g,r) y el constructor `C565()` solo sirve para
  estilos (colores de LVGL), no para el contenido del canvas.
- Redraw **gateado por cambio**: la rosa solo se redibuja cuando el rumbo
  cambia ≥ 0,2°; el icono wifi, cuando cambia el estado de conexión.

### Fuentes y widgets

- Fuentes Montserrat **16 (default), 20 y 28**: mapean los scales 2/3/4 del
  font 5×7 del HUD artesanal. La 14 queda apagada (ahorro de flash).
- Widgets activados: button, label y **canvas** (rosa/icono). Bar y slider
  desactivados (el HUD no los usa).

### Refresco gateado por cambio

En LVGL 9.6 `lv_label_set_text` y los setters de estilo **invalidan siempre**
(no hay comparación interna). Como hay timers de página que refrescan
valores periódicamente, tocar un label con el mismo texto provocaría un
redibujo completo innecesario. Regla del port:

- Labels y acentos/colores solo se tocan **al cambiar el valor**:
  `ui_label_set_if_changed` + cachés de último valor por página.
- Los callbacks de página **no** pre-sincronizan las cachés del timer de
  update (bug del label AP congelado detectado en C2: el callback escribía
  la caché con el valor viejo y el timer dejaba de refrescar).
- `ui_button_set_accent()` es **no-op mientras el botón flashea**
  (`ui_button_is_flashing()`): los timers de página no pisan el feedback
  verde de pulsación.

### Teclado QWERTY (página PASS)

Fiel al original: teclado construido como **bucle de `lv_button`** (no
`lv_keyboard`, que no existe en el subset ni replicaría la disposición).
~70 objetos solo el teclado.

### Memoria: pool de LVGL en PSRAM (fix de C4)

El pool TLSF builtin de LVGL 9.6 es un **array estático de 64 KB en .bss
interna** (`work_mem_int`, `LV_MEM_SIZE` default 65536). Las páginas SCAN+PASS
(~120 objetos nuevos; el teclado QWERTY solo ~76) lo agotaban: el `lv_malloc`
de las máscaras de radio del renderer SW devolvía **NULL sin comprobar**
(`lv_draw_sw_fill.c:85`) y el primer fill redondeado crasheaba
(`lv_memset(NULL)` → Guru Store access fault ~0,4 s después de Ready, ya que
`ui_lvgl_loop` corre en `loop()` tras setup).

Fix: `LV_MEM_POOL_ALLOC` en `lv_conf.h` redirige al pool a
`u360_lv_mem_pool_alloc()` (`ui_lvgl.cpp`): `heap_caps_malloc` de
**192 KB (`LV_MEM_SIZE`) en PSRAM con fallback a interna**. Bonus: libera los
64 KB de .bss para el heap del sistema (WiFi/tareas) — RAM interna 96.768 →
54.992 B. Se descartaron alternativas (lazy-build de objetos, reducir el
teclado) por innecesarias con PSRAM sobrada.

El diagnóstico se hizo decodificando el backtrace del Guru con
`riscv32-esp-elf-addr2line` (toolchain de PlatformIO):
`lv_memset ← lv_draw_sw_fill ← lv_draw_mask_radius`.

### Limpieza final (C5): fuera `hud.cpp`/`hud.h`

Tras C4, el HUD artesanal era dead code completo:

- Sus únicos símbolos no estáticos (`hud_init`/`hud_update`) no los llamaba
  nadie (C1 enganchó `ui_lvgl_init`/`ui_lvgl_loop` en `main.cpp`).
- Todas las `hud_*` que la UI consume las define `hud_bridge.c` (protocolo,
  cal, offsets, baud, features, `has_mag`); `get_proto_name` ya estaba
  portado a `ui_pages.cpp`; el único includer de `hud.h` era `hud.cpp`.
- El linker ya lo descartaba (métricas idénticas antes y después del
  borrado), pero el fichero (~1.164 líneas) se eliminó para que la fuente
  refleje la realidad.

## API de LVGL 9.6.1 verificada en fuente

Las docs públicas de 9.0-9.2 inducen a error; todo lo siguiente se verificó
en `.pio/libdeps/esp32-p4/lvgl/`:

| Punto | Realidad en 9.6.1 |
|---|---|
| `flush_cb` | `(disp, const lv_area_t *area, uint8_t *px_map)`, buffer tight-packed |
| `LV_TICK_CUSTOM` | **No existe** (define no-op silencioso); usar `lv_tick_set_cb(cb)` |
| `lv_display_create()` | Crea una screen default vacía **y la activa** (pantalla en blanco si no se carga la propia) |
| Rotación por matriz | Solo modos DIRECT/FULL; en PARTIAL hay que rotar en el flush |
| Getters hor/ver | Se invierten con rotación 90/270 |
| `lv_indev_set_ccw` / `lv_indev_clear_ccw` | Públicas; mapeo de coords del indev |
| `lv_canvas_set_buffer` | `(obj, buf, w, h, color_format)` |
| `lv_obj` | Clickable por defecto (`obj->clickable = 1` en el constructor): `LV_EVENT_PRESSED` sin flags extra |
| `lv_draw_buf_width_to_stride` | Devuelve **bytes** (indexar como píxeles RGB565 exige /2) |
| `lv_color_t` | Struct de 3 bytes (b,g,r), no un entero |
| Ocultar objetos | `lv_obj_set_hidden`/`lv_obj_is_hidden` (add/clear_flag HIDDEN deprecados) |
| `lv_timer_cb_t` | `void (*)(lv_timer_t *)` → adaptadores lambda para updates `void(void)` |

## Métricas

| Métrica | Baseline `3f2b64b` (HUD artesanal) | Port UI LVGL |
|---|---|---|
| RAM interna (dram) | 53.624 B (16,4 %) | **54.992 B (16,8 %)** |
| Flash (programa) | 1.142.412 B | **1.416.606 B (21,6 % de 6,25 MB)** |
| PSRAM UI | 1,5 MB (2 framebuffers de 768 KB del HUD) | ~222 KB (rosa 180 KB + icono 3,9 KB + franja rotada 38,4 KB) + pool LVGL 192 KB |
| Arranque hasta «Ready!» | ~4,1 s | ~4,9 s (init LVGL instantáneo: 1.174 ms; la diferencia es el handshake del coprocesador WiFi) |

El delta de flash (+274 KB) es el coste de LVGL + Montserrat 16/20/28; cabe
con holgura en la partición de app de 6,25 MB (`default_16MB.csv`, ver
`docs/spike-lvgl.md`). La RAM interna apenas sube (+1.368 B) porque el pool
de LVGL vive en PSRAM.

## Validación en banco (COM49)

Por sub-commit, con confirmación visual del usuario:

| Sub-commit | Verificación |
|---|---|
| C1 (`3e179ef`) + fix (`895ea33`) | Usuario confirmó brújula (rosa) e icono wifi correctos tras el fix de stride/canvas |
| C2 (`bf5d3e0`) | Bugs de banco corregidos y confirmados: label AP congelado, artefactos al rotar 180° |
| C3 (`6582172`) | Usuario: «todo bien, seguimos» (servos, acentos wifi, contadores) |
| C4 (`e2a4f68`) | Crash del pool diagnosticado y fix verificado (sin Guru en 16 s); usuario: «se ve todo correcto» |
| C5 (limpieza) | Flasheo + arranque limpio sin `hud.cpp` (Ready 4.906 ms, 15 s sin crashes; `docs/refactor/ui-port-c5-boot.log`) |

## Pendiente (hardware, no bloqueante)

- SET/RESET HOME con setup real de antenas.
- Compass heading a 400 kHz (requiere MAG en JP1).
- Validación RX con telemetría real.