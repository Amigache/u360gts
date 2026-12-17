#pragma once

#define LCD_H_RES 480
#define LCD_V_RES 800

// Fase 7: pines reales del panel ST7701 integrado (JC4880P443), antes
// hardcodeados en src/lcd/st7701_lcd.cpp. Fuente: comentario de
// target.h:6 ("Backlight (23), LCD_RST (5)") + los valores hardcoded
// vigentes que ya funcionaban. El croquis docs/wiring_jc4880p443 cubre
// solo JP1 (periféricos externos); al coincidir con los hardcoded este
// cambio conserva el comportamiento (fuente única de verdad).
#define LCD_RST 5
#define LCD_LED 23

#define TP_I2C_SDA 7
#define TP_I2C_SCL 8
#define TP_RST -1
#define TP_INT -1
