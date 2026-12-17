#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_log.h"
#include "driver/i2c_master.h"
#include "esp_lcd_touch_gt911.h"
#include "gt911_touch.h"
#include "pins_config.h" // Fase 14 (P2-18): resolución LCD, fuente única de verdad

static const char *TAG = "example";

esp_lcd_touch_handle_t tp;
esp_lcd_panel_io_handle_t tp_io_handle;

uint16_t touch_strength[1];
uint8_t touch_cnt = 0;

gt911_touch::gt911_touch(int8_t sda_pin, int8_t scl_pin, int8_t rst_pin, int8_t int_pin)
{
    _sda = sda_pin;
    _scl = scl_pin;
    _rst = rst_pin;
    _int = int_pin;
}

void gt911_touch::begin()
{
    i2c_master_bus_handle_t i2c_handle = NULL;
    i2c_master_get_bus_handle(0,&i2c_handle);

    // Fase 15 (P3-29): el GT911 latchea su direccion I2C (0x5D o 0x14)
    // segun el estado del pin INT en el arranque del chip. Antes solo se
    // probaba 0x5D (ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS) sin fallback.
    // Se intenta cada direccion: la que responda se queda (el init del
    // driver lee el PRODUCT_ID en 0x8140 y falla con NACK si la
    // direccion no existe). En esta placa TP_RST/TP_INT son -1 (sin
    // pines), asi que el driver no resetea ni muestrea INT: el fallback
    // cubre el caso "chip latched en la otra direccion".
    static const uint8_t gt911_addrs[] = { ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS, 0x14 };
    esp_err_t lastErr = ESP_FAIL;

    for (size_t i = 0; i < sizeof(gt911_addrs); i++) {
        esp_lcd_panel_io_i2c_config_t tp_io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
        tp_io_config.dev_addr = gt911_addrs[i];
        tp_io_config.scl_speed_hz = 100000;
        ESP_LOGI(TAG, "Initialize touch IO (I2C) addr=0x%02X", gt911_addrs[i]);
        if (esp_lcd_new_panel_io_i2c(i2c_handle, &tp_io_config, &tp_io_handle) != ESP_OK) {
            continue;
        }

        esp_lcd_touch_config_t tp_cfg = {
            .x_max = LCD_H_RES,
            .y_max = LCD_V_RES,
            .rst_gpio_num = (gpio_num_t)_rst,
            .int_gpio_num = (gpio_num_t)_int,
            .levels = {
                .reset = 0,
                .interrupt = 0,
            },
            .flags = {
                .swap_xy = 0,
                .mirror_x = 0,
                .mirror_y = 0,
            },
        };

        ESP_LOGI(TAG, "Initialize touch controller gt911");
        lastErr = esp_lcd_touch_new_i2c_gt911(tp_io_handle, &tp_cfg, &tp);
        if (lastErr == ESP_OK) {
            ESP_LOGI(TAG, "GT911 OK en 0x%02X", gt911_addrs[i]);
            return;
        }
        ESP_LOGW(TAG, "GT911 no responde en 0x%02X (0x%x); probando otra direccion",
                 gt911_addrs[i], (unsigned)lastErr);
        // new_i2c_gt911 ya libera su estructura en la ruta de error
        // (*out_touch queda colgando: no se usa). Liberar el IO antes
        // de reintentar con la otra direccion.
        esp_lcd_panel_io_del(tp_io_handle);
        tp_io_handle = NULL;
    }

    ESP_ERROR_CHECK(lastErr); // ambas direcciones fallaron
}

bool gt911_touch::getTouch(uint16_t *x, uint16_t *y)
{
    esp_lcd_touch_read_data(tp);
    bool touchpad_pressed = esp_lcd_touch_get_coordinates(tp, x, y, touch_strength, &touch_cnt, 1);

    return touchpad_pressed;
}

void gt911_touch::set_rotation(uint8_t r){
switch(r){
    case 0:
        esp_lcd_touch_set_swap_xy(tp, false);   
        esp_lcd_touch_set_mirror_x(tp, false);
        esp_lcd_touch_set_mirror_y(tp, false);
        break;
    case 1:
        esp_lcd_touch_set_swap_xy(tp, false);
        esp_lcd_touch_set_mirror_x(tp, true);
        esp_lcd_touch_set_mirror_y(tp, true);
        break;
    case 2:
        esp_lcd_touch_set_swap_xy(tp, false);   
        esp_lcd_touch_set_mirror_x(tp, false);
        esp_lcd_touch_set_mirror_y(tp, false);
        break;
    case 3:
        esp_lcd_touch_set_swap_xy(tp, false);   
        esp_lcd_touch_set_mirror_x(tp, true);
        esp_lcd_touch_set_mirror_y(tp, true);
        break;
    }

}