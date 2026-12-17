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

// Audio (ES8311 DAC + NS4150 amplificador) via I2S. Fase 14 (P2-16):
// movidos de audio_ui.cpp (fuente única de verdad). Valores verificados en
// hardware (log de arranque "ES8311 + NS4150 ready"); el croquis
// docs/wiring_jc4880p443 cubre solo JP1 y estos pines son internos de placa.
#define AUDIO_I2S_MCLK  13
#define AUDIO_I2S_BCLK  12
#define AUDIO_I2S_WS    10
#define AUDIO_I2S_DOUT  9
#define AUDIO_PA_EN     11
