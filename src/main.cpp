#include <Arduino.h>
#include <Wire.h>
#include "esp_system.h"
#include "nvs_flash.h" // Fase 6: limpieza del contador de fallos de failureMode
#include "esp_task_wdt.h" // Fase 16 (WDT): reconfigure del timeout del task watchdog
#include "pins_config.h"
#include "lcd/st7701_lcd.h"
#include "touch/gt911_touch.h"
#include "hud.h"
#include "lvgl_spike.h" // Spike LVGL (rama spike/lvgl-demo)
#include "wifi_manager.h"
#include "audio_ui.h"

extern "C" {
void u360gts_init(void);
void tracker_loop(void);
void u360gtsWdtBootGuard(void); // Fase 16 (WDT): guard de boot-loop por watchdog
}

static st7701_lcd lcd(LCD_RST);
static gt911_touch touch(TP_I2C_SDA, TP_I2C_SCL, TP_RST, TP_INT);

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
    // Spike LVGL: la demo toma la pantalla en vez del HUD artesanal.
    // (hud_init no se llama: ahorra los 2 framebuffers PSRAM de 768 KB.)
    lvgl_spike_init(&lcd, &touch);

    Serial.println("[u360gts-p4] Initializing u360gts core...");
    u360gts_init();

    // Fase 16 (WDT): guard de boot-loop. Cuenta los reinicios consecutivos
    // por watchdog y detiene el sistema tras 3 (feedback log + LED0), como
    // failureMode pero para cuelgues del loop en runtime. NVS ya esta
    // listo (u360gts_init). Antes de wifi_mgr_init para cortar el boot-loop
    // antes de la init lenta de WiFi.
    u360gtsWdtBootGuard();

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

    // Fase 16 (WDT): watchdog de la task del loop. El task WDT ya viene
    // inicializado por la plataforma (sdkconfig ESP32-P4: timeout 5 s,
    // panic activado, idle CPU0 subscrita). Aqui se reconfigura el timeout
    // a 10 s (margen holgado: el loop es no bloqueante - tracker_loop,
    // calibracion y wifi_mgr_loop son maquinas de estados) y se suscribe
    // loopTask con enableLoopWDT() del core (feed automatico con
    // esp_task_wdt_reset() en cada iteracion). Si el loop se cuelga mas de
    // 10 s, el WDT hace panic -> reset; el guard de boot-loop (16.2) cuenta
    // los reinicios por WDT en el arranque siguiente.
    {
        esp_task_wdt_config_t wdtCfg = {
            .timeout_ms     = 10000,
            .idle_core_mask = 0x01, // CPU0 idle (igual que CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0)
            .trigger_panic  = true,
        };
        esp_err_t werr = esp_task_wdt_reconfigure(&wdtCfg);
        if (werr != ESP_OK) {
            Serial.printf("[wdt] AVISO: reconfigure devolvio %d; se mantiene el timeout de plataforma\n", (int)werr);
        }
        enableLoopWDT(); // suscribe loopTask + feed automatico cada iteracion del loop
        Serial.println("[wdt] watchdog de la task del loop activo (timeout 10 s)");
    }

    Serial.println("[u360gts-p4] Ready!");
    Serial0.println("[u360gts-p4] Ready! (CLI: send RRR)");
}

void loop()
{
    tracker_loop();
    wifi_mgr_loop();

    // Spike LVGL: lv_timer_handler cada iteracion del loop (el tick viene
    // de millis() via LV_TICK_CUSTOM; el throttling interno de LVGL se
    // encarga del ritmo de refresco).
    lvgl_spike_loop();

    delayMicroseconds(200);
}
