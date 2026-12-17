/*
 * This file is part of Cleanflight.
 *
 * Cleanflight is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Cleanflight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Cleanflight.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdbool.h>
#include <stdint.h>
#include <math.h>

#include "platform.h"

#include "common/maths.h"

#include "drivers/barometer.h"
#include "drivers/system.h"
#include "config/config.h"

#include "sensors/barometer.h"

/* Fase 10 (paso 4 del plan): el cuerpo BARO completo (bloque #ifdef BARO)
 * se elimino: BARO nunca se definio en este target (sin hardware
 * barometrico). baro/calibratingB/baroPressure/baroTemperature eran de
 * uso exclusivo de ese cuerpo (verificado: referencias solo en guards
 * inactivos; nm: ausentes del ELF). Se conserva BaroAlt, que leen
 * sendBaro (frsky.c) y smartport.c.
 */
int32_t BaroAlt = 0;
