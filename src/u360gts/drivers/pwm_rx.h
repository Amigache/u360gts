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

#pragma once

typedef enum {
    INPUT_FILTERING_DISABLED = 0,
    INPUT_FILTERING_ENABLED
} inputFilteringMode_e;

#define PPM_RCVR_TIMEOUT            0


/* Superficie viva del receptor: ppmRead la usa rx/pwm.c (ppmReadRawRC, callback
   instalado por rxPwmInit) y pwmRxInit la llama u360gts_init.c. Las demas
   declaraciones estaban muertas (fase 10.5): sin llamadores o sin definicion
   alguna (ppmInConfig, ppmAvoidPWMTimerClash, pwmInConfig, pwmRead,
   isPPMDataBeingReceived, resetPPMDataReceivedState, isPWMDataBeingReceived). */
uint16_t ppmRead(uint8_t channel);

void pwmRxInit(inputFilteringMode_e initialInputFilteringMode);
