#pragma once

// Fase 14 (P2-18): tamaño del buffer EEPROM compartido entre el backend
// NVS (src/drivers_esp32p4/eeprom_nvs_esp32p4.c, que lo reserva) y
// config/config.c (extern esp32_eeprom_buf[]). Fuente única de verdad
// del 0x1000 (antes repetido como literal en los dos ficheros).
#define U360GTS_EEPROM_SIZE 0x1000