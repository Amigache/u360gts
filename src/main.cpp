#include <Arduino.h>
#include <Wire.h>
#include "esp_system.h"
#include "nvs_flash.h" // Fase 6: limpieza del contador de fallos de failureMode
#include "pins_config.h"
#include "lcd/st7701_lcd.h"
#include "touch/gt911_touch.h"
#include "hud.h"
#include "wifi_manager.h"
#include "audio_ui.h"

extern "C" {
void u360gts_init(void);
void tracker_loop(void);
}

static st7701_lcd lcd(LCD_RST);
static gt911_touch touch(TP_I2C_SDA, TP_I2C_SCL, TP_RST, TP_INT);
static uint32_t lastHudMs = 0;

void setup()
{
    Serial.begin(115200);
    Serial.setTxTimeoutMs(0); // never block, and never drop CLI output while the host opens the port
    Serial0.begin(115200); // UART0 / USB-UART bridge (CLI mirror)
    // Fase 6 (sub-paso 6.2 del plan): NO se puede ni hace falta
    // Serial0.setTxTimeoutMs(0) - ese metodo es de la clase CDC (Serial,
    // ya cubierto en la linea de arriba); HardwareSerial de este core no
    // lo tiene y su TX (uart_write_bytes) es una UART fisica que se drena
    // a la baudrate sin depender del host (bloqueo acotado a la FIFO).
    // Fase 15 (P3-33): era delay(200) (residuo del port 9068537, sin
    // razonamiento documentado). Medición instrumentada: el settling de
    // serial no es requisito de datasheet y la espejadura UART0 (Serial0)
    // garantiza los logs de arranque. Reducido a 50 ms (-150 ms de boot).
    delay(50);
    Serial.printf("[u360gts-p4] Booting... reset_reason=%d\n", (int)esp_reset_reason());
    Serial0.printf("[u360gts-p4] Booting... reset_reason=%d\n", (int)esp_reset_reason());

    // Initialize I2C_NUM_0 for GT911 touch controller (GPIO 7/8)
    Wire.begin(TP_I2C_SDA, TP_I2C_SCL);
    Wire.setClock(100000);

    lcd.begin();
    lcd.fillScreen(0x0000);

    touch.begin();
    audio_ui_init();
    hud_init(&lcd);

    Serial.println("[u360gts-p4] Initializing u360gts core...");
    u360gts_init();
    hud_update(&lcd, &touch);
    lastHudMs = millis();

    wifi_mgr_init();
    // Fase 6: el arranque ha completado con exito -> limpiar el contador de
    // fallos consecutivos de failureMode (NVS, namespace "u360gts").
    {
        nvs_handle_t h;
        if (nvs_open("u360gts", NVS_READWRITE, &h) == ESP_OK) {
            nvs_erase_key(h, "fail_count");
            nvs_commit(h);
            nvs_close(h);
        }
    }
    Serial.println("[u360gts-p4] Ready!");
    Serial0.println("[u360gts-p4] Ready! (CLI: send RRR)");
}

void loop()
{
    tracker_loop();
    wifi_mgr_loop();

    uint32_t now = millis();
    if (now - lastHudMs >= 30) {
        lastHudMs = now;
        hud_update(&lcd, &touch);
    }

    delayMicroseconds(200);
}
