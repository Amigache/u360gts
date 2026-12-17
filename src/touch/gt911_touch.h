#ifndef _GT911_TOUCH_H
#define _GT911_TOUCH_H

#include <stdint.h>

// Fase 17: el GT911 se dialoga directamente via i2c_master con timeouts
// FINITOS (50 ms). El driver vendored anterior (esp_lcd_touch_gt911 via
// esp_lcd_panel_io_i2c_v2) usaba timeout -1 (infinito): un bus colgado o
// un chip colgado bloqueaban loopTask para siempre ("pantalla congelada
// hasta reiniciar"). Ver gt911_touch.cpp para el detalle completo.
// set_rotation se elimino: no tenia llamadores (hud_update aplica su
// propia transformacion de coordenadas).
class gt911_touch
{
public:
    gt911_touch(int8_t sda_pin, int8_t scl_pin, int8_t rst_pin = -1, int8_t int_pin = -1);

    void begin();
    bool getTouch(uint16_t *x, uint16_t *y);

private:
    int8_t _sda, _scl, _rst, _int;
};

// Fase 17: salud de la via tactil (pagina DIAG de la UI LVGL).
// Errores totales y recuperaciones exitosas desde el arranque.
uint32_t gt911TouchGetTotalErrors(void);
uint32_t gt911TouchGetRecoveries(void);

#endif