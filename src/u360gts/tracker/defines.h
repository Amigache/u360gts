/*
 * This file is part of u360gts, aka amv-open360tracker 32bits:
 * https://github.com/raul-ortega/amv-open360tracker-32bits
 *
 * The code below is an adaptation by Raúl Ortega of the original code written by Samuel Brucksch:
 * https://github.com/SamuelBrucksch/open360tracker
 *
 * u360gts is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * u360gts is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with u360gts.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef DEFINES_H
#define DEFINES_H

// Fase 14 (P2-19): tracker/Arduino.h ha sido borrado.
// <math.h> provee las funciones; las macros propias del tracker se
// definen mas abajo con guardas #ifndef para convivir con el Arduino.h
// del framework en unidades C++ (antes: 3 warnings de redefinicion
// en hud.cpp). HALF_PI/EULER no tenian usos y se eliminan; sq coincide
// textualmente con common/maths.h.
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include "config/config.h"

#ifndef PI
#define PI 3.1415926535897932384626433832795
#endif
#ifndef DEG_TO_RAD
#define DEG_TO_RAD 0.017453292519943295769236907684886
#endif
#ifndef RAD_TO_DEG
#define RAD_TO_DEG 57.295779513082320876798154814105
#endif
#ifndef TWO_PI
#define TWO_PI 6.283185307179586476925286766559
#endif
#ifndef radians
#define radians(deg) ((deg)*DEG_TO_RAD)
#endif
#ifndef degrees
#define degrees(rad) ((rad)*RAD_TO_DEG)
#endif
#ifndef sq
#define sq(x) ((x)*(x))
#endif

/*
 * Lat/Lon in units of millionths of a degree
 * Altitude from -32.768m to 32.767m
 * Heading from 0 to - 3599
 * Distance from 0 ... 64000 meters
 */
typedef struct {
  int32_t lat;
  int32_t lon;
  int16_t alt;
  uint16_t heading;
  uint32_t distance;
  int16_t home_alt;
}
positionVector_t;

typedef struct {
	uint16_t distance;
	uint16_t heading;
	uint16_t speed;
} epsVectorGain_t;

#define toRad(val) val * PI/180.0f
#define toDeg(val) val * 180.0f/PI

#define meter2feet(value) value * 3.2808399
#define feet2meter(value) value * 0.3048

#endif
