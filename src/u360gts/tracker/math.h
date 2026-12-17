#ifndef MATH_H
#define MATH_H

#include <stdint.h> //#include "inttypes.h"

#include "defines.h"
//#include "Arduino.h"

// Fase 5: eliminadas las declaraciones de calcTargetDistanceAndHeading y
// setHome (sin definicion ni llamadas en todo el arbol; verificada la
// palabra exacta - setHomeByLocalGps et al. son otras funciones).

//Easing functions
float easeTilt(float t, float b, float c, float d);
float easeOutQuart(float t, float b, float c, float d);
float easeOutCirc(float t, float b, float c, float d);
float easeOutExpo(float t, float b, float c, float d);
float easeOutCubic(float t, float b, float c, float d);
#endif
