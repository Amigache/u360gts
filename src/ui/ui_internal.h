#pragma once
// Cabecera interna compartida entre ui_lvgl.cpp (nucleo + pagina HUD) y
// ui_pages.cpp (MENU/CFG/DIAG/WIFI/SCAN/PASS). No es API publica del
// proyecto: solo para el modulo ui/.
#include <lvgl.h>

// ---------------------------------------------------------------------------
// Paleta RGB565 — identica a la de hud.cpp (misma paleta visual del port).
// ---------------------------------------------------------------------------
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
#define C_ROSE_IN 0x2104   // anillo interior de la rosa de los vientos
#define C_BADGE_OK_BG   0x0340
#define C_BADGE_KO_BG   0x5000
#define C_FLASH_BG      0x03E0   // fondo del feedback verde de boton pulsado

// RGB565 -> lv_color_t (r/g/b de 8 bits). En 9.x lv_color_t es una union
// (no un entero): la aritmetica va en uint8_t y lv_color_make la arma.
#define C565(h) lv_color_make((uint8_t)((((h) >> 11) & 0x1F) * 255 / 31), \
                              (uint8_t)((((h) >> 5) & 0x3F) * 255 / 63), \
                              (uint8_t)(((h) & 0x1F) * 255 / 31))

// Selector de estilo MAIN+pressed sin el warning -Wdeprecated-enum-enum-
// conversion de C++ (bitwise entre enums distintos): lv_style_selector_t es
// uint32_t, el cast silencia y es exacto.
#define SEL_MAIN_PRESSED ((lv_style_selector_t)((uint32_t)LV_PART_MAIN | (uint32_t)LV_STATE_PRESSED))

// ---------------------------------------------------------------------------
// Paginas (mismo orden/semantica que hud_page_t de hud.cpp).
// ---------------------------------------------------------------------------
typedef enum {
    PAGE_HUD = 0,
    PAGE_MENU,
    PAGE_DIAG,
    PAGE_WIFI,
    PAGE_CFG,
    PAGE_WIFI_SCAN,
    PAGE_WIFI_PASS,
    PAGE_COUNT
} ui_page_t;

extern ui_page_t ui_current_page;
extern lv_obj_t *ui_screens[PAGE_COUNT];

// ---------------------------------------------------------------------------
// Helpers del nucleo (ui_lvgl.cpp).
// ---------------------------------------------------------------------------

// Navegacion instantanea a una pagina (igual que el currentPage = ...; return;
// de hud.cpp: sin animacion). Pone a 0 el boton virtual de HOME y arranca el
// timer de la pagina destino.
void ui_goto_page(ui_page_t page);

// Banner de estado (equivale a set_banner() de hud.cpp): mensaje + 3 s de
// vigencia. Lo consumen MENU (caja de banner) y CFG (texto superior).
void ui_set_banner(const char *msg);
bool ui_banner_active(void);
const char *ui_banner_msg(void);

// Feedback verde 2 s de un boton (equivale a trigger_flash()): fondo verde +
// confirmacion sonora (confirm=true) o tap. accent = color de borde base del
// boton (para restaurarlo al expirar).
void ui_flash_button(lv_obj_t *btn, lv_color_t accent, bool confirm);

// Re-estila un boton con un acento nuevo (acentos dinamicos de MENU/CFG:
// toggle ON/OFF, estado wifi...). No-op si el boton esta en feedback verde
// (el verde del press manda hasta que expire).
void ui_button_set_accent(lv_obj_t *btn, lv_color_t accent);

// Factorias de estilo (mapean draw_button/draw_card/draw_badge/draw_rect de
// hud.cpp sobre widgets LVGL).
lv_obj_t *ui_make_button(lv_obj_t *parent, const char *text, int x, int y,
                         int w, int h, lv_color_t accent,
                         lv_event_cb_t cb, void *user_data);
lv_obj_t *ui_button_label(const lv_obj_t *btn); // label hijo del boton
void ui_style_screen(lv_obj_t *scr);

lv_obj_t *ui_make_card(lv_obj_t *parent, const char *title, int x, int y,
                       int w, int h);
lv_obj_t *ui_card_value(const lv_obj_t *card); // label de valor de la card

lv_obj_t *ui_make_badge(lv_obj_t *parent, const char *text, int x, int y,
                        int w, int h, bool ok);
void ui_badge_set(lv_obj_t *badge, const char *text, bool ok);

// Voltea la orientacion fisica (equivale a hudFlip180 de hud.cpp): cambia el
// caso de rotacion del flush_cb y el mapeo del tactil (ccw on/off).
void ui_set_flip180(bool flip);
bool ui_get_flip180(void);

// Un boton esta en feedback verde (2 s)? Los timers de pagina NO deben
// re-estilar el borde de un boton flasheando (el verde ganaria/pierde
// contra el acento dinamico); el label si se puede refrescar.
bool ui_button_is_flashing(const lv_obj_t *btn);

// ---------------------------------------------------------------------------
// Constructores/actualizadores de pagina (ui_pages.cpp). Cada build_* crea
// la screen y sus widgets; cada update_* refresca los dinamicos y se llama
// desde un lv_timer que solo actua con la pagina activa.
// ---------------------------------------------------------------------------
void ui_build_menu_page(void);
void ui_update_menu_page(void);
void ui_build_diag_page(void);
void ui_update_diag_page(void);
void ui_build_wifi_page(void);
void ui_update_wifi_page(void);
void ui_build_cfg_page(void);
void ui_update_cfg_page(void);
void ui_build_scan_page(void);
void ui_update_scan_page(void);
void ui_build_pass_page(void);
void ui_update_pass_page(void);