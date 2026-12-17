/*
 * Enums de la maquina de estados del menu (botones fisicos y HUD tactil).
 * Reubicados desde io/display.h (Fase 18.1 del plan de refactorizacion):
 * el renderer OLED se elimino, pero estos enums los consume el sistema
 * de menu de tracker/main.c, que sigue vivo.
 * Codigo original de Cleanflight (GPL v2 o posterior).
 */

#pragma once

typedef enum {
	MENU_IDEL=0,
	MENU_ROOT,
	MENU_CALIBRATE,
	MENU_BATTERY,
	MENU_GPS,
	MENU_TELEMETRY,
	MENU_TELEMETRY_PROTOCOL,
	MENU_TELEMETRY_BAUDRATE,
	/*MENU_SERVOTEST,
	MENU_SET,
	MENU_SOFTSERIAL,*/
	MENU_EPS,
	MENU_EPS_MODE,
	MENU_EPS_DISTANCEGAIN,
	MENU_EPS_FREQUENCY,
	MENU_EASING,
	MENU_PAN,  // pan testing
	MENU_EXIT
} menuStates_e;

typedef enum {
	OP_CALIBRATE,
	OP_VBAT,
	OP_GPS,
	OP_TELEMETRY,
	OP_EPS,
	OP_EASING,
	/*OP_SERVOTEST,
	OP_SET,
	OP_SOFTSERIAL,*/
	OP_PAN,
	OP_EXIT
} rootMenu_e;

typedef enum {
	OP_PROTOCOL,
    OP_BAUDRATE,
    OP_TELMETRY_SAVE,
	OP_TELMETRY_EXIT
} telemetryMenu_e;

typedef enum {
	OP_ENABLE,
    OP_DISABLE,
	OP_ENABLEDISABLE_EXIT
} enableDisableMenu_e;

typedef enum {
	OP_MFD,
    OP_GPS_TELEMETRY,
    OP_MAVLINK,
	OP_RVOSD,
	OP_FRSKY_D,
	OP_FRSKY_X,
	OP_LTM,
	OP_PITLAB,
	OP_CROSSFIRE,
    OP_AUTODETECT,
	OP_TELEMETRY_PROTOCOL_EXIT
	/*OP_LTM_FRSKYD*/
} telemetryProtocolMenu_e;

typedef enum {
    OP_AUTO = 0,
	OP_1200,
	OP_2400,
	OP_4800,
    OP_9600,
    OP_19200,
    OP_38400,
    OP_57600,
    OP_115200,
    OP_230400,
    OP_250000,
	OP_TELEMETRY_BAUDRATE_EXIT,
} telemetryBaudlMenu_e;

typedef enum {
    OP_MODE,
	OP_DISTANCEGAIN,
	OP_FREQUENCY,
    OP_EPS_SAVE,
	OP_EPS_EXIT
} epsMenu_e;

typedef enum {
    OP_DISABLED,
	OP_MODE1,
	OP_MODE2,
    OP_MODE3,
	OP_EPS_MODE_EXIT
} epsModeMenu_e;

typedef enum {
    OP_INCREASE,
	OP_DECREASE,
	OP_INCREASEDECREASE_EXIT
} increaseDecreaseMenu_e;

// testing menu for pan
typedef enum {
    OP_PAN_0_DEGREE,
	OP_PAN_90_DEGREE,
	OP_PAN_180_DEGREE,
	OP_PAN_270_DEGREE,
	OP_PAN_EXIT
} panDegreeMenu_e;
