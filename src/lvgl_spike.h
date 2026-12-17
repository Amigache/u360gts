#ifndef LVGL_SPIKE_H
#define LVGL_SPIKE_H

#include "lcd/st7701_lcd.h"
#include "touch/gt911_touch.h"

// Spike de viabilidad LVGL (rama spike/lvgl-demo): demo minima de 2 paginas
// con button/label/bar/slider sobre el ST7701 (480x800 nativo, sin rotacion)
// y tactil GT911 como input device. Mide coste de flash/RAM y fluidez.
void lvgl_spike_init(st7701_lcd *lcd, gt911_touch *touch);
void lvgl_spike_loop(); // llamar desde loop() (lv_timer_handler)

#endif