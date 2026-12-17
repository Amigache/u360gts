#include <stdint.h>
#include <stdbool.h>
#include "platform.h"
#include "drivers/system.h"
#include "drivers/timer.h"

#include "esp_timer.h"
#include "esp_system.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rom/ets_sys.h"

uint32_t hse_value = 0;
uint32_t cachedRccCsrValue = 0;

void systemInit(void)
{
    // ESP-IDF / Arduino runtime initializes clocks & timers
}

// Fase 6 del plan de refactorizacion: failureMode ya NO entra en un
// while(1) silencioso. Registra el motivo, cuenta fallos consecutivos en
// NVS y reinicia; tras 3 fallos consecutivos (boot-loop) se queda en un
// loop de error CON feedback (log periodico + parpadeo de LED0) en vez de
// reiniciar en bucle. El contador se limpia al completar el arranque
// (src/main.cpp). El plan proponia una ventana de <60 s, pero en este
// punto del arranque no hay reloj de tiempo real disponible: se usa un
// contador de fallos consecutivos en su lugar.
static const char *const FAILURE_MODE_NAMES[] = {
    "FAILURE_DEVELOPER",
    "FAILURE_MISSING_ACC",
    "FAILURE_ACC_INIT",
    "FAILURE_ACC_INCOMPATIBLE",
    "FAILURE_INVALID_EEPROM_CONTENTS",
    "FAILURE_FLASH_WRITE_FAILED",
    "FAILURE_GYRO_INIT_FAILED"
};

void failureMode(uint8_t mode)
{
    const char *name = (mode < sizeof(FAILURE_MODE_NAMES) / sizeof(FAILURE_MODE_NAMES[0]))
                       ? FAILURE_MODE_NAMES[mode]
                       : "FAILURE_UNKNOWN";

    ESP_LOGE("u360gts", "FALLO CRITICO: %s (modo %u)", name, (unsigned)mode);

    uint32_t fails = 0;
    nvs_handle_t h;
    // En las rutas reales NVS ya esta inicializado (esp32_nvs_load/save se
    // ejecutan antes que failureMode); si no lo estuviera, nvs_open falla y
    // se omite el contador (degrada a reinicio simple, sin escribir flash).
    if (nvs_open("u360gts", NVS_READWRITE, &h) == ESP_OK) {
        if (nvs_get_u32(h, "fail_count", &fails) != ESP_OK) {
            fails = 0; // clave ausente: primer fallo
        }
        fails++;
        nvs_set_u32(h, "fail_count", fails);
        nvs_commit(h);
        nvs_close(h);
    }
    ESP_LOGE("u360gts", "Fallos consecutivos registrados: %u", (unsigned)fails);

    if (fails >= 3) {
        ESP_LOGE("u360gts",
                 "BOOT-LOOP: %u fallos consecutivos. El sistema se queda detenido con "
                 "feedback (log + parpadeo LED0). Corrige la causa (p.ej. reflash) y "
                 "vuelve a alimentar.",
                 (unsigned)fails);
#ifdef LED0_GPIO_PIN
        // readEEPROM puede fallar antes de ledInit(): configurar el pin aqui.
        gpio_config_t io_conf = {
            .pin_bit_mask = (1ULL << LED0_GPIO_PIN),
            .mode = GPIO_MODE_INPUT_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE
        };
        gpio_config(&io_conf);
        int ledLevel = 0;
        while (1) {
            gpio_set_level((gpio_num_t)LED0_GPIO_PIN, ledLevel);
            ledLevel = !ledLevel;
            ESP_LOGE("u360gts", "BOOT-LOOP: %s (modo %u)", name, (unsigned)mode);
            vTaskDelay(pdMS_TO_TICKS(500));
        }
#else
        while (1) {
            ESP_LOGE("u360gts", "BOOT-LOOP: %s (modo %u)", name, (unsigned)mode);
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
#endif
    }

    ESP_LOGE("u360gts", "Reiniciando...");
    esp_restart();
}

void systemReset(void)
{
    esp_restart();
}

void systemResetToBootloader(void)
{
    esp_restart();
}

bool isMPUSoftReset(void)
{
    return false;
}

void enableGPIOPowerUsageAndNoiseReductions(void)
{
}

void registerExtiCallbackHandler(IRQn_Type irqn, extiCallbackHandlerFunc *fn)
{
    (void)irqn;
    (void)fn;
}

void unregisterExtiCallbackHandler(IRQn_Type irqn, extiCallbackHandlerFunc *fn)
{
    (void)irqn;
    (void)fn;
}

void timerInit(void)
{
}

void u360gts_timerStart(void)
{
}

void inverterSet(bool on)
{
    (void)on;
}

void initInverter(void)
{
}
