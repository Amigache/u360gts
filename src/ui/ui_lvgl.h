#pragma once
#include "lcd/st7701_lcd.h"
#include "touch/gt911_touch.h"

// UI LVGL del tracker (port de la HUD artesanal de hud.cpp).
// Lienzo logico landscape 800x480 sobre el panel ST7701 nativo 480x800:
// lv_display_set_rotation(90) + rotacion de franjas en el flush_cb (el
// render de LVGL llega en orientacion logica; el blit al panel va rotado,
// misma transformacion que usaba blit_rotated() de hud.cpp).
//
// Init: crear tras lcd.begin()/touch.begin(). Loop: llamar cada iteracion
// del loop principal (lv_timer_handler interno).
void ui_lvgl_init(st7701_lcd *lcd, gt911_touch *touch);
void ui_lvgl_loop();