/* lv_conf.h — configuracion minima LVGL 9 para el spike de viabilidad.
 * Solo lo imprescindible: RGB565, tick desde millis() de Arduino, subset de
 * widgets del demo (button/label/bar/slider) y log de warnings. El resto de
 * defines los aporta lv_conf_internal.h con sus defaults. */
#ifndef LV_CONF_H
#define LV_CONF_H

/* --- Color / display --- */
/* 9.6: LV_COLOR_DEPTH esta deprecado; el knob es LV_COLOR_FORMAT_DEFAULT */
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565

/* --- Tick: en 9.6 ya NO existe LV_TICK_CUSTOM (no-op silencioso); el tick
 * se engancha desde codigo con lv_tick_set_cb(cb -> millis()). Ver
 * lvgl_spike.cpp. --- */

/* --- Memoria ---
 * El default de 9.6 (LV_STDLIB_BUILTIN) crea un pool TLSF estatico de
 * LV_MEM_SIZE (64 KB) en .bss interna: con las paginas SCAN/PASS del port
 * (~120 objetos, el teclado QWERTY solo ~76) se queda corto y el malloc de
 * las mascaras de radio del renderer SW devuelve NULL (Guru ~0,4 s despues
 * de Ready). La pool se traslada a PSRAM con LV_MEM_POOL_ALLOC (definida en
 * ui_lvgl.cpp: heap_caps SPIRAM con fallback a interna), lo que ademas
 * libera los 64 KB de .bss para el heap del sistema (WiFi/tareas).
 * Los buffers de render (DMA del DSI) los gestiona ui_lvgl.cpp por su
 * cuenta (heap_caps INTERNAL para el franja de render). */
#include <stddef.h> /* size_t en la declaracion de abajo */
#ifdef __cplusplus
extern "C" {
#endif
void *u360_lv_mem_pool_alloc(size_t size);
#ifdef __cplusplus
}
#endif
#define LV_MEM_POOL_ALLOC(size) u360_lv_mem_pool_alloc(size)
#define LV_MEM_SIZE (192ul * 1024ul)

/* --- Widgets (el resto se desactiva para ahorrar flash) --- */
#define LV_USE_BUTTON 1
#define LV_USE_LABEL 1
#define LV_USE_BAR 0      /* el HUD real no usa bar (era del spike demo) */
#define LV_USE_SLIDER 0   /* idem */
#define LV_USE_CANVAS 1   /* rosa de los vientos + icono wifi de la HUD */
#define LV_USE_BUTTONMATRIX 0
#define LV_USE_CHART 0
#define LV_USE_TABLE 0
#define LV_USE_DROPDOWN 0
#define LV_USE_KEYBOARD 0
#define LV_USE_LIST 0
#define LV_USE_MENU 0
#define LV_USE_MSGBOX 0
#define LV_USE_SPAN 0
#define LV_USE_SPINNER 0
#define LV_USE_SPINBOX 0 /* depende de TEXTAREA (desactivado) */
#define LV_USE_SCALE 0   /* depende de LINE (desactivado) */
#define LV_USE_ROLLER 0
#define LV_USE_TEXTAREA 0
#define LV_USE_CHECKBOX 0
#define LV_USE_SWITCH 0
#define LV_USE_LED 0
#define LV_USE_METER 0
#define LV_USE_ARC 0
#define LV_USE_ANIMIMG 0
#define LV_USE_CALENDAR 0
#define LV_USE_COLORWHEEL 0
#define LV_USE_IMGNBTN 0
#define LV_USE_IMAGEBUTTON 0
#define LV_USE_BARCODE 0
#define LV_USE_LINE 0
#define LV_USE_WINDOW 1 /* base de las screens */

/* --- Fuentes: la UI usa Montserrat 16 (cuerpo, mapea el scale 2 del font
 * 5x7 del HUD), 20 (titulos/Hz, scale 3) y 28 (valores de cards, scale 4).
 * La 14 queda apagada (era la default del spike demo). --- */
#define LV_FONT_DEFAULT LV_FONT_DEFAULT_MONTSERRAT_16
#define LV_FONT_MONTSERRAT_14 0
#define LV_FONT_MONTSERRAT_12 0
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_18 0
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_24 0
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_32 0
#define LV_FONT_MONTSERRAT_48 0
/* Variante "aligned" (stride 16 B + FontAwesome, para benchmarks): su
 * guard vive en el propio .c con default 1, fuera de lv_conf_internal.h.
 * ~30 KB de flash sin usar en el spike. */
#define LV_FONT_MONTSERRAT_14_ALIGNED 0

/* --- Log: solo warnings/errores (diagnostico por Serial) --- */
#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 0

/* --- Miscelanea del spike --- */
#define LV_USE_SNAPSHOT 0
#define LV_USE_MONKEY 0
#define LV_USE_GRIDNAV 0
#define LV_USE_VECTOR_GRAPHIC 0
#define LV_USE_FLOAT 1
#define LV_USE_PPA 0 /* PPA del P4: default ya es 0; explicito para la migracion
                      * (offload de render pendiente de evaluar en 2a iteracion) */
/* Blends de formatos destino que el spike no usa (display = RGB565 puro,
 * sin imagenes). Defaults vienen de LV_USE_DRAW_SW (=1): se apagan a mano.
 * Se conservan AL88/I1/L8 (formatos origen de los glyphs de las fuentes). */
#define LV_DRAW_SW_SUPPORT_RGB565_SWAPPED 0
#define LV_DRAW_SW_SUPPORT_ARGB8888 0
#define LV_DRAW_SW_SUPPORT_ARGB8888_PREMULTIPLIED 0
#define LV_DRAW_SW_SUPPORT_XRGB8888 0
#define LV_USE_FS_ARDUINO_SD 0 /* glue SD de LVGL: desactivado (no hay SD en el proyecto) */
#define LV_USE_FS_ARDUINO_ESP_LITTLEFS 0 /* glue LittleFS de LVGL: desactivado */
#define LV_DRAW_BUF_STRIDE_ALIGN 1
#define LV_DRAW_BUF_ALIGN 4

#endif /* LV_CONF_H */