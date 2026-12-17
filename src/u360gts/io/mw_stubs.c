/*
 * This file is part of u360gts, aka amv-open360tracker 32bits:
 * https://github.com/raul-ortega/amv-open360tracker-32bits
 *
 * u360gts is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

/*
 * Stubs de las funciones del wiring de Cleanflight (Fase 5 del plan de
 * refactorizacion).
 *
 * mw.h declara funciones que existen en el wiring de Cleanflight (mw.c) pero
 * que no tienen definicion en ningun punto de este arbol. Las cadenas que las
 * llaman estan muertas hoy (processRcStickPositions nunca se invoca; la
 * cadena de failsafe la elimina --gc-sections), de modo que el enlazado no
 * se rompe, pero cualquier reactivacion produciria "undefined reference".
 * Estas definiciones no-op aseguran que el enlazado no dependa de --gc-sections.
 * Las fases 9/10 eliminara(n) las cadenas muertas que las llaman.
 */

#include <stdbool.h>
#include <stdint.h>

// Orden de includes siguiendo io/rc_controls.c (TU que ya compila mw.h):
// acceleration.h no es autocontenido (necesita tipos de estas cabeceras).
#include "common/axis.h"          // XYZ_AXIS_COUNT
#include "drivers/sensor.h"
#include "drivers/accgyro.h"      // acc_t
#include "sensors/sensors.h"      // sensor_align_e, flightDynamicsTrims_t
#include "sensors/acceleration.h" // rollAndPitchTrims_t
#include "mw.h"

void applyAndSaveAccelerometerTrimsDelta(rollAndPitchTrims_t *rollAndPitchTrimsDelta)
{
    // No-op: guardar trims en EEPROM no aplica a un antenna tracker.
    (void)rollAndPitchTrimsDelta;
}

void handleInflightCalibrationStickPosition(void)
{
    // No-op: la calibracion en vuelo con sticks no existe en este firmware.
}

void mwDisarm(void)
{
    // No-op: este tracker no tiene maquina de estados arm/disarm.
}

void mwArm(void)
{
    // No-op: este tracker no tiene maquina de estados arm/disarm.
}