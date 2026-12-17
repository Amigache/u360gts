// Paginas LVGL del tracker (port de las paginas de hud.cpp).
//
// Sub-commits de feat/ui-lvgl:
//   C2: MENU + SETTINGS (CFG)
//   C3: DIAG + WIFI
//   C4: WIFI SCAN + WIFI PASS (teclado QWERTY)
// Mientras una pagina no este portada, su build_* es vacio y ui_screens[]
// queda a NULL: ui_goto_page() lo ignora (navegacion no-op, el boton solo
// da el feedback verde).
//
// Las paginas se construyen UNA vez en el init (lv_obj_create(NULL) ->
// screen logica 800x480) y se navega con lv_screen_load instantaneo (igual
// que el currentPage = ...; return; del HUD artesanal). Los datos
// dinamicos se refrescan con lv_timers propios que solo actuan con la
// pagina activa.

#include "ui_internal.h"

void ui_build_menu_page(void) { /* pendiente C2 */ }
void ui_update_menu_page(void) { /* pendiente C2 */ }

void ui_build_diag_page(void) { /* pendiente C3 */ }
void ui_update_diag_page(void) { /* pendiente C3 */ }

void ui_build_wifi_page(void) { /* pendiente C3 */ }
void ui_update_wifi_page(void) { /* pendiente C3 */ }

void ui_build_cfg_page(void) { /* pendiente C2 */ }
void ui_update_cfg_page(void) { /* pendiente C2 */ }

void ui_build_scan_page(void) { /* pendiente C4 */ }
void ui_update_scan_page(void) { /* pendiente C4 */ }

void ui_build_pass_page(void) { /* pendiente C4 */ }
void ui_update_pass_page(void) { /* pendiente C4 */ }