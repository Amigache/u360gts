#include <Arduino.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "hud.h"
#include "wifi_manager.h"
#include "audio_ui.h"
#include "pins_config.h" // Fase 14 (P2-18): resolución LCD, fuente única de verdad

extern "C" {
#include "platform.h"
#include "tracker/defines.h"
#include "config/runtime_config.h"
#include "drivers/bus_i2c.h"
#include "drivers/pwm_output.h"

uint16_t hud_get_protocol(void);
void hud_set_protocol(uint16_t proto);
void hud_start_cal_mag(void);
void hud_start_cal_pan(void);
bool hud_is_calibrating_mag(void);
bool hud_is_calibrating_pan(void);
bool hud_has_mag(void);
int16_t hud_get_offset(void);
void hud_set_offset(int16_t off);
void hud_save_config(void);
void hud_offset_step(int16_t delta);
int16_t hud_get_effective_offset(void);
uint32_t hud_get_tlm_baud(void);
uint32_t hud_cycle_tlm_baud(void);
bool hud_feature_enabled(uint32_t mask);
void hud_feature_toggle(uint32_t mask);

extern positionVector_t targetPosition;
extern positionVector_t trackerPosition;
extern float tiltTarget;
extern uint16_t pwmPan;
extern uint16_t pwmTilt;
extern bool gotFix;
extern bool gotTelemetry;
extern bool lostTelemetry;
extern bool homeSet;
extern bool trackingStarted;
extern uint8_t telemetry_frequency;
extern int getHeading(void);
}

// Logical landscape canvas (800x480) rotated to native ST7701 MIPI-DSI panel (480x800).
// Fase 14 (P2-18): la resolución vive en pins_config.h (LCD_H_RES/LCD_V_RES);
// el lienzo lógico es el panel rotado 90°, de ahí HUD_W/HUD_H invertidos.
#define HUD_W LCD_V_RES
#define HUD_H LCD_H_RES

// RGB565 colors
#define C_BG      0x0841
#define C_PANEL   0x18E3
#define C_BORDER  0x39E7
#define C_WHITE   0xFFFF
#define C_GRAY    0xBDF7
#define C_CYAN    0x07FF
#define C_GREEN   0x07E0
#define C_RED     0xF800
#define C_AMBER   0xFD20
#define C_BTN     0x2124
#define C_BTN_ON  0x041F
// Umbral RSSI del icono Wi-Fi (Fase 14, P2-18): por encima, verde.
#define WIFI_RSSI_GOOD_DBM (-75)

static uint16_t *fb = nullptr;     // Logical 800x480 landscape buffer
static uint16_t *fbOut = nullptr;  // Native 480x800 rotated buffer for MIPI-DSI
static bool hudFlip180 = false;    // false: 90 deg CCW (default), true: 90 deg CW

typedef enum {
    PAGE_HUD = 0,
    PAGE_MENU = 1,
    PAGE_DIAG = 2,
    PAGE_WIFI = 3,
    PAGE_CFG = 4,
    PAGE_WIFI_SCAN = 5,
    PAGE_WIFI_PASS = 6,
} hud_page_t;

// Wi-Fi scan / password keyboard state
static char wifiSelectedSsid[33] = "";
static char wifiPassBuf[65] = "";
static bool kbdShift = false;
static bool kbdSym = false;

// Fase 14 (P2-18 bis): fuera los #define HUD_FEAT_* (duplicaban los valores
// de features_e de config/config.h). config.h es C++-safe (pragma once, solo
// stdint/stdbool + enum/extern/prototipos) y llega a este fichero via
// tracker/defines.h; los toggles usan ahora FEATURE_EASING/NOPID/EPS/
// AUTODETECT directamente.

static hud_page_t currentPage = PAGE_HUD;
static bool wasTouched = false;
static char statusBanner[40] = "READY";
static uint32_t bannerUntilMs = 0;

// Fase 15 (P3-30): umbral del long-press de SET HOME - debe coincidir con
// el del núcleo (tracker/main.c updateSetHomeButton: al soltar con
// >2000 ms mantenido dispara RESET HOME). El feedback de UI se dibuja en
// render_hud_page; el cruce del umbral fuerza un repintado inmediato.
#define HOME_RESET_HOLD_MS 2000
static uint32_t homeHoldStartMs = 0;
static bool homeHoldActive = false;
static bool homeLongPrev = false;

typedef struct {
    uint16_t flag;
    const char *name;
} proto_entry_t;

static const proto_entry_t protoList[] = {
    { TP_MAVLINK,       "MAVLINK" },
    { TP_FRSKY_D,       "FRSKY D" },
    { TP_FRSKY_X,       "FRSKY X" },
    { TP_LTM,           "LTM" },
    { TP_CROSSFIRE,     "CROSSFIRE" },
    { TP_MFD,           "MFD" },
    { TP_GPS_TELEMETRY, "GPS TLM" },
    { TP_RVOSD,         "RVOSD" },
    { TP_PITLAB,        "PITLAB" },
};
#define PROTO_COUNT (sizeof(protoList) / sizeof(protoList[0]))

static const char *get_proto_name(uint16_t proto)
{
    for (size_t i = 0; i < PROTO_COUNT; i++) {
        if (protoList[i].flag == proto) return protoList[i].name;
    }
    return "CUSTOM";
}

// Compact 5x7 font for ASCII 0x20 (' ') .. 0x7E ('~') (uppercase + lowercase + symbols)
static const uint8_t font5x7[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, {0x00,0x00,0x5F,0x00,0x00}, {0x00,0x07,0x00,0x07,0x00}, {0x14,0x7F,0x14,0x7F,0x14},
    {0x24,0x2A,0x7F,0x2A,0x12}, {0x23,0x13,0x08,0x64,0x62}, {0x36,0x49,0x55,0x22,0x50}, {0x00,0x05,0x03,0x00,0x00},
    {0x00,0x1C,0x22,0x41,0x00}, {0x00,0x41,0x22,0x1C,0x00}, {0x14,0x08,0x3E,0x08,0x14}, {0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00}, {0x08,0x08,0x08,0x08,0x08}, {0x00,0x60,0x60,0x00,0x00}, {0x20,0x10,0x08,0x04,0x02},
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00}, {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39}, {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E}, {0x00,0x36,0x36,0x00,0x00}, {0x00,0x56,0x36,0x00,0x00},
    {0x08,0x14,0x22,0x41,0x00}, {0x14,0x14,0x14,0x14,0x14}, {0x00,0x41,0x22,0x14,0x08}, {0x02,0x01,0x51,0x09,0x06},
    {0x32,0x49,0x79,0x41,0x3E}, {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36}, {0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C}, {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01}, {0x3E,0x41,0x49,0x49,0x7A},
    {0x7F,0x08,0x08,0x08,0x7F}, {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01}, {0x7F,0x08,0x14,0x22,0x41},
    {0x7F,0x40,0x40,0x40,0x40}, {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F}, {0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06}, {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46}, {0x46,0x49,0x49,0x49,0x31},
    {0x01,0x01,0x7F,0x01,0x01}, {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F}, {0x3F,0x40,0x38,0x40,0x3F},
    {0x63,0x14,0x08,0x14,0x63}, {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43}, {0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20}, {0x00,0x41,0x41,0x7F,0x00}, {0x04,0x02,0x01,0x02,0x04}, {0x40,0x40,0x40,0x40,0x40},
    // 0x60 '`' .. 0x7E '~'
    {0x00,0x01,0x02,0x04,0x00}, {0x20,0x54,0x54,0x54,0x78}, {0x7F,0x48,0x44,0x44,0x38}, {0x38,0x44,0x44,0x44,0x20},
    {0x38,0x44,0x44,0x48,0x7F}, {0x38,0x54,0x54,0x54,0x18}, {0x08,0x7E,0x09,0x01,0x02}, {0x0C,0x52,0x52,0x52,0x3E},
    {0x7F,0x08,0x04,0x04,0x78}, {0x00,0x44,0x7D,0x40,0x00}, {0x20,0x40,0x44,0x3D,0x00}, {0x7F,0x10,0x28,0x44,0x00},
    {0x00,0x41,0x7F,0x40,0x00}, {0x7C,0x04,0x18,0x04,0x78}, {0x7C,0x08,0x04,0x04,0x78}, {0x38,0x44,0x44,0x44,0x38},
    {0x7C,0x14,0x14,0x14,0x08}, {0x08,0x14,0x14,0x18,0x7C}, {0x7C,0x08,0x04,0x04,0x08}, {0x48,0x54,0x54,0x54,0x20},
    {0x04,0x3F,0x44,0x40,0x20}, {0x3C,0x40,0x40,0x20,0x7C}, {0x1C,0x20,0x40,0x20,0x1C}, {0x3C,0x40,0x30,0x40,0x3C},
    {0x44,0x28,0x10,0x28,0x44}, {0x0C,0x50,0x50,0x50,0x3C}, {0x44,0x64,0x54,0x4C,0x44}, {0x00,0x08,0x36,0x41,0x00},
    {0x00,0x00,0x7F,0x00,0x00}, {0x00,0x41,0x36,0x08,0x00}, {0x08,0x04,0x08,0x10,0x08},
};

static void fill_rect(int x, int y, int w, int h, uint16_t c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > HUD_W) w = HUD_W - x;
    if (y + h > HUD_H) h = HUD_H - y;
    if (w <= 0 || h <= 0) return;

    for (int row = y; row < y + h; row++) {
        uint16_t *p = &fb[row * HUD_W + x];
        for (int col = 0; col < w; col++) {
            p[col] = c;
        }
    }
}

static void draw_rect(int x, int y, int w, int h, uint16_t c)
{
    fill_rect(x, y, w, 2, c);
    fill_rect(x, y + h - 2, w, 2, c);
    fill_rect(x, y, 2, h, c);
    fill_rect(x + w - 2, y, 2, h, c);
}

static void draw_line(int x0, int y0, int x1, int y1, uint16_t c, int thickness)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    while (true) {
        fill_rect(x0 - thickness / 2, y0 - thickness / 2, thickness, thickness, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void draw_circle(int cx, int cy, int r, uint16_t c)
{
    // Fase 19: pasos adaptativos. Con 1 grado fijo, para radios grandes el
    // arco por paso supera al estampado de 2 px (r=148: 2,58 px/paso ->
    // huecos periodicos de ~0,6 px en la rosa del rumbo). Ahora la cuerda
    // queda <= ~1 px y estampados 2x2 consecutivos siempre se solapan.
    int n = (int)(r * 6.5f);
    if (n < 64) n = 64;
    for (int i = 0; i < n; i++) {
        float rad = i * (2.0f * 3.1415926f / n);
        int x = cx + (int)(sinf(rad) * r);
        int y = cy - (int)(cosf(rad) * r);
        fill_rect(x - 1, y - 1, 2, 2, c);
    }
}

static void draw_char(int x, int y, char ch, uint16_t c, int scale)
{
    if (ch < 0x20 || ch > 0x7E) ch = '?';
    const uint8_t *glyph = font5x7[ch - 0x20];
    for (int col = 0; col < 5; col++) {
        uint8_t bits = glyph[col];
        for (int row = 0; row < 7; row++) {
            if (bits & (1 << row)) {
                fill_rect(x + col * scale, y + row * scale, scale, scale, c);
            }
        }
    }
}

static void draw_wifi_icon(int cx, int cy, bool connected, int rssi)
{
    uint16_t activeCol = !connected ? C_RED : (rssi >= WIFI_RSSI_GOOD_DBM ? C_GREEN : C_AMBER);
    int bars = !connected ? 3 : (rssi >= WIFI_RSSI_GOOD_DBM ? 3 : 2);

    // Center dot
    fill_rect(cx - 2, cy - 2, 5, 5, activeCol);

    // Three upward Wi-Fi arcs (-48 deg to +48 deg)
    const int radii[3] = {7, 13, 19};
    for (int b = 0; b < 3; b++) {
        uint16_t col = (b < bars) ? activeCol : C_BORDER;
        int r = radii[b];
        for (int a = -48; a <= 48; a += 3) {
            float rad = a * 3.1415926f / 180.0f;
            int px = cx + (int)roundf(sinf(rad) * r);
            int py = cy - (int)roundf(cosf(rad) * r);
            fill_rect(px - 1, py - 1, 2, 2, col);
        }
    }

    if (!connected) {
        draw_line(cx - 12, cy, cx + 12, cy - 20, C_RED, 2);
    }
}

static void draw_text(int x, int y, const char *s, uint16_t c, int scale)
{
    while (*s) {
        draw_char(x, y, *s, c, scale);
        x += 6 * scale;
        s++;
    }
}

static void draw_badge(int x, int y, int w, const char *label, bool ok)
{
    uint16_t bg = ok ? 0x0340 : 0x5000;
    uint16_t border = ok ? C_GREEN : C_RED;
    fill_rect(x, y, w, 34, bg);
    draw_rect(x, y, w, 34, border);
    int tw = (int)strlen(label) * 12;
    draw_text(x + (w - tw) / 2, y + 10, label, C_WHITE, 2);
}

static void draw_card(int x, int y, int w, int h, const char *title, const char *val, uint16_t valColor)
{
    fill_rect(x, y, w, h, C_PANEL);
    draw_rect(x, y, w, h, C_BORDER);
    draw_text(x + 12, y + 10, title, C_GRAY, 2);
    int len = (int)strlen(val);
    int scale = (len * 24 + 24 <= w) ? 4 : 3;
    int valY = (scale == 4) ? (y + 42) : (y + 46);
    draw_text(x + 12, valY, val, valColor, scale);
}

static int flashBtnId = -1;
static uint32_t flashUntilMs = 0;

static void trigger_flash(int id)
{
    flashBtnId = id;
    flashUntilMs = millis() + 2000;
    if (id == 1 || id == 16) {
        audio_play_confirm();
    } else {
        audio_play_tap();
    }
}

static bool is_flashing(int id)
{
    return (flashBtnId == id) && ((int32_t)(flashUntilMs - millis()) > 0);
}

static void fill_round_rect(int x, int y, int w, int h, int r, uint16_t c)
{
    if (r <= 0) { fill_rect(x, y, w, h, c); return; }
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    fill_rect(x + r, y, w - 2 * r, h, c);
    fill_rect(x, y + r, r, h - 2 * r, c);
    fill_rect(x + w - r, y + r, r, h - 2 * r, c);
    for (int dy = 0; dy < r; dy++) {
        int dx = (int)(r - sqrtf((float)(r * r - (r - dy) * (r - dy))));
        fill_rect(x + dx, y + dy, w - 2 * dx, 1, c);
        fill_rect(x + dx, y + h - 1 - dy, w - 2 * dx, 1, c);
    }
}

// Fase 19: borde redondeado por resta de dos rellenos (tecnica estandar sin
// AA): rellena la forma entera con el color de borde y despues el interior
// (inset 2 px, radio r-2, esquinas concentricas) con el color de relleno.
// El borde sigue exactamente el contorno del relleno (misma primitiva, misma
// rasterizacion por filas): banda uniforme de 2 px sin huecos ni escalones
// en la tangencia recta-curva. (El muestreo viejo por filas dejaba roturas
// diagonales en las esquinas; un intento posterior con muestreo de arco
// continuo dejo escalon en la tangencia - defectos reportados por el usuario.)
static void draw_round_border(int x, int y, int w, int h, int r, uint16_t borderC, uint16_t fillC)
{
    fill_round_rect(x, y, w, h, r, borderC);
    fill_round_rect(x + 2, y + 2, w - 4, h - 4, r - 2, fillC);
}

// forceBorder (fase 15.2 bis): usa el acento como borde aunque el boton
// este pulsado. Necesario para el feedback del long-press de SET HOME:
// sin el, el cian del estado "pressed" enmascaraba el rojo previsto
// (detectado en la T6 de la fase 15 por el usuario).
static void draw_button(int x, int y, int w, int h, const char *label, uint16_t accent, bool pressed, int btnId, int fontScale, bool forceBorder = false)
{
    bool greenActive = is_flashing(btnId);
    uint16_t bg = greenActive ? 0x03E0 : (pressed ? C_BTN_ON : C_BTN);
    uint16_t border = greenActive ? C_GREEN : ((pressed && !forceBorder) ? C_CYAN : accent);
    draw_round_border(x, y, w, h, 14, border, bg);
    int tw = (int)strlen(label) * 6 * fontScale;
    int tx = x + (w - tw) / 2;
    int ty = y + (h - 7 * fontScale) / 2;
    draw_text(tx, ty, label, C_WHITE, fontScale);
}

static bool hit(uint16_t tx, uint16_t ty, int x, int y, int w, int h)
{
    return (tx >= x && tx <= x + w && ty >= y && ty <= y + h);
}

// ---------------------------------------------------------------------------
// Fase 14 (P2-21): fuente unica de verdad de la geometria de los botones
// táctiles. Antes las coordenadas de cada boton se repetian dos veces:
// una en hit() para el estado "pressed" y otra en draw_button() para el
// dibujo. Ahora cada boton tiene un solo hud_btn_t (id = el que recibe
// trigger_flash()). Las acciones siguen en el if/else de cada pagina: el
// early-return de navegacion (currentPage = ...; return;) no compone con
// una tabla de callbacks - desviacion documentada en el refactor-log.
// fill_round_rect/draw_round_rect ya eran comunes (sin duplicacion).
// ---------------------------------------------------------------------------
typedef struct {
    int16_t x, y, w, h;
    uint8_t id;
} hud_btn_t;

static bool btn_pressed(const hud_btn_t *b, bool touched, uint16_t tx, uint16_t ty)
{
    return touched && hit(tx, ty, b->x, b->y, b->w, b->h);
}

static void btn_draw(const hud_btn_t *b, const char *label, uint16_t accent, bool pressed, bool forceBorder = false)
{
    draw_button(b->x, b->y, b->w, b->h, label, accent, pressed, b->id, 2, forceBorder);
}

// Tabla de botones por pagina (solo geometria; etiqueta y acento se
// deciden al dibujar porque varios son dinamicos, generados con snprintf).
// Pagina principal (HUD)
static const hud_btn_t BTN_HOME = { 356, 366, 208, 98, 1 };
static const hud_btn_t BTN_MENU = { 576, 366, 208, 98, 2 };
// Pagina MENU / CALIBRATION
static const hud_btn_t BTN_CAL_MAG   = { 16,  106, 376, 76, 11 };
static const hud_btn_t BTN_CAL_PAN   = { 408, 106, 376, 76, 12 };
static const hud_btn_t BTN_PROTOCOL  = { 16,  194, 376, 76, 13 };
static const hud_btn_t BTN_WIFI      = { 408, 194, 376, 76, 14 };
static const hud_btn_t BTN_DIAG      = { 16,  282, 376, 76, 15 };
static const hud_btn_t BTN_SAVE_MENU = { 408, 282, 376, 76, 16 };
static const hud_btn_t BTN_BACK_HUD  = { 16,  376, 376, 88, 17 };
static const hud_btn_t BTN_SETTINGS  = { 408, 376, 376, 88, 18 };
// Pagina SETTINGS
static const hud_btn_t BTN_CFG_OFF_M  = { 16,  56,  92,  76, 41 };
static const hud_btn_t BTN_CFG_OFF_P  = { 300, 56,  92,  76, 42 };
static const hud_btn_t BTN_CFG_BAUD   = { 16,  144, 376, 64, 43 };
static const hud_btn_t BTN_CFG_EASING = { 16,  220, 182, 64, 44 };
static const hud_btn_t BTN_CFG_EPS    = { 210, 220, 182, 64, 45 };
static const hud_btn_t BTN_CFG_NOPID  = { 16,  296, 182, 64, 46 };
static const hud_btn_t BTN_CFG_AUTO   = { 210, 296, 182, 64, 47 };
static const hud_btn_t BTN_CFG_SAVE   = { 408, 376, 376, 88, 49 };
static const hud_btn_t BTN_CFG_BACK   = { 16,  376, 376, 88, 50 };
static const hud_btn_t BTN_CFG_AP     = { 408, 56,  182, 68, 51 };
static const hud_btn_t BTN_CFG_TX     = { 602, 56,  182, 68, 52 };
static const hud_btn_t BTN_CFG_FLIP   = { 408, 136, 376, 60, 53 };
// Pagina DIAG / SERVOS & PINS
static const hud_btn_t BTN_DIAG_OM   = { 16,  300, 182, 62, 21 };
static const hud_btn_t BTN_DIAG_OP   = { 210, 300, 182, 62, 22 };
static const hud_btn_t BTN_DIAG_P1   = { 408, 92,  118, 80, 23 };
static const hud_btn_t BTN_DIAG_P2   = { 537, 92,  118, 80, 24 };
static const hud_btn_t BTN_DIAG_P3   = { 666, 92,  118, 80, 25 };
static const hud_btn_t BTN_DIAG_T1   = { 408, 220, 118, 80, 26 };
static const hud_btn_t BTN_DIAG_T2   = { 537, 220, 118, 80, 27 };
static const hud_btn_t BTN_DIAG_T3   = { 666, 220, 118, 80, 28 };
static const hud_btn_t BTN_DIAG_BACK = { 16,  376, 376, 88, 29 };
// Pagina WIFI / TELEMETRY LINK
static const hud_btn_t BTN_WIFI_ELRS   = { 436, 56,  348, 66, 31 };
static const hud_btn_t BTN_WIFI_MLRS   = { 436, 134, 348, 66, 32 };
static const hud_btn_t BTN_WIFI_SCAN   = { 436, 212, 348, 66, 35 };
static const hud_btn_t BTN_WIFI_RECONN = { 436, 290, 348, 66, 33 };
static const hud_btn_t BTN_WIFI_BACK   = { 16,  376, 768, 88, 34 };
// Pagina WIFI SCAN
static const hud_btn_t BTN_SCAN_BACK   = { 16,  382, 376, 82, 61 };
static const hud_btn_t BTN_SCAN_RESCAN = { 408, 382, 376, 82, 62 };

static void set_banner(const char *msg)
{
    snprintf(statusBanner, sizeof(statusBanner), "%s", msg);
    bannerUntilMs = millis() + 3000;
}

void hud_init(st7701_lcd *lcd)
{
    (void)lcd;
    if (!fb) {
        fb = (uint16_t *)heap_caps_malloc(HUD_W * HUD_H * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!fb) {
            fb = (uint16_t *)ps_malloc(HUD_W * HUD_H * sizeof(uint16_t));
        }
    }
    if (!fbOut) {
        fbOut = (uint16_t *)heap_caps_malloc(LCD_H_RES * LCD_V_RES * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!fbOut) {
            fbOut = (uint16_t *)ps_malloc(LCD_H_RES * LCD_V_RES * sizeof(uint16_t));
        }
    }
}

static void blit_rotated(st7701_lcd *lcd)
{
    // Cache-friendly 16x16 tiled rotation from 800x480 landscape to 480x800 native MIPI-DSI
    const int TILE = 16;
    if (!hudFlip180) {
        // 90 deg CCW: landscape (lx, ly) -> native (px = 479 - ly, py = lx)
        for (int ly0 = 0; ly0 < HUD_H; ly0 += TILE) {
            for (int lx0 = 0; lx0 < HUD_W; lx0 += TILE) {
                int lyEnd = ly0 + TILE;
                int lxEnd = lx0 + TILE;
                for (int ly = ly0; ly < lyEnd; ly++) {
                    const uint16_t *srcRow = &fb[ly * HUD_W];
                    int px = (LCD_H_RES - 1) - ly;
                    for (int lx = lx0; lx < lxEnd; lx++) {
                        fbOut[lx * LCD_H_RES + px] = srcRow[lx];
                    }
                }
            }
        }
    } else {
        // 90 deg CW: landscape (lx, ly) -> native (px = ly, py = 799 - lx)
        for (int ly0 = 0; ly0 < HUD_H; ly0 += TILE) {
            for (int lx0 = 0; lx0 < HUD_W; lx0 += TILE) {
                int lyEnd = ly0 + TILE;
                int lxEnd = lx0 + TILE;
                for (int ly = ly0; ly < lyEnd; ly++) {
                    const uint16_t *srcRow = &fb[ly * HUD_W];
                    for (int lx = lx0; lx < lxEnd; lx++) {
                        int py = (LCD_V_RES - 1) - lx;
                        fbOut[py * LCD_H_RES + ly] = srcRow[lx];
                    }
                }
            }
        }
    }
    lcd->lcd_draw_bitmap(0, 0, LCD_H_RES, LCD_V_RES, fbOut);
}

static void render_hud_page(bool touched, bool tap, uint16_t tx, uint16_t ty)
{
    bool homePressed = btn_pressed(&BTN_HOME, touched, tx, ty);
    bool menuPressed = btn_pressed(&BTN_MENU, touched, tx, ty);

    // Fase 15 (P3-30): los writes de esp32_virtual_home_btn/menu_btn se
    // movieron a hud_update (mismo ciclo del polling, sin depender del
    // repintado).

    if (tap && homePressed) {
        trigger_flash(1);
    }
    if (tap && menuPressed) {
        trigger_flash(2);
        currentPage = PAGE_MENU;
        return;
    }

    // Top bar
    draw_text(16, 16, "U360GTS ESP32-P4", C_WHITE, 2);
    bool tlmOk = !lostTelemetry;
    draw_badge(236, 8, 122, tlmOk ? "TLM OK" : "NO TLM", tlmOk);
    draw_badge(366, 8, 122, gotFix ? "GPS FIX" : "NO FIX", gotFix);
    draw_badge(496, 8, 132, homeSet ? "HOME OK" : "NO HOME", homeSet);
    draw_wifi_icon(664, 34, wifi_mgr_is_connected(), wifi_mgr_get_rssi());
    char hzBuf[16];
    snprintf(hzBuf, sizeof(hzBuf), "%2u Hz", (unsigned)telemetry_frequency);
    uint16_t hzCol = (telemetry_frequency >= 10) ? C_GREEN : (telemetry_frequency > 0 ? C_AMBER : C_RED);
    draw_text(694, 14, hzBuf, hzCol, 3);

    // Left panel: large compass rose
    int cx = 178, cy = 262, r = 148;
    draw_circle(cx, cy, r, C_BORDER);
    draw_circle(cx, cy, r - 48, 0x2104);
    draw_text(cx - 6, cy - r - 20, "N", C_GRAY, 2);
    draw_text(cx + r + 8, cy - 6, "E", C_GRAY, 2);
    draw_text(cx - 6, cy + r + 8, "S", C_GRAY, 2);
    draw_text(cx - r - 20, cy - 6, "W", C_GRAY, 2);

    int hdg10 = getHeading(); // tenths of a degree (0..3599)
    bool magValid = hud_has_mag() && hdg10 >= 0 && hdg10 < 3600;
    float hdgDeg = hdg10 * 0.1f;
    if (magValid) {
        float hdgRad = hdgDeg * 3.1415926f / 180.0f;
        draw_line(cx, cy, cx + (int)(sinf(hdgRad) * (r - 14)), cy - (int)(cosf(hdgRad) * (r - 14)), C_CYAN, 4);
    }

    float brgDeg = (targetPosition.heading % 3600) * 0.1f;
    float brgRad = brgDeg * 3.1415926f / 180.0f;
    draw_line(cx, cy, cx + (int)(sinf(brgRad) * (r - 8)), cy - (int)(cosf(brgRad) * (r - 8)), C_AMBER, 4);
    fill_rect(cx - 5, cy - 5, 10, 10, C_WHITE);

    // Right column: 6 telemetry cards + 2 action buttons
    char buf[32];
    if (magValid) snprintf(buf, sizeof(buf), "%3d DEG", hdg10 / 10);
    else snprintf(buf, sizeof(buf), "NO MAG");
    draw_card(356, 56, 208, 92, "TRACKER HDG", buf, magValid ? C_CYAN : C_RED);

    snprintf(buf, sizeof(buf), "%3u DEG", (unsigned)((targetPosition.heading % 3600) / 10));
    draw_card(576, 56, 208, 92, "TARGET BRG", buf, C_AMBER);

    snprintf(buf, sizeof(buf), "%2d DEG", (int)tiltTarget);
    draw_card(356, 158, 208, 92, "ELEV TILT", buf, C_GREEN);

    snprintf(buf, sizeof(buf), "%lu M", (unsigned long)targetPosition.distance);
    draw_card(576, 158, 208, 92, "DISTANCE", buf, C_WHITE);

    snprintf(buf, sizeof(buf), "%d M", (int)targetPosition.alt);
    draw_card(356, 260, 208, 92, "ALTITUDE", buf, C_WHITE);

    snprintf(buf, sizeof(buf), "%u/%u", (unsigned)pwmPan, (unsigned)pwmTilt);
    draw_card(576, 260, 208, 92, "PWM PAN/TILT", buf, C_GRAY);

    // Fase 15 (P3-30): al cruzar los 2 s de mantenido, el botón muestra
    // que soltarlo dispara el RESET HOME del núcleo. forceBorder=true:
    // el rojo se ve aunque el botón esté pulsado (15.2 bis).
    if (homeHoldActive && (int32_t)(millis() - homeHoldStartMs) > HOME_RESET_HOLD_MS) {
        btn_draw(&BTN_HOME, "RESET HOME!", C_RED, homePressed, true);
    } else {
        btn_draw(&BTN_HOME, "SET HOME", C_BORDER, homePressed);
    }
    btn_draw(&BTN_MENU, "MENU/CAL", C_BORDER, menuPressed);
}

static void render_menu_page(bool touched, bool tap, uint16_t tx, uint16_t ty)
{
    // Fase 15 (P3-30): los writes de botones virtuales viven en hud_update.

    draw_text(16, 14, "MENU / CALIBRATION", C_WHITE, 3);

    const char *banner = statusBanner;
    uint16_t bannerCol = C_CYAN;
    if (hud_is_calibrating_mag()) { banner = "CALIBRATING MAG..."; bannerCol = C_AMBER; }
    else if (hud_is_calibrating_pan()) { banner = "CALIBRATING PAN..."; bannerCol = C_AMBER; }
    else if ((int32_t)(millis() - bannerUntilMs) > 0) {
        snprintf(statusBanner, sizeof(statusBanner), "TELEMETRIA: %s", get_proto_name(hud_get_protocol()));
        banner = statusBanner;
        bannerCol = C_GRAY;
    }
    fill_rect(16, 52, 768, 42, C_PANEL);
    draw_rect(16, 52, 768, 42, bannerCol);
    draw_text(28, 64, banner, bannerCol, 2);

    bool b1 = btn_pressed(&BTN_CAL_MAG, touched, tx, ty);
    bool b2 = btn_pressed(&BTN_CAL_PAN, touched, tx, ty);
    bool b3 = btn_pressed(&BTN_PROTOCOL, touched, tx, ty);
    bool b4 = btn_pressed(&BTN_WIFI, touched, tx, ty);
    bool b5 = btn_pressed(&BTN_DIAG, touched, tx, ty);
    bool b6 = btn_pressed(&BTN_SAVE_MENU, touched, tx, ty);
    bool b7 = btn_pressed(&BTN_BACK_HUD, touched, tx, ty);
    bool b8 = btn_pressed(&BTN_SETTINGS, touched, tx, ty);

    if (tap) {
        if (b1) {
            trigger_flash(11);
            hud_start_cal_mag();
            set_banner("MAG CAL STARTED");
        } else if (b2) {
            trigger_flash(12);
            hud_start_cal_pan();
            set_banner("PAN CAL STARTED");
        } else if (b3) {
            trigger_flash(13);
            uint16_t cur = hud_get_protocol();
            size_t nextIdx = 0;
            for (size_t i = 0; i < PROTO_COUNT; i++) {
                if (protoList[i].flag == cur) {
                    nextIdx = (i + 1) % PROTO_COUNT;
                    break;
                }
            }
            hud_set_protocol(protoList[nextIdx].flag);
            set_banner(protoList[nextIdx].name);
        } else if (b4) {
            trigger_flash(14);
            currentPage = PAGE_WIFI;
            return;
        } else if (b5) {
            trigger_flash(15);
            currentPage = PAGE_DIAG;
            return;
        } else if (b6) {
            trigger_flash(16);
            hud_save_config();
            set_banner("SAVED TO NVS!");
        } else if (b7) {
            trigger_flash(17);
            currentPage = PAGE_HUD;
            return;
        } else if (b8) {
            trigger_flash(18);
            currentPage = PAGE_CFG;
            return;
        }
    }

    char protoBtn[36];
    snprintf(protoBtn, sizeof(protoBtn), "TLM: %s", get_proto_name(hud_get_protocol()));

    char wifiBtn[36];
    wifi_target_t wt = wifi_mgr_get_target();
    const char *wTarget = (wt == WIFI_TARGET_ELRS) ? "ELRS" : (wt == WIFI_TARGET_MLRS ? "MLRS" : "CUSTOM");
    if (wifi_mgr_is_connected()) {
        snprintf(wifiBtn, sizeof(wifiBtn), "WIFI %s (%ddBm)", wTarget, wifi_mgr_get_rssi());
    } else {
        snprintf(wifiBtn, sizeof(wifiBtn), "WIFI %s: BUSCANDO", wTarget);
    }

    btn_draw(&BTN_CAL_MAG, "CAL COMPASS (MAG)", C_AMBER, b1);
    btn_draw(&BTN_CAL_PAN, "CAL PAN SERVO", C_AMBER, b2);
    btn_draw(&BTN_PROTOCOL, protoBtn, C_CYAN, b3);
    btn_draw(&BTN_WIFI, wifiBtn, wifi_mgr_is_connected() ? C_GREEN : C_AMBER, b4);
    btn_draw(&BTN_DIAG, "DIAG / SERVO TEST", C_BORDER, b5);
    btn_draw(&BTN_SAVE_MENU, "SAVE CONFIG (NVS)", C_GREEN, b6);
    btn_draw(&BTN_BACK_HUD, "< BACK TO HUD", C_BORDER, b7);
    btn_draw(&BTN_SETTINGS, "SETTINGS", C_CYAN, b8);
}

static void draw_toggle(int x, int y, int w, int h, const char *name, bool on, bool pressed, int id)
{
    char lbl[32];
    snprintf(lbl, sizeof(lbl), "%s: %s", name, on ? "ON" : "OFF");
    draw_button(x, y, w, h, lbl, on ? C_GREEN : C_BORDER, pressed, id, 2);
}

// Fase 14 (P2-21): variante de btn_draw para los toggles (misma geometria
// de la tabla, widget draw_toggle).
static void toggle_draw(const hud_btn_t *b, const char *name, bool on, bool pressed)
{
    draw_toggle(b->x, b->y, b->w, b->h, name, on, pressed, b->id);
}

static void render_cfg_page(bool touched, bool tap, uint16_t tx, uint16_t ty)
{
    // Fase 15 (P3-30): los writes de botones virtuales viven en hud_update.

    draw_text(16, 14, "SETTINGS", C_WHITE, 3);
    if ((int32_t)(millis() - bannerUntilMs) < 0) {
        draw_text(210, 20, statusBanner, C_CYAN, 2);
    }

    // Left column: offset, baud, 4 feature toggles, back
    bool oMinus = btn_pressed(&BTN_CFG_OFF_M, touched, tx, ty);
    bool oPlus  = btn_pressed(&BTN_CFG_OFF_P, touched, tx, ty);
    bool baud   = btn_pressed(&BTN_CFG_BAUD, touched, tx, ty);
    bool tEas   = btn_pressed(&BTN_CFG_EASING, touched, tx, ty);
    bool tEps   = btn_pressed(&BTN_CFG_EPS, touched, tx, ty);
    bool tNop   = btn_pressed(&BTN_CFG_NOPID, touched, tx, ty);
    bool tAut   = btn_pressed(&BTN_CFG_AUTO, touched, tx, ty);
    bool back   = btn_pressed(&BTN_CFG_BACK, touched, tx, ty);

    // Right column: Wi-Fi AP, TX power, Flip 180, Save
    bool tAp    = btn_pressed(&BTN_CFG_AP, touched, tx, ty);
    bool tTx    = btn_pressed(&BTN_CFG_TX, touched, tx, ty);
    bool tFlip  = btn_pressed(&BTN_CFG_FLIP, touched, tx, ty);
    bool save   = btn_pressed(&BTN_CFG_SAVE, touched, tx, ty);

    if (tap) {
        if (tAp)         { trigger_flash(51); wifi_mgr_set_ap_enabled(!wifi_mgr_get_ap_enabled()); }
        else if (tTx)    { trigger_flash(52); wifi_mgr_cycle_txpower(); }
        else if (tFlip)  { trigger_flash(53); hudFlip180 = !hudFlip180; set_banner("ROTATED 180"); }
        else if (oMinus) { trigger_flash(41); hud_offset_step(-1); }
        else if (oPlus)  { trigger_flash(42); hud_offset_step(1); }
        else if (baud)   { trigger_flash(43); hud_cycle_tlm_baud(); }
        else if (tEas)   { trigger_flash(44); hud_feature_toggle(FEATURE_EASING); }
        else if (tEps)   { trigger_flash(45); hud_feature_toggle(FEATURE_EPS); }
        else if (tNop)   { trigger_flash(46); hud_feature_toggle(FEATURE_NOPID); }
        else if (tAut)   { trigger_flash(47); hud_feature_toggle(FEATURE_AUTODETECT); }
        else if (save)   { trigger_flash(49); hud_save_config(); set_banner("SAVED TO NVS!"); }
        else if (back)   { trigger_flash(50); currentPage = PAGE_MENU; return; }
    }

    btn_draw(&BTN_CFG_OFF_M, "OFF -", C_BORDER, oMinus);
    fill_rect(116, 56, 176, 76, C_PANEL);
    draw_rect(116, 56, 176, 76, C_BORDER);
    char buf[48];
    snprintf(buf, sizeof(buf), "OFF %d", (int)hud_get_offset());
    draw_text(116 + (176 - (int)strlen(buf) * 18) / 2, 68, buf, C_AMBER, 3);
    snprintf(buf, sizeof(buf), "efec %d", (int)hud_get_effective_offset());
    draw_text(116 + (176 - (int)strlen(buf) * 12) / 2, 106, buf, C_GRAY, 2);
    btn_draw(&BTN_CFG_OFF_P, "OFF +", C_BORDER, oPlus);

    snprintf(buf, sizeof(buf), "TLM BAUD: %lu", (unsigned long)hud_get_tlm_baud());
    btn_draw(&BTN_CFG_BAUD, buf, C_CYAN, baud);

    toggle_draw(&BTN_CFG_EASING, "EASING", hud_feature_enabled(FEATURE_EASING), tEas);
    toggle_draw(&BTN_CFG_EPS, "EPS", hud_feature_enabled(FEATURE_EPS), tEps);
    toggle_draw(&BTN_CFG_NOPID, "NOPID", hud_feature_enabled(FEATURE_NOPID), tNop);
    toggle_draw(&BTN_CFG_AUTO, "AUTO", hud_feature_enabled(FEATURE_AUTODETECT), tAut);

    char apBtn[24], txBtn[24];
    snprintf(apBtn, sizeof(apBtn), "AP: %s", wifi_mgr_get_ap_enabled() ? "ON" : "OFF");
    snprintf(txBtn, sizeof(txBtn), "TX %.1fdBm", wifi_mgr_get_txpower_dbm());
    btn_draw(&BTN_CFG_AP, apBtn, wifi_mgr_get_ap_enabled() ? C_GREEN : C_BORDER, tAp);
    btn_draw(&BTN_CFG_TX, txBtn, C_AMBER, tTx);
    btn_draw(&BTN_CFG_FLIP, "ROTAR PANTALLA 180", C_CYAN, tFlip);

    // Wi-Fi / UDP status box
    fill_rect(408, 210, 376, 150, C_PANEL);
    draw_rect(408, 210, 376, 150, C_BORDER);
    int apc = wifi_mgr_get_ap_clients();
    snprintf(buf, sizeof(buf), "AP: %s (%d cli)", wifi_mgr_get_ap_ssid(), apc < 0 ? 0 : apc);
    draw_text(420, 228, buf, C_CYAN, 2);
    snprintf(buf, sizeof(buf), "UDP %u: %lu pkts", (unsigned)wifi_mgr_get_fwd_port(), (unsigned long)wifi_mgr_get_fwd_packets());
    draw_text(420, 266, buf, C_WHITE, 2);
    snprintf(buf, sizeof(buf), "Cortes ELRS: %lu (m:%u)",
             (unsigned long)wifi_mgr_get_sta_drops(), (unsigned)wifi_mgr_get_sta_last_reason());
    draw_text(420, 304, buf, wifi_mgr_get_sta_drops() ? C_AMBER : C_GRAY, 2);

    btn_draw(&BTN_CFG_BACK, "< BACK TO MENU", C_BORDER, back);
    btn_draw(&BTN_CFG_SAVE, "SAVE CONFIG (NVS)", C_GREEN, save);
}

static void render_diag_page(bool touched, bool tap, uint16_t tx, uint16_t ty)
{
    draw_text(16, 14, "DIAG / SERVOS & PINS", C_WHITE, 3);

    // Left column: JP1 pinout + MAG status + Offset +/-5 + Back
    fill_rect(16, 56, 376, 190, C_PANEL);
    draw_rect(16, 56, 376, 190, C_BORDER);
    draw_text(28, 70,  "JP1 PINS (3.3V ONLY):", C_CYAN, 2);
    // Fase 14 (P2-16): cadenas generadas desde los macros de target.h (via
    // platform.h) en vez de texto literal; la salida en pantalla es idéntica.
    char pinsBuf[48];
    snprintf(pinsBuf, sizeof(pinsBuf), "PAN:%d  TILT:%d  BEEP:%d",
             SERVO_PAN_GPIO_PIN, SERVO_TILT_GPIO_PIN, BEEP_GPIO_PIN);
    draw_text(28, 100, pinsBuf, C_WHITE, 2);
    snprintf(pinsBuf, sizeof(pinsBuf), "MAG I2C: %d/%d   LED:%d",
             I2C_EXT_SDA_PIN, I2C_EXT_SCL_PIN, LED0_GPIO_PIN);
    draw_text(28, 130, pinsBuf, C_WHITE, 2);
    snprintf(pinsBuf, sizeof(pinsBuf), "TLM UART:%d/%d   GPS:%d/%d",
             UART1_TX_PIN, UART1_RX_PIN, UART2_TX_PIN, UART2_RX_PIN);
    draw_text(28, 160, pinsBuf, C_WHITE, 2);
    char info[48];
    snprintf(info, sizeof(info), "MAG:%s  I2C ERR:%u", hud_has_mag() ? "OK" : "NO", (unsigned)i2cGetErrorCounter());
    draw_text(28, 198, info, hud_has_mag() ? C_GREEN : C_AMBER, 2);

    // Fase 17: salud de la via tactil (GT911 via i2c_master con timeout
    // finito + recuperacion automatica). ERR = errores I2C totales desde
    // el arranque; REC = recuperaciones exitosas. Verde si nunca ha dado
    // errores. Visibilidad en campo sin serie (mismo espiritu que el
    // contador de errores del bus MAG de arriba).
    char tpBuf[40];
    snprintf(tpBuf, sizeof(tpBuf), "TP: ERR:%lu REC:%lu",
             (unsigned long)gt911TouchGetTotalErrors(), (unsigned long)gt911TouchGetRecoveries());
    draw_text(28, 226, tpBuf, (gt911TouchGetTotalErrors() || gt911TouchGetRecoveries()) ? C_AMBER : C_GREEN, 2);

    char offBuf[32];
    snprintf(offBuf, sizeof(offBuf), "OFFSET: %d DEG", (int)hud_get_offset());
    draw_text(20, 262, offBuf, C_WHITE, 3);

    bool om = btn_pressed(&BTN_DIAG_OM, touched, tx, ty);
    bool op = btn_pressed(&BTN_DIAG_OP, touched, tx, ty);
    bool bk = btn_pressed(&BTN_DIAG_BACK, touched, tx, ty);

    // Right column: PAN test, TILT test, live PWM
    bool p1 = btn_pressed(&BTN_DIAG_P1, touched, tx, ty);
    bool p2 = btn_pressed(&BTN_DIAG_P2, touched, tx, ty);
    bool p3 = btn_pressed(&BTN_DIAG_P3, touched, tx, ty);
    bool t1 = btn_pressed(&BTN_DIAG_T1, touched, tx, ty);
    bool t2 = btn_pressed(&BTN_DIAG_T2, touched, tx, ty);
    bool t3 = btn_pressed(&BTN_DIAG_T3, touched, tx, ty);

    if (tap) {
        if (om) { trigger_flash(21); hud_set_offset((hud_get_offset() - 5 + 360) % 360); }
        else if (op) { trigger_flash(22); hud_set_offset((hud_get_offset() + 5) % 360); }
        else if (p1) { trigger_flash(23); pwmPan = 1200; pwmWriteServo(0, 1200); }
        else if (p2) { trigger_flash(24); pwmPan = 1500; pwmWriteServo(0, 1500); }
        else if (p3) { trigger_flash(25); pwmPan = 1800; pwmWriteServo(0, 1800); }
        else if (t1) { trigger_flash(26); pwmTilt = 1000; pwmWriteServo(1, 1000); }
        else if (t2) { trigger_flash(27); pwmTilt = 1500; pwmWriteServo(1, 1500); }
        else if (t3) { trigger_flash(28); pwmTilt = 2000; pwmWriteServo(1, 2000); }
        else if (bk) { trigger_flash(29); currentPage = PAGE_MENU; return; }
    }

    btn_draw(&BTN_DIAG_OM, "OFFSET -5", C_BORDER, om);
    btn_draw(&BTN_DIAG_OP, "OFFSET +5", C_BORDER, op);
    btn_draw(&BTN_DIAG_BACK, "< BACK TO MENU", C_BORDER, bk);

    draw_text(408, 62, "PAN SERVO TEST", C_CYAN, 2);
    btn_draw(&BTN_DIAG_P1, "1200", C_CYAN, p1);
    btn_draw(&BTN_DIAG_P2, "1500", C_CYAN, p2);
    btn_draw(&BTN_DIAG_P3, "1800", C_CYAN, p3);

    draw_text(408, 190, "TILT SERVO TEST", C_GREEN, 2);
    btn_draw(&BTN_DIAG_T1, "1000", C_GREEN, t1);
    btn_draw(&BTN_DIAG_T2, "1500", C_GREEN, t2);
    btn_draw(&BTN_DIAG_T3, "2000", C_GREEN, t3);

    fill_rect(408, 376, 376, 88, C_PANEL);
    draw_rect(408, 376, 376, 88, C_BORDER);
    char pwmBuf[40];
    snprintf(pwmBuf, sizeof(pwmBuf), "PAN:%u  TILT:%u", (unsigned)pwmPan, (unsigned)pwmTilt);
    draw_text(424, 410, pwmBuf, C_WHITE, 2);
}

static void render_wifi_page(bool touched, bool tap, uint16_t tx, uint16_t ty)
{
    draw_text(16, 14, "WIFI / TELEMETRY LINK", C_WHITE, 3);

    bool conn = wifi_mgr_is_connected();
    char ipBuf[24];
    wifi_mgr_get_ip(ipBuf, sizeof(ipBuf));

    draw_round_border(16, 56, 404, 300, 14, conn ? C_GREEN : C_AMBER, C_PANEL);

    char line[64];
    snprintf(line, sizeof(line), "ESTADO: %s", conn ? "CONECTADO" : "BUSCANDO...");
    draw_text(28, 76, line, conn ? C_GREEN : C_AMBER, 2);

    wifi_target_t wt = wifi_mgr_get_target();
    const char *modeStr = (wt == WIFI_TARGET_ELRS) ? "ELRS BACKPACK"
                        : (wt == WIFI_TARGET_MLRS) ? "MLRS AP UDP"
                                                   : "WIFI CUSTOM";
    snprintf(line, sizeof(line), "MODO:   %s", modeStr);
    draw_text(28, 118, line, C_CYAN, 2);

    snprintf(line, sizeof(line), "SSID: %.24s", wifi_mgr_get_target_ssid());
    draw_text(28, 160, line, C_WHITE, 2);

    snprintf(line, sizeof(line), "IP:     %s", ipBuf);
    draw_text(28, 202, line, C_WHITE, 2);

    snprintf(line, sizeof(line), "RSSI:   %d dBm", wifi_mgr_get_rssi());
    draw_text(28, 244, line, C_WHITE, 2);

    snprintf(line, sizeof(line), "UDP RX: %lu (%u/%u)", (unsigned long)wifi_mgr_get_udp_packets(),
             (unsigned)UDP_PORT_ELRS, (unsigned)UDP_PORT_MLRS);
    draw_text(28, 286, line, C_GRAY, 2);

    bool w1 = btn_pressed(&BTN_WIFI_ELRS, touched, tx, ty);
    bool w2 = btn_pressed(&BTN_WIFI_MLRS, touched, tx, ty);
    bool wScan = btn_pressed(&BTN_WIFI_SCAN, touched, tx, ty);
    bool w3 = btn_pressed(&BTN_WIFI_RECONN, touched, tx, ty);
    bool bk = btn_pressed(&BTN_WIFI_BACK, touched, tx, ty);

    if (tap) {
        if (w1) { trigger_flash(31); wifi_mgr_set_target(WIFI_TARGET_ELRS); }
        else if (w2) { trigger_flash(32); wifi_mgr_set_target(WIFI_TARGET_MLRS); }
        else if (wScan) {
            trigger_flash(35);
            wifi_mgr_start_scan();
            currentPage = PAGE_WIFI_SCAN;
            return;
        }
        else if (w3) { trigger_flash(33); wifi_mgr_reconnect(); }
        else if (bk) { trigger_flash(34); currentPage = PAGE_MENU; return; }
    }

    btn_draw(&BTN_WIFI_ELRS, "USAR ELRS BACKPACK", (wt == WIFI_TARGET_ELRS) ? C_CYAN : C_BORDER, w1);
    btn_draw(&BTN_WIFI_MLRS, "USAR MLRS AP UDP", (wt == WIFI_TARGET_MLRS) ? C_CYAN : C_BORDER, w2);
    btn_draw(&BTN_WIFI_SCAN, "ESCANEAR WIFIS", (wt == WIFI_TARGET_CUSTOM) ? C_GREEN : C_CYAN, wScan);
    btn_draw(&BTN_WIFI_RECONN, "RECONECTAR WIFI", C_AMBER, w3);
    btn_draw(&BTN_WIFI_BACK, "< BACK TO MENU", C_BORDER, bk);
}

static void render_wifi_scan_page(bool touched, bool tap, uint16_t tx, uint16_t ty)
{
    bool scanning = wifi_mgr_is_scanning();
    int count = wifi_mgr_get_scan_count();

    draw_text(16, 14, "ESCANEAR REDES WIFI", C_WHITE, 3);
    char stBuf[32];
    if (scanning) {
        snprintf(stBuf, sizeof(stBuf), "ESCANEANDO...");
        draw_text(520, 20, stBuf, C_AMBER, 2);
    } else {
        snprintf(stBuf, sizeof(stBuf), "%d REDES", count);
        draw_text(610, 20, stBuf, C_CYAN, 2);
    }

    if (scanning) {
        draw_round_border(16, 66, 768, 296, 14, C_AMBER, C_PANEL);
        draw_text(200, 198, "BUSCANDO REDES WIFI...", C_AMBER, 3);
    } else if (count == 0) {
        draw_round_border(16, 66, 768, 296, 14, C_BORDER, C_PANEL);
        draw_text(150, 198, "NO SE ENCONTRARON REDES", C_GRAY, 3);
    } else {
        for (int i = 0; i < count && i < WIFI_SCAN_MAX; i++) {
            wifi_scan_item_t item;
            if (!wifi_mgr_get_scan_item(i, &item)) continue;
            int col = i % 2;
            int row = i / 2;
            int bx = (col == 0) ? 16 : 408;
            int by = 60 + row * 78;
            int bw = 376;
            int bh = 68;
            bool p = touched && hit(tx, ty, bx, by, bw, bh);
            if (tap && p) {
                trigger_flash(70 + i);
                snprintf(wifiSelectedSsid, sizeof(wifiSelectedSsid), "%s", item.ssid);
                wifiPassBuf[0] = '\0';
                kbdShift = false;
                kbdSym = false;
                if (item.open) {
                    wifi_mgr_connect_custom(wifiSelectedSsid, "");
                    currentPage = PAGE_WIFI;
                } else {
                    currentPage = PAGE_WIFI_PASS;
                }
                return;
            }
            uint16_t sigCol = (item.rssi >= -65) ? C_GREEN : (item.rssi >= -80 ? C_AMBER : C_RED);
            uint16_t bg = p ? C_BTN_ON : C_PANEL;
            draw_round_border(bx, by, bw, bh, 12, p ? C_CYAN : C_BORDER, bg);

            char nameLine[26];
            snprintf(nameLine, sizeof(nameLine), "%.20s", item.ssid);
            draw_text(bx + 12, by + 12, nameLine, C_WHITE, 2);

            char metaLine[28];
            snprintf(metaLine, sizeof(metaLine), "%s  %ld dBm",
                     item.open ? "ABIERTA" : "WPA/KEY", (long)item.rssi);
            draw_text(bx + 12, by + 40, metaLine, sigCol, 2);
        }
    }

    bool bk = btn_pressed(&BTN_SCAN_BACK, touched, tx, ty);
    bool rs = btn_pressed(&BTN_SCAN_RESCAN, touched, tx, ty);
    if (tap) {
        if (bk) { trigger_flash(61); currentPage = PAGE_WIFI; return; }
        if (rs && !scanning) { trigger_flash(62); wifi_mgr_start_scan(); }
    }
    btn_draw(&BTN_SCAN_BACK, "< VOLVER", C_BORDER, bk);
    btn_draw(&BTN_SCAN_RESCAN, scanning ? "ESCANEANDO..." : "REESCANEAR", C_CYAN, rs);
}

static void render_wifi_pass_page(bool touched, bool tap, uint16_t tx, uint16_t ty)
{
    char hdr[48];
    snprintf(hdr, sizeof(hdr), "RED: %.30s", wifiSelectedSsid);
    draw_text(16, 8, hdr, C_CYAN, 2);

    // Password input box + Backspace button
    draw_round_border(16, 34, 616, 52, 10, C_CYAN, C_PANEL);
    size_t plen = strlen(wifiPassBuf);
    char disp[68];
    snprintf(disp, sizeof(disp), "%s_", wifiPassBuf);
    int pScale = (plen < 24) ? 3 : 2;
    const char *showStr = disp;
    if (pScale == 2 && plen > 46) {
        showStr = disp + (plen - 46);
    }
    draw_text(26, (pScale == 3) ? 49 : 53, showStr, C_WHITE, pScale);

    bool bsPressed = touched && hit(tx, ty, 644, 34, 140, 52);
    if (tap && bsPressed) {
        trigger_flash(81);
        if (plen > 0) wifiPassBuf[plen - 1] = '\0';
    }
    draw_button(644, 34, 140, 52, "BORRAR", C_RED, bsPressed, 81, 2);

    // 4-row QWERTY keyboard
    static const char *const rowsLower[3] = { "1234567890", "qwertyuiop", "asdfghjkl" };
    static const char *const rowsUpper[3] = { "1234567890", "QWERTYUIOP", "ASDFGHJKL" };
    static const char *const rowsSym[3]   = { "!@#$%&*()-", "_+=/;:.,?'", "[]{}<>\\|~" };
    const char *const *rows = kbdSym ? rowsSym : (kbdShift ? rowsUpper : rowsLower);
    const char *row4 = kbdSym ? "\"^`~-._" : (kbdShift ? "ZXCVBNM" : "zxcvbnm");

    for (int r = 0; r < 3; r++) {
        int nKeys = (int)strlen(rows[r]);
        int kw = (nKeys == 10) ? 72 : 78;
        int step = (nKeys == 10) ? 77 : 84;
        int x0 = (nKeys == 10) ? 16 : 22;
        int ky = 98 + r * 72;
        for (int i = 0; i < nKeys; i++) {
            int kx = x0 + i * step;
            bool kp = touched && hit(tx, ty, kx, ky, kw, 64);
            if (tap && kp && plen + 1 < sizeof(wifiPassBuf)) {
                audio_play_tap();
                wifiPassBuf[plen] = rows[r][i];
                wifiPassBuf[plen + 1] = '\0';
                plen++;
            }
            char lbl[2] = { rows[r][i], '\0' };
            draw_button(kx, ky, kw, 64, lbl, C_BORDER, kp, -1, 3);
        }
    }

    // Row 4: MAY + 7 keys + SYM
    int r4y = 314;
    bool shP = touched && hit(tx, ty, 16, r4y, 110, 64);
    bool syP = touched && hit(tx, ty, 672, r4y, 112, 64);
    if (tap && shP) { audio_play_tap(); kbdSym = false; kbdShift = !kbdShift; }
    if (tap && syP) { audio_play_tap(); kbdSym = !kbdSym; }
    draw_button(16, r4y, 110, 64, kbdShift ? "MAY*" : "MAY", kbdShift ? C_CYAN : C_BORDER, shP, -1, 2);
    for (int i = 0; i < 7; i++) {
        int kx = 136 + i * 76;
        bool kp = touched && hit(tx, ty, kx, r4y, 70, 64);
        if (tap && kp && plen + 1 < sizeof(wifiPassBuf)) {
            audio_play_tap();
            wifiPassBuf[plen] = row4[i];
            wifiPassBuf[plen + 1] = '\0';
            plen++;
        }
        char lbl[2] = { row4[i], '\0' };
        draw_button(kx, r4y, 70, 64, lbl, C_BORDER, kp, -1, 3);
    }
    draw_button(672, r4y, 112, 64, kbdSym ? "ABC" : "SYM", kbdSym ? C_AMBER : C_BORDER, syP, -1, 2);

    // Bottom action row
    int by = 392;
    bool cCan = touched && hit(tx, ty, 16,  by, 180, 72);
    bool cSpc = touched && hit(tx, ty, 208, by, 220, 72);
    bool cClr = touched && hit(tx, ty, 440, by, 128, 72);
    bool cCon = touched && hit(tx, ty, 580, by, 204, 72);

    if (tap) {
        if (cCan) { trigger_flash(82); currentPage = PAGE_WIFI_SCAN; return; }
        if (cSpc && plen + 1 < sizeof(wifiPassBuf)) {
            audio_play_tap();
            wifiPassBuf[plen] = ' ';
            wifiPassBuf[plen + 1] = '\0';
        }
        if (cClr) { trigger_flash(83); wifiPassBuf[0] = '\0'; }
        if (cCon) {
            trigger_flash(84);
            wifi_mgr_connect_custom(wifiSelectedSsid, wifiPassBuf);
            currentPage = PAGE_WIFI;
            return;
        }
    }

    draw_button(16,  by, 180, 72, "CANCELAR", C_BORDER, cCan, 82, 2);
    draw_button(208, by, 220, 72, "ESPACIO",  C_BORDER, cSpc, -1, 2);
    draw_button(440, by, 128, 72, "LIMPIAR",  C_AMBER,  cClr, 83, 2);
    draw_button(580, by, 204, 72, "CONECTAR", C_GREEN,  cCon, 84, 2);
}

static uint32_t lastDrawMs = 0;

void hud_update(st7701_lcd *lcd, gt911_touch *touch)
{
    if (!fb || !fbOut || !lcd) return;

    uint16_t rx = 0, ry = 0;
    bool touched = touch && touch->getTouch(&rx, &ry);
    uint16_t tx = 0, ty = 0;
    if (touched) {
        if (!hudFlip180) {
            // Inverse of 90 deg CCW: px = 479 - ly, py = lx -> lx = ry, ly = 479 - rx
            tx = (ry < LCD_V_RES) ? ry : (LCD_V_RES - 1);
            ty = (rx < LCD_H_RES) ? (uint16_t)((LCD_H_RES - 1) - rx) : 0;
        } else {
            // Inverse of 90 deg CW: px = ly, py = 799 - lx -> lx = 799 - ry, ly = rx
            tx = (ry < LCD_V_RES) ? (uint16_t)((LCD_V_RES - 1) - ry) : 0;
            ty = (rx < LCD_H_RES) ? rx : (LCD_H_RES - 1);
        }
    }

    bool tap = touched && !wasTouched;
    bool release = !touched && wasTouched;
    wasTouched = touched;

    uint32_t now = millis();

    // Fase 15 (P3-30): el estado del botón virtual de HOME se escribe en
    // el mismo ciclo del polling de táctil. Antes vivía en render_hud_page
    // (y a 0 en las demás páginas), de modo que dependía del throttle de
    // repintado (250 ms) y de la latencia del blit rotado. El núcleo lo
    // consume vía platform.h (GPIO_ReadInputDataBit, active-low). Solo se
    // asesta en la página HUD; el botón virtual de menú nunca se asestaba
    // (todos sus writes eran 0) y se elimina.
    if (currentPage == PAGE_HUD) {
        esp32_virtual_home_btn = (touched && hit(tx, ty, BTN_HOME.x, BTN_HOME.y, BTN_HOME.w, BTN_HOME.h)) ? 1 : 0;
    } else {
        esp32_virtual_home_btn = 0;
    }

    // Long-press de SET HOME (>2 s): tracking para el feedback de UI.
    bool homeDown = (esp32_virtual_home_btn == 1);
    if (homeDown) {
        if (!homeHoldActive) {
            homeHoldActive = true;
            homeHoldStartMs = now;
        }
    } else {
        homeHoldActive = false;
    }
    bool homeLong = homeHoldActive && ((int32_t)(now - homeHoldStartMs) > HOME_RESET_HOLD_MS);
    bool forceDraw = homeLong && !homeLongPrev; // cruce del umbral
    homeLongPrev = homeLong;

    if (!tap && !release && !forceDraw && (now - lastDrawMs < 250)) {
        return;
    }
    lastDrawMs = now;

    fill_rect(0, 0, HUD_W, HUD_H, C_BG);

    if (currentPage == PAGE_HUD) {
        render_hud_page(touched, tap, tx, ty);
    } else if (currentPage == PAGE_MENU) {
        render_menu_page(touched, tap, tx, ty);
    } else if (currentPage == PAGE_WIFI) {
        render_wifi_page(touched, tap, tx, ty);
    } else if (currentPage == PAGE_WIFI_SCAN) {
        render_wifi_scan_page(touched, tap, tx, ty);
    } else if (currentPage == PAGE_WIFI_PASS) {
        render_wifi_pass_page(touched, tap, tx, ty);
    } else if (currentPage == PAGE_CFG) {
        render_cfg_page(touched, tap, tx, ty);
    } else {
        render_diag_page(touched, tap, tx, ty);
    }

    blit_rotated(lcd);
}
