// Fase 17 (bugfix "pantalla congelada tras mucho tiempo encendida"):
// reescritura del driver del GT911.
//
// Problema: el driver vendored (esp_lcd_touch_gt911.c, apoyado en
// esp_lcd_panel_io_i2c_v2.c del IDF 5.2) hace las transacciones I2C con
// timeout -1 (INFINITO: esp_lcd_panel_io_i2c_v2.c:141 y :176). Si el bus
// se cuelga (ESD/ruido, esclavo dejando SDA en bajo, transaccion
// interrumpida) o el propio GT911 se cuelga, la lectura bloquea loopTask
// para siempre: la pantalla se congela y solo un reinicio/corte de
// alimentacion la recupera (observado por el usuario en banco; el WDT
// de fase 16 lo cubria como panic-reset, no como recuperacion). Ademas
// el wrapper anterior ignoraba los errores de lectura y no tenia
// ninguna via de recuperacion.
//
// Solucion: dialogo directo con el GT911 via i2c_master con timeouts
// FINITOS (50 ms, mismo patron que el bus del MAG en
// bus_i2c_esp32p4.c), con contador de errores consecutivos y escalera
// de recuperacion:
//   1. i2c_master_bus_reset() (flush de bus colgado: 9 relojes SCL + STOP).
//   2. Retirar el device y reintentar el init en ambas direcciones
//      (0x5D/0x14), validando con PRODUCT_ID (0x8140).
// El GT911 de esta placa no tiene pines RST/INT (TP_RST/TP_INT = -1):
// si el chip mismo se cuelga, software no puede resetearlo; el sistema
// degrada (tactil muerto, resto funciona), la pagina DIAG muestra los
// contadores y la recuperacion sigue intentandose en background.
//
// El protocolo del GT911 (registros, formato de punto, writes de clear)
// es identico al del driver vendored, con la misma aritmetica de bytes
// para no cambiar el comportamiento verificado en fases anteriores.
//
// Logs via Serial.printf: en esta plataforma ESP_LOG* por debajo de
// ERROR se compila fuera (sdkconfig: CONFIG_LOG_DEFAULT_LEVEL_ERROR y
// CONFIG_LOG_MAXIMUM_LEVEL=1) - ver fase 16.2 bis.

#include <Arduino.h>
#include "driver/i2c_master.h"
#include "gt911_touch.h"

// Registros del GT911 (mismos que el driver vendored)
#define GT911_REG_READ_XY     0x814E  // flag buffer: bit7=datos, bits0-3=puntos
#define GT911_REG_PRODUCT_ID  0x8140  // 3 bytes; leerlo valida la direccion
#define GT911_ADDR_DEFAULT    0x5D    // direccion por defecto al energizar
#define GT911_ADDR_ALT        0x14    // alternativa (latch segun pin INT)

#define GT911_I2C_TIMEOUT_MS  50   // FINITO: antes el panel_io usaba -1 (infinito)
#define GT911_ERR_THRESHOLD   30   // errores consecutivos antes de recuperar

static i2c_master_bus_handle_t tp_bus = NULL;
static i2c_master_dev_handle_t tp_dev = NULL;
static uint8_t tp_addr = 0;
static bool tp_ready = false;

// Salud de la via tactil (Fase 17)
static uint32_t tpTotalErrors = 0;   // acumulado (DIAG)
static uint32_t tpConsecErrors = 0;  // consecutivos (detonante de recuperacion)
static uint32_t tpRecoveries = 0;    // recuperaciones exitosas (DIAG)

uint32_t gt911TouchGetTotalErrors(void) { return tpTotalErrors; }
uint32_t gt911TouchGetRecoveries(void) { return tpRecoveries; }

// I2C de bajo nivel con timeout finito. Registro de 2 bytes (MSB primero,
// igual que el panel_io con lcd_cmd_bits=16 que usaba el driver vendored).
static bool tp_read(uint16_t reg, uint8_t *data, uint8_t len)
{
    if (!tp_dev) return false;
    uint8_t cmd[2] = { (uint8_t)(reg >> 8), (uint8_t)(reg & 0xFF) };
    return i2c_master_transmit_receive(tp_dev, cmd, 2, data, len, GT911_I2C_TIMEOUT_MS) == ESP_OK;
}

static bool tp_write(uint16_t reg, uint8_t val)
{
    if (!tp_dev) return false;
    uint8_t buf[3] = { (uint8_t)(reg >> 8), (uint8_t)(reg & 0xFF), val };
    return i2c_master_transmit(tp_dev, buf, 3, GT911_I2C_TIMEOUT_MS) == ESP_OK;
}

// Intenta inicializar en una direccion: alta del device + validacion con
// PRODUCT_ID (si la direccion no existe, la lectura falla con NACK).
static bool tp_try_address(uint8_t addr)
{
    if (!tp_bus) return false;
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = 100000,
    };
    i2c_master_dev_handle_t dev = NULL;
    if (i2c_master_bus_add_device(tp_bus, &dev_cfg, &dev) != ESP_OK) {
        return false;
    }
    uint8_t pid[3];
    uint8_t cmd[2] = { (uint8_t)(GT911_REG_PRODUCT_ID >> 8), (uint8_t)(GT911_REG_PRODUCT_ID & 0xFF) };
    if (i2c_master_transmit_receive(dev, cmd, 2, pid, 3, GT911_I2C_TIMEOUT_MS) != ESP_OK) {
        i2c_master_bus_rm_device(dev);
        return false;
    }
    tp_dev = dev;
    tp_addr = addr;
    tp_ready = true;
    return true;
}

// Escalera de recuperacion (Fase 17): flush del bus + reinit del device.
static void tp_recover(void)
{
    Serial.printf("[touch] %lu errores I2C consecutivos; intentando recuperacion del bus\n",
                  (unsigned long)tpConsecErrors);
    if (tp_bus) {
        i2c_master_bus_reset(tp_bus); // flush: libera esclavos que dejan SDA en bajo
    }
    if (tp_dev) {
        i2c_master_bus_rm_device(tp_dev);
        tp_dev = NULL;
    }
    tp_ready = false;
    static const uint8_t addrs[] = { GT911_ADDR_DEFAULT, GT911_ADDR_ALT };
    for (size_t i = 0; i < sizeof(addrs); i++) {
        if (tp_try_address(addrs[i])) {
            tpConsecErrors = 0;
            tpRecoveries++;
            Serial.printf("[touch] recuperacion OK en 0x%02X (acumuladas: %lu)\n",
                          (unsigned)tp_addr, (unsigned long)tpRecoveries);
            return;
        }
    }
    Serial.println("[touch] recuperacion FALLIDA; se reintentara en el proximo ciclo");
}

// Cuenta un error de lectura; al alcanzar el umbral (y cada umbral) dispara
// la recuperacion. Con el chip muerto los fallos son rapidos (NACK) y se
// intenta ~1 vez/segundo; con bus colgado cada fallo acota a 50 ms.
static void tp_note_error(void)
{
    tpTotalErrors++;
    tpConsecErrors++;
    if (tpConsecErrors >= GT911_ERR_THRESHOLD && (tpConsecErrors % GT911_ERR_THRESHOLD) == 0) {
        tp_recover();
    }
}

gt911_touch::gt911_touch(int8_t sda_pin, int8_t scl_pin, int8_t rst_pin, int8_t int_pin)
{
    _sda = sda_pin;
    _scl = scl_pin;
    _rst = rst_pin;
    _int = int_pin;
}

void gt911_touch::begin()
{
    // El bus 0 lo crea Wire.begin() en setup() (GPIO 7/8, 100 kHz); aqui se
    // reutiliza el handle (mismo approach que el codigo anterior).
    if (i2c_master_get_bus_handle(0, &tp_bus) != ESP_OK || tp_bus == NULL) {
        Serial.println("[touch] ERROR: bus I2C 0 no disponible (Wire.begin no ejecutado?)");
        return;
    }

    // El GT911 latchea su direccion I2C (0x5D o 0x14) segun el estado del
    // pin INT al energiar el chip (fase 15 P3-29). Se prueban las dos; la
    // que responda al PRODUCT_ID se queda.
    static const uint8_t addrs[] = { GT911_ADDR_DEFAULT, GT911_ADDR_ALT };
    for (size_t i = 0; i < sizeof(addrs); i++) {
        if (tp_try_address(addrs[i])) {
            Serial.printf("[touch] GT911 OK en 0x%02X\n", (unsigned)tp_addr);
            return;
        }
    }

    // Desviacion de fase 17: el codigo anterior hacia ESP_ERROR_CHECK
    // (panic) si ninguna direccion respondia. Ahora el sistema arranca
    // igual (tracking/CLI/WiFi siguen funcionando), el contador es visible
    // en la pagina DIAG y tp_recover() sigue intentandolo en background.
    Serial.println("[touch] AVISO: GT911 no responde en 0x5D/0x14; modo degradado (reintentando en background)");
}

bool gt911_touch::getTouch(uint16_t *x, uint16_t *y)
{
    if (!tp_ready) {
        tp_note_error(); // el contador sigue creciendo para que la recuperacion reintente
        return false;
    }

    uint8_t buf[41];

    // 1) Flag del buffer de coordenadas
    if (!tp_read(GT911_REG_READ_XY, buf, 1)) {
        tp_note_error();
        return false;
    }

    if ((buf[0] & 0x80) == 0x00) {
        // Sin datos: se mantiene el protocolo del driver vendored (write de
        // clear con resultado ignorado, como esp_lcd_touch_gt911.c:135).
        // La lectura ha ido bien: el bus esta sano.
        tp_write(GT911_REG_READ_XY, 0);
        tpConsecErrors = 0;
        return false;
    }

    uint8_t cnt = buf[0] & 0x0F;
    if (cnt == 0 || cnt > 5) {
        // Estado espurio del buffer: mismo tratamiento que el vendored.
        tp_write(GT911_REG_READ_XY, 0);
        tpConsecErrors = 0;
        return false;
    }

    // 2) Puntos (cnt * 8 bytes desde 0x814F)
    if (!tp_read(GT911_REG_READ_XY + 1, &buf[1], cnt * 8)) {
        tp_note_error();
        return false;
    }

    // 3) Clear del flag (el vendored trataba el fallo de este write como error)
    if (!tp_write(GT911_REG_READ_XY, 0)) {
        tp_note_error();
        return false;
    }

    // Primer punto, con la misma aritmetica de bytes que el driver vendored
    // (esp_lcd_touch_gt911.c:160-162, con i=0).
    *x = ((uint16_t)buf[3] << 8) + buf[2];
    *y = ((uint16_t)buf[5] << 8) + buf[4];
    tpConsecErrors = 0;
    return true;
}