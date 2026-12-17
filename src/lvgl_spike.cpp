// Spike de viabilidad LVGL 9.6.1 sobre el Guition JC4880P443 (ESP32-P4).
// Objetivo:demo minima (2 paginas, button/label/bar/slider) con el display
// ST7701 480x800 nativo (SIN rotacion: el HUD artesanal rota 800x480 ->
// 480x800; aqui LVGL renderiza directamente en orientacion nativa y el
// flush es un blit 1:1 con lcd_draw_bitmap) y el tactil GT911 crudo como
// input device (las coordenadas crudas del GT911 ya viven en el espacio
// portrait 480x800: hud.cpp las transforma solo porque el HUD es landscape).
//
// Render mode PARTIAL con buffer de 480x40 lineas (38,4 KB internal RAM,
// mismo tamano de bloque que fillScreen del driver): LVGL rellena el area
// flush Tight-packed (stride = ancho del area), exactamente lo que espera
// esp_lcd_panel_draw_bitmap.

#include <Arduino.h>
#include <lvgl.h>
#include "lvgl_spike.h"
#include "pins_config.h"

static st7701_lcd *spikeLcd = nullptr;
static gt911_touch *spikeTouch = nullptr;
static volatile uint32_t flushCount = 0;

// --- flush: blit 1:1 del area al panel. En 9.6 la firma es
// (disp, area, px_map); x2/y2 son inclusives. El buffer llega tight-packed
// (stride = ancho del area), igual que espera esp_lcd_panel_draw_bitmap. ---
static void spike_flush_cb(lv_display_t *disp, const lv_area_t *area,
                           uint8_t *px_map)
{
    flushCount++;
    spikeLcd->lcd_draw_bitmap((uint16_t)area->x1, (uint16_t)area->y1,
                              (uint16_t)(area->x2 + 1), (uint16_t)(area->y2 + 1),
                              (uint16_t *)px_map);
    lv_display_flush_ready(disp);
}

// --- tactil: getTouch() crudo (portrait nativo, sin transformacion) ---
static void spike_touch_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    uint16_t x = 0, y = 0;
    if (spikeTouch && spikeTouch->getTouch(&x, &y)) {
        data->point.x = x;
        data->point.y = y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

// --- demo ---
static lv_obj_t *scr1 = nullptr;
static lv_obj_t *scr2 = nullptr;
static lv_obj_t *counterLabel = nullptr;
static lv_obj_t *sliderLabel = nullptr;
static lv_obj_t *fpsLabel = nullptr;
static lv_obj_t *bar1 = nullptr;
static int counter = 0;

static void counter_event_cb(lv_event_t *e)
{
    (void)e;
    counter++;
    lv_label_set_text_fmt(counterLabel, "Pulsaciones: %d", counter);
    lv_bar_set_value(bar1, counter % 101, LV_ANIM_OFF);
}

static void slider_event_cb(lv_event_t *e)
{
    (void)e;
    lv_obj_t *s = (lv_obj_t *)lv_event_get_target(e);
    lv_label_set_text_fmt(sliderLabel, "Slider: %d", (int)lv_slider_get_value(s));
}

static void to_page2_cb(lv_event_t *e)
{
    (void)e;
    lv_screen_load_anim(scr2, LV_SCREEN_LOAD_ANIM_MOVE_LEFT, 300, 0, false);
}

static void back_cb(lv_event_t *e)
{
    (void)e;
    lv_screen_load_anim(scr1, LV_SCREEN_LOAD_ANIM_MOVE_RIGHT, 300, 0, false);
}

// contador de flashes/s cada segundo (medicion de fluidez visual)
static void fps_timer_cb(lv_timer_t *t)
{
    (void)t;
    // Diagnostico por serial: prueba de que el pipeline render+flush vivo
    // sin depender de mirar la pantalla.
    Serial.printf("[lvgl-spike] flashes en 1 s: %lu\n", (unsigned long)flushCount);
    lv_label_set_text_fmt(fpsLabel, "flashes/s: %lu", (unsigned long)flushCount);
    flushCount = 0;
}

static lv_obj_t *make_button(lv_obj_t *parent, const char *text, int y, lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, 300, 70);
    lv_obj_align(b, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x204080), LV_PART_MAIN);
    lv_obj_set_style_radius(b, 14, LV_PART_MAIN);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
    return b;
}

static void build_demo()
{
    // ---- Pagina 1 ----
    scr1 = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr1, lv_color_hex(0x101820), LV_PART_MAIN);
    lv_obj_set_style_border_width(scr1, 0, LV_PART_MAIN);

    lv_obj_t *title = lv_label_create(scr1);
    lv_label_set_text(title, "SPIKE LVGL 9.6.1");
    lv_obj_set_style_text_color(title, lv_color_hex(0x00E0FF), LV_PART_MAIN);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 30);

    fpsLabel = lv_label_create(scr1);
    lv_obj_set_style_text_color(fpsLabel, lv_color_hex(0x808080), LV_PART_MAIN);
    lv_obj_align(fpsLabel, LV_ALIGN_TOP_MID, 0, 60);

    make_button(scr1, "PULSA (+1)", 140, counter_event_cb);

    counterLabel = lv_label_create(scr1);
    lv_label_set_text(counterLabel, "Pulsaciones: 0");
    lv_obj_set_style_text_color(counterLabel, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_align(counterLabel, LV_ALIGN_TOP_MID, 0, 240);

    bar1 = lv_bar_create(scr1);
    lv_obj_set_size(bar1, 380, 24);
    lv_obj_align(bar1, LV_ALIGN_TOP_MID, 0, 280);
    lv_bar_set_range(bar1, 0, 100);
    lv_bar_set_value(bar1, 0, LV_ANIM_OFF);

    lv_obj_t *s1 = lv_slider_create(scr1);
    lv_obj_set_size(s1, 380, 12);
    lv_obj_align(s1, LV_ALIGN_TOP_MID, 0, 340);
    lv_slider_set_range(s1, 0, 100);
    lv_obj_add_event_cb(s1, slider_event_cb, LV_EVENT_VALUE_CHANGED, nullptr);

    sliderLabel = lv_label_create(scr1);
    lv_label_set_text(sliderLabel, "Slider: 0");
    lv_obj_set_style_text_color(sliderLabel, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_align(sliderLabel, LV_ALIGN_TOP_MID, 0, 370);

    make_button(scr1, "PAGINA 2  ->", 480, to_page2_cb);

    // ---- Pagina 2 ----
    scr2 = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr2, lv_color_hex(0x201010), LV_PART_MAIN);
    lv_obj_set_style_border_width(scr2, 0, LV_PART_MAIN);

    lv_obj_t *t2 = lv_label_create(scr2);
    lv_label_set_text(t2, "PAGINA 2");
    lv_obj_set_style_text_color(t2, lv_color_hex(0xFF8040), LV_PART_MAIN);
    lv_obj_align(t2, LV_ALIGN_TOP_MID, 0, 200);

    lv_obj_t *info = lv_label_create(scr2);
    lv_label_set_text(info, "Transicion con animacion\nMOVE_LEFT / MOVE_RIGHT (300 ms)");
    lv_obj_set_style_text_color(info, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_align(info, LV_ALIGN_TOP_MID, 0, 260);

    make_button(scr2, "< VOLVER", 480, back_cb);

    // lv_display_create() crea una screen default vacia y la deja activa
    // (lv_display.c: act_scr = lv_obj_create(NULL)); las screens del demo
    // hay que cargarlas explicitamente, si no se renderiza la default
    // (fondo claro del tema = pantalla en blanco).
    lv_screen_load(scr1);
}

void lvgl_spike_init(st7701_lcd *lcd, gt911_touch *touch)
{
    spikeLcd = lcd;
    spikeTouch = touch;

    lv_init();

    // Tick: LVGL 9.6 no trae LV_TICK_CUSTOM; se engancha un callback que
    // devuelve millis(). Sin esto el tick queda a 0, ningun timer vence y
    // lv_timer_handler no renderiza nada (pantalla en blanco).
    lv_tick_set_cb([]() -> uint32_t { return (uint32_t)millis(); });

    // Buffer partial: 480 x 40 lineas RGB565 = 38.400 B (internal RAM,
    // mismo patron que fillScreen del driver ST7701).
    const uint32_t bufSize = (uint32_t)LCD_H_RES * 40 * 2;
    void *buf = heap_caps_malloc(bufSize, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!buf) buf = ps_malloc(bufSize);
    if (!buf) {
        Serial.println("[lvgl-spike] ERROR: sin buffer de render");
        return;
    }

    lv_display_t *disp = lv_display_create(LCD_H_RES, LCD_V_RES);
    lv_display_set_buffers(disp, buf, nullptr, bufSize, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, spike_flush_cb);

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, spike_touch_read_cb);

    build_demo();
    lv_timer_create(fps_timer_cb, 1000, nullptr);

    Serial.printf("[lvgl-spike] LVGL init OK: %dx%d RGB565, buffer %lu B, partial mode\n",
                  LCD_H_RES, LCD_V_RES, (unsigned long)bufSize);
}

void lvgl_spike_loop()
{
    lv_timer_handler();
}