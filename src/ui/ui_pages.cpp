// Paginas LVGL del tracker (port de las paginas de hud.cpp).
//
// Sub-commits de feat/ui-lvgl:
//   C2: MENU + SETTINGS (CFG)
//   C3: DIAG + WIFI
//   C4: WIFI SCAN + WIFI PASS (teclado QWERTY)  <- este fichero
// Mientras una pagina no este portada, su build_* es vacio y ui_screens[]
// queda a NULL: ui_goto_page() lo ignora (navegacion no-op, el boton solo
// da el feedback verde).
//
// Las paginas se construyen UNA vez en el init (lv_obj_create(NULL) ->
// screen logica 800x480) y se navega con lv_screen_load instantaneo (igual
// que el currentPage = ...; return; del HUD artesanal). Los datos
// dinamicos se refrescan con lv_timers propios (250 ms) que solo actuan con
// la pagina activa.
//
// Convenciones con el nucleo (ui_lvgl.cpp):
// - Las acciones van en LV_EVENT_PRESSED (el "tap" de hud.cpp es el inicio
//   del toque; LVGL notifica una vez por pulsacion).
// - Feedback verde via ui_flash_button() (trigger_flash): sonido de
//   confirmacion solo en SAVE CONFIG del MENU (id 16); el resto es tap
//   (incluido el SAVE de CFG, id 49 - fiel al original).
// - Los timers de pagina NO re-estilan un boton en feedback verde:
//   ui_button_set_accent() es no-op en ese caso.
// - lv_label_set_text y los setters de estilo invalidan SIEMPRE (verificado
//   en el fuente 9.6: lv_label_mark_need_refr_text / lv_obj_set_local_style_prop
//   no comparan valores), asi que los refrescos van gateados por cambio.

#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <lvgl.h>

#include "ui_internal.h"
#include "wifi_manager.h"
#include "touch/gt911_touch.h"
#include "audio_ui.h"

extern "C" {
#include "platform.h"
#include "tracker/defines.h"
#include "config/runtime_config.h"
#include "drivers/bus_i2c.h"
#include "drivers/pwm_output.h"

// Puente con el nucleo tracker (hud_bridge.c): mismo bloque extern "C" que
// usaba hud.cpp. Sobreviven a la eliminacion de hud.cpp (sub-commit C5).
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

// PWM de servos (escritos directos por los botones de test de DIAG, fiel a
// render_diag_page; el tracker los escribe durante el tracking).
extern uint16_t pwmPan;
extern uint16_t pwmTilt;
}

// Lista de protocolos de telemetria (copia de protoList de hud.cpp).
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

// ---------------------------------------------------------------------------
// Helper comun: refresca el texto de un label solo si cambio (evita el
// churn de invalidacion a 4 Hz de los valores estaticos).
// ---------------------------------------------------------------------------
static void ui_label_set_if_changed(lv_obj_t *label, const char *txt)
{
    const char *cur = lv_label_get_text(label);
    if (cur == NULL || strcmp(cur, txt) != 0) {
        lv_label_set_text(label, txt);
    }
}

// ---------------------------------------------------------------------------
// Pagina MENU / CALIBRATION (port de render_menu_page de hud.cpp).
// Geometria de la tabla hud_btn_t: CAL_MAG {16,106,376,76}, CAL_PAN
// {408,106,376,76}, PROTOCOL {16,194,376,76}, WIFI {408,194,376,76},
// DIAG {16,282,376,76}, SAVE {408,282,376,76}, BACK {16,376,376,88},
// SETTINGS {408,376,376,88}. Banner {16,52,768,42}.
// ---------------------------------------------------------------------------

static lv_obj_t *menuBannerBox = nullptr;
static lv_obj_t *menuBannerLabel = nullptr;
static lv_obj_t *menuBtnCalMag = nullptr;
static lv_obj_t *menuBtnCalPan = nullptr;
static lv_obj_t *menuBtnProto = nullptr;
static lv_obj_t *menuBtnWifi = nullptr;
static lv_obj_t *menuBtnDiag = nullptr;
static lv_obj_t *menuBtnSave = nullptr;
static lv_obj_t *menuBtnBack = nullptr;
static lv_obj_t *menuBtnSettings = nullptr;

static void menu_cal_mag_cb(lv_event_t *e)
{
    (void)e;
    ui_flash_button(menuBtnCalMag, C565(C_AMBER), false); // trigger_flash(11): tap
    hud_start_cal_mag();
    ui_set_banner("MAG CAL STARTED");
}

static void menu_cal_pan_cb(lv_event_t *e)
{
    (void)e;
    ui_flash_button(menuBtnCalPan, C565(C_AMBER), false); // trigger_flash(12): tap
    hud_start_cal_pan();
    ui_set_banner("PAN CAL STARTED");
}

static void menu_proto_cb(lv_event_t *e)
{
    (void)e;
    ui_flash_button(menuBtnProto, C565(C_CYAN), false); // trigger_flash(13): tap
    // Ciclo de protocolo identico al de hud.cpp (si el actual no esta en la
    // lista, nextIdx se queda en 0 -> MAVLINK).
    uint16_t cur = hud_get_protocol();
    size_t nextIdx = 0;
    for (size_t i = 0; i < PROTO_COUNT; i++) {
        if (protoList[i].flag == cur) {
            nextIdx = (i + 1) % PROTO_COUNT;
            break;
        }
    }
    hud_set_protocol(protoList[nextIdx].flag);
    ui_set_banner(protoList[nextIdx].name);
}

static void menu_wifi_cb(lv_event_t *e)
{
    (void)e;
    // Acento del momento (verde conectado / ambar buscando), como el dibujo.
    ui_flash_button(menuBtnWifi,
                    wifi_mgr_is_connected() ? C565(C_GREEN) : C565(C_AMBER),
                    false); // trigger_flash(14): tap
    ui_goto_page(PAGE_WIFI); // C3: no-op hasta portar
}

static void menu_diag_cb(lv_event_t *e)
{
    (void)e;
    ui_flash_button(menuBtnDiag, C565(C_BORDER), false); // trigger_flash(15): tap
    ui_goto_page(PAGE_DIAG); // C3: no-op hasta portar
}

static void menu_save_cb(lv_event_t *e)
{
    (void)e;
    ui_flash_button(menuBtnSave, C565(C_GREEN), true); // trigger_flash(16): confirm
    hud_save_config();
    ui_set_banner("SAVED TO NVS!");
}

static void menu_back_cb(lv_event_t *e)
{
    (void)e;
    ui_flash_button(menuBtnBack, C565(C_BORDER), false); // trigger_flash(17): tap
    ui_goto_page(PAGE_HUD);
}

static void menu_settings_cb(lv_event_t *e)
{
    (void)e;
    ui_flash_button(menuBtnSettings, C565(C_CYAN), false); // trigger_flash(18): tap
    ui_goto_page(PAGE_CFG);
}

void ui_build_menu_page(void)
{
    lv_obj_t *scr = lv_obj_create(nullptr);
    ui_style_screen(scr);
    ui_screens[PAGE_MENU] = scr;

    // Titulo (scale 3 del font 5x7 -> Montserrat 20)
    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "MENU / CALIBRATION");
    lv_obj_set_style_text_color(title, C565(C_WHITE), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_pos(title, 16, 14);

    // Caja de banner: borde y texto coloreados por estado (calibracion /
    // banner activo / protocolo en gris).
    menuBannerBox = lv_obj_create(scr);
    lv_obj_set_size(menuBannerBox, 768, 42);
    lv_obj_set_pos(menuBannerBox, 16, 52);
    lv_obj_set_style_bg_color(menuBannerBox, C565(C_PANEL), LV_PART_MAIN);
    lv_obj_set_style_border_width(menuBannerBox, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(menuBannerBox, C565(C_CYAN), LV_PART_MAIN);
    lv_obj_set_style_radius(menuBannerBox, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(menuBannerBox, 0, LV_PART_MAIN);

    menuBannerLabel = lv_label_create(menuBannerBox);
    lv_label_set_text(menuBannerLabel, "READY");
    lv_obj_set_style_text_color(menuBannerLabel, C565(C_CYAN), LV_PART_MAIN);
    lv_obj_set_style_text_font(menuBannerLabel, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(menuBannerLabel, 12, 12); // (28,64) absolutos

    menuBtnCalMag = ui_make_button(scr, "CAL COMPASS (MAG)", 16, 106, 376, 76,
                                   C565(C_AMBER), menu_cal_mag_cb, nullptr);
    menuBtnCalPan = ui_make_button(scr, "CAL PAN SERVO", 408, 106, 376, 76,
                                   C565(C_AMBER), menu_cal_pan_cb, nullptr);
    menuBtnProto = ui_make_button(scr, "TLM: MAVLINK", 16, 194, 376, 76,
                                  C565(C_CYAN), menu_proto_cb, nullptr);
    menuBtnWifi = ui_make_button(scr, "WIFI CUSTOM: BUSCANDO", 408, 194, 376, 76,
                                 C565(C_AMBER), menu_wifi_cb, nullptr);
    menuBtnDiag = ui_make_button(scr, "DIAG / SERVO TEST", 16, 282, 376, 76,
                                 C565(C_BORDER), menu_diag_cb, nullptr);
    menuBtnSave = ui_make_button(scr, "SAVE CONFIG (NVS)", 408, 282, 376, 76,
                                 C565(C_GREEN), menu_save_cb, nullptr);
    menuBtnBack = ui_make_button(scr, "< BACK TO HUD", 16, 376, 376, 88,
                                 C565(C_BORDER), menu_back_cb, nullptr);
    menuBtnSettings = ui_make_button(scr, "SETTINGS", 408, 376, 376, 88,
                                     C565(C_CYAN), menu_settings_cb, nullptr);
}

void ui_update_menu_page(void)
{
    if (ui_current_page != PAGE_MENU) return;

    // Banner: la calibracion tiene prioridad; si no, el banner activo del
    // nucleo; si expiro, "TELEMETRIA: <proto>" en gris. (hud.cpp sobreescribia
    // statusBanner en esa rama; el port muestra el mismo texto sin mutar el
    // buffer del nucleo.)
    const char *banner;
    lv_color_t col;
    int colKind; // 0 ambar, 1 cian, 2 gris (gate de cambio de color)
    if (hud_is_calibrating_mag()) {
        banner = "CALIBRATING MAG...";
        col = C565(C_AMBER);
        colKind = 0;
    } else if (hud_is_calibrating_pan()) {
        banner = "CALIBRATING PAN...";
        col = C565(C_AMBER);
        colKind = 0;
    } else if (ui_banner_active()) {
        banner = ui_banner_msg();
        col = C565(C_CYAN);
        colKind = 1;
    } else {
        static char protoBanner[40];
        snprintf(protoBanner, sizeof(protoBanner), "TELEMETRIA: %s",
                 get_proto_name(hud_get_protocol()));
        banner = protoBanner;
        col = C565(C_GRAY);
        colKind = 2;
    }
    ui_label_set_if_changed(menuBannerLabel, banner);
    static int lastColKind = -1;
    if (colKind != lastColKind) {
        lastColKind = colKind;
        lv_obj_set_style_text_color(menuBannerLabel, col, LV_PART_MAIN);
        lv_obj_set_style_border_color(menuBannerBox, col, LV_PART_MAIN);
    }

    // Label dinamico del protocolo.
    char buf[36];
    snprintf(buf, sizeof(buf), "TLM: %s", get_proto_name(hud_get_protocol()));
    ui_label_set_if_changed(ui_button_label(menuBtnProto), buf);

    // Label + acento del boton wifi (estado de conexion). El acento solo se
    // re-aplica si cambia y el boton no esta en feedback verde (si lo esta,
    // se pospone: flash_restore_cb restaura el acento de la captura).
    wifi_target_t wt = wifi_mgr_get_target();
    const char *wTarget = (wt == WIFI_TARGET_ELRS) ? "ELRS"
                        : (wt == WIFI_TARGET_MLRS) ? "MLRS" : "CUSTOM";
    if (wifi_mgr_is_connected()) {
        snprintf(buf, sizeof(buf), "WIFI %s (%ddBm)", wTarget, wifi_mgr_get_rssi());
    } else {
        snprintf(buf, sizeof(buf), "WIFI %s: BUSCANDO", wTarget);
    }
    ui_label_set_if_changed(ui_button_label(menuBtnWifi), buf);
    static int lastWifiAccent = -1; // 0 ambar, 1 verde
    int acc = wifi_mgr_is_connected() ? 1 : 0;
    if (acc != lastWifiAccent && !ui_button_is_flashing(menuBtnWifi)) {
        lastWifiAccent = acc;
        ui_button_set_accent(menuBtnWifi, acc ? C565(C_GREEN) : C565(C_AMBER));
    }
}

// ---------------------------------------------------------------------------
// Pagina SETTINGS / CFG (port de render_cfg_page de hud.cpp).
// Geometria (columna derecha ajustada post-port para alinar ambas columnas
// con ritmo de 12 px entre filas; el hud.cpp original usaba AP/TX h=68,
// FLIP {408,136,376,60} y caja {408,210,376,150}): OFF- {16,56,92,76},
// panel offset {116,56,176,76}, OFF+ {300,56,92,76}, BAUD {16,144,376,64},
// toggles {16,220,182,64} / {210,220,182,64} / {16,296,182,64} /
// {210,296,182,64}, AP {408,56,182,76}, TX {602,56,182,76},
// FLIP {408,144,376,64}, caja wifi/udp {408,220,376,140},
// BACK {16,376,376,88}, SAVE {408,376,376,88}.
// ---------------------------------------------------------------------------

static lv_obj_t *cfgBannerLabel = nullptr;
static lv_obj_t *cfgOffMinus = nullptr;
static lv_obj_t *cfgOffPlus = nullptr;
static lv_obj_t *cfgOffVal = nullptr;
static lv_obj_t *cfgOffEfec = nullptr;
static lv_obj_t *cfgBtnBaud = nullptr;
static lv_obj_t *cfgTgEasing = nullptr;
static lv_obj_t *cfgTgEps = nullptr;
static lv_obj_t *cfgTgNopid = nullptr;
static lv_obj_t *cfgTgAuto = nullptr;
static lv_obj_t *cfgBtnAp = nullptr;
static lv_obj_t *cfgBtnTx = nullptr;
static lv_obj_t *cfgBtnFlip = nullptr;
static lv_obj_t *cfgLblAp = nullptr;
static lv_obj_t *cfgLblUdp = nullptr;
static lv_obj_t *cfgLblDrops = nullptr;
static lv_obj_t *cfgBtnBack = nullptr;
static lv_obj_t *cfgBtnSave = nullptr;

// Ultimos estados refrescados (gate de cambio de acentos/colores).
static bool cfgLastTgEasing = false, cfgLastTgEps = false;
static bool cfgLastTgNopid = false, cfgLastTgAuto = false;
static bool cfgLastAp = false;
static uint32_t cfgLastBaud = 0;
static int16_t cfgLastOff = -9999, cfgLastEfec = -9999;
static bool cfgLastDrops = false;

static lv_color_t cfg_toggle_accent(uint32_t mask)
{
    return hud_feature_enabled(mask) ? C565(C_GREEN) : C565(C_BORDER);
}

static void cfg_ap_cb(lv_event_t *e)
{
    (void)e;
    // Toggle primero y flash con el acento resultante (fiel al dibujo de
    // hud.cpp, que resuelve el acento despues de la accion). Ojo: NO se
    // sincroniza cfgLastAp aqui - el label lo refresca el timer de pagina
    // detectando el cambio; si el callback lo adelantara, el timer lo daria
    // por estable y el texto se quedaria congelado (bug detectado en banco).
    wifi_mgr_set_ap_enabled(!wifi_mgr_get_ap_enabled());
    ui_flash_button(cfgBtnAp,
                    wifi_mgr_get_ap_enabled() ? C565(C_GREEN) : C565(C_BORDER),
                    false); // trigger_flash(51): tap
}

static void cfg_tx_cb(lv_event_t *e)
{
    (void)e;
    wifi_mgr_cycle_txpower();
    ui_flash_button(cfgBtnTx, C565(C_AMBER), false); // trigger_flash(52): tap
}

static void cfg_flip_cb(lv_event_t *e)
{
    (void)e;
    ui_set_flip180(!ui_get_flip180()); // equivale a hudFlip180 = !hudFlip180
    ui_set_banner("ROTATED 180");
    ui_flash_button(cfgBtnFlip, C565(C_CYAN), false); // trigger_flash(53): tap
}

static void cfg_off_m_cb(lv_event_t *e)
{
    (void)e;
    hud_offset_step(-1);
    ui_flash_button(cfgOffMinus, C565(C_BORDER), false); // trigger_flash(41): tap
}

static void cfg_off_p_cb(lv_event_t *e)
{
    (void)e;
    hud_offset_step(1);
    ui_flash_button(cfgOffPlus, C565(C_BORDER), false); // trigger_flash(42): tap
}

static void cfg_baud_cb(lv_event_t *e)
{
    (void)e;
    hud_cycle_tlm_baud();
    ui_flash_button(cfgBtnBaud, C565(C_CYAN), false); // trigger_flash(43): tap
}

static void cfg_easing_cb(lv_event_t *e)
{
    (void)e;
    hud_feature_toggle(FEATURE_EASING);
    ui_flash_button(cfgTgEasing, cfg_toggle_accent(FEATURE_EASING), false); // 44: tap
}

static void cfg_eps_cb(lv_event_t *e)
{
    (void)e;
    hud_feature_toggle(FEATURE_EPS);
    ui_flash_button(cfgTgEps, cfg_toggle_accent(FEATURE_EPS), false); // 45: tap
}

static void cfg_nopid_cb(lv_event_t *e)
{
    (void)e;
    hud_feature_toggle(FEATURE_NOPID);
    ui_flash_button(cfgTgNopid, cfg_toggle_accent(FEATURE_NOPID), false); // 46: tap
}

static void cfg_auto_cb(lv_event_t *e)
{
    (void)e;
    hud_feature_toggle(FEATURE_AUTODETECT);
    ui_flash_button(cfgTgAuto, cfg_toggle_accent(FEATURE_AUTODETECT), false); // 47: tap
}

static void cfg_save_cb(lv_event_t *e)
{
    (void)e;
    hud_save_config();
    ui_set_banner("SAVED TO NVS!");
    ui_flash_button(cfgBtnSave, C565(C_GREEN), false); // trigger_flash(49): tap (fiel)
}

static void cfg_back_cb(lv_event_t *e)
{
    (void)e;
    ui_flash_button(cfgBtnBack, C565(C_BORDER), false); // trigger_flash(50): tap
    ui_goto_page(PAGE_MENU);
}

// Crea un panel (fill_rect + draw_rect de hud.cpp: fondo PANEL, borde 2 px,
// esquinas rectas). La caja wifi de WIFI pagina añade radio 14 después.
static lv_obj_t *make_panel(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *p = lv_obj_create(parent);
    lv_obj_set_size(p, w, h);
    lv_obj_set_pos(p, x, y);
    lv_obj_set_style_bg_color(p, C565(C_PANEL), LV_PART_MAIN);
    lv_obj_set_style_border_color(p, C565(C_BORDER), LV_PART_MAIN);
    lv_obj_set_style_border_width(p, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(p, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(p, 0, LV_PART_MAIN);
    return p;
}

void ui_build_cfg_page(void)
{
    lv_obj_t *scr = lv_obj_create(nullptr);
    ui_style_screen(scr);
    ui_screens[PAGE_CFG] = scr;

    // Titulo (scale 3 -> Montserrat 20) + banner del nucleo a la derecha
    // (solo visible mientras el banner este activo; draw_text(210,20)).
    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "SETTINGS");
    lv_obj_set_style_text_color(title, C565(C_WHITE), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_pos(title, 16, 14);

    cfgBannerLabel = lv_label_create(scr);
    lv_label_set_text(cfgBannerLabel, "");
    lv_obj_set_style_text_color(cfgBannerLabel, C565(C_CYAN), LV_PART_MAIN);
    lv_obj_set_style_text_font(cfgBannerLabel, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(cfgBannerLabel, 210, 20);
    lv_obj_set_hidden(cfgBannerLabel, true);

    // Fila de offset: OFF - | panel OFF n / efec n | OFF +
    cfgOffMinus = ui_make_button(scr, "OFF -", 16, 56, 92, 76,
                                 C565(C_BORDER), cfg_off_m_cb, nullptr);
    lv_obj_t *offPanel = make_panel(scr, 116, 56, 176, 76);
    cfgOffVal = lv_label_create(offPanel);
    lv_label_set_text(cfgOffVal, "OFF 0");
    lv_obj_set_style_text_color(cfgOffVal, C565(C_AMBER), LV_PART_MAIN);
    lv_obj_set_style_text_font(cfgOffVal, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_align(cfgOffVal, LV_ALIGN_TOP_MID, 0, 12); // y=68 absoluto
    cfgOffEfec = lv_label_create(offPanel);
    lv_label_set_text(cfgOffEfec, "efec 0");
    lv_obj_set_style_text_color(cfgOffEfec, C565(C_GRAY), LV_PART_MAIN);
    lv_obj_set_style_text_font(cfgOffEfec, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_align(cfgOffEfec, LV_ALIGN_TOP_MID, 0, 50); // y=106 absoluto
    cfgOffPlus = ui_make_button(scr, "OFF +", 300, 56, 92, 76,
                                C565(C_BORDER), cfg_off_p_cb, nullptr);

    // Baud de telemetria
    cfgBtnBaud = ui_make_button(scr, "TLM BAUD: 0", 16, 144, 376, 64,
                                C565(C_CYAN), cfg_baud_cb, nullptr);

    // Toggles de features (draw_toggle: "NOMBRE: ON/OFF", acento verde/borde)
    cfgTgEasing = ui_make_button(scr, "EASING: OFF", 16, 220, 182, 64,
                                 cfg_toggle_accent(FEATURE_EASING), cfg_easing_cb, nullptr);
    cfgTgEps = ui_make_button(scr, "EPS: OFF", 210, 220, 182, 64,
                              cfg_toggle_accent(FEATURE_EPS), cfg_eps_cb, nullptr);
    cfgTgNopid = ui_make_button(scr, "NOPID: OFF", 16, 296, 182, 64,
                                cfg_toggle_accent(FEATURE_NOPID), cfg_nopid_cb, nullptr);
    cfgTgAuto = ui_make_button(scr, "AUTO: OFF", 210, 296, 182, 64,
                               cfg_toggle_accent(FEATURE_AUTODETECT), cfg_auto_cb, nullptr);

    // Columna derecha: AP, TX power, rotar pantalla
    // AP/TX a alto 76 (pedido del usuario post-port): misma altura que la
    // fila OFF-/OFF+ de la columna izquierda, para que las filas de ambas
    // columnas terminen alineadas (y=132). El hud.cpp original usaba 68.
    cfgBtnAp = ui_make_button(scr, "AP: OFF", 408, 56, 182, 76,
                              C565(C_BORDER), cfg_ap_cb, nullptr);
    cfgBtnTx = ui_make_button(scr, "TX 0.0dBm", 602, 56, 182, 76,
                              C565(C_AMBER), cfg_tx_cb, nullptr);
    // FLIP al mismo nivel y alto que TLM BAUD (fila 2: y=144..208 en las
    // dos columnas).
    cfgBtnFlip = ui_make_button(scr, "ROTAR PANTALLA 180", 408, 144, 376, 64,
                                C565(C_CYAN), cfg_flip_cb, nullptr);

    // Caja de estado wifi/udp: mismo bloque vertical que los toggles
    // (220..360). Texts en relativos 12,18/56/94 (absolutos 420,238/276/314).
    lv_obj_t *statusBox = make_panel(scr, 408, 220, 376, 140);
    cfgLblAp = lv_label_create(statusBox);
    lv_label_set_text(cfgLblAp, "AP: -");
    lv_obj_set_style_text_color(cfgLblAp, C565(C_CYAN), LV_PART_MAIN);
    lv_obj_set_style_text_font(cfgLblAp, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(cfgLblAp, 12, 18);
    cfgLblUdp = lv_label_create(statusBox);
    lv_label_set_text(cfgLblUdp, "UDP 0: 0 pkts");
    lv_obj_set_style_text_color(cfgLblUdp, C565(C_WHITE), LV_PART_MAIN);
    lv_obj_set_style_text_font(cfgLblUdp, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(cfgLblUdp, 12, 56);
    cfgLblDrops = lv_label_create(statusBox);
    lv_label_set_text(cfgLblDrops, "Cortes ELRS: 0 (m:0)");
    lv_obj_set_style_text_color(cfgLblDrops, C565(C_GRAY), LV_PART_MAIN);
    lv_obj_set_style_text_font(cfgLblDrops, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(cfgLblDrops, 12, 94);

    // Fila inferior
    cfgBtnBack = ui_make_button(scr, "< BACK TO MENU", 16, 376, 376, 88,
                                C565(C_BORDER), cfg_back_cb, nullptr);
    cfgBtnSave = ui_make_button(scr, "SAVE CONFIG (NVS)", 408, 376, 376, 88,
                                C565(C_GREEN), cfg_save_cb, nullptr);
}

// Refresca un toggle (label "NOMBRE: ON/OFF" + acento) solo si el estado
// cambio; el feedback verde del press tiene prioridad sobre el acento.
static void cfg_toggle_refresh(lv_obj_t *btn, const char *name, uint32_t mask,
                               bool *lastState)
{
    bool on = hud_feature_enabled(mask);
    if (on == *lastState) return;
    *lastState = on;
    char lbl[32];
    snprintf(lbl, sizeof(lbl), "%s: %s", name, on ? "ON" : "OFF");
    lv_label_set_text(ui_button_label(btn), lbl);
    ui_button_set_accent(btn, on ? C565(C_GREEN) : C565(C_BORDER));
}

void ui_update_cfg_page(void)
{
    if (ui_current_page != PAGE_CFG) return;

    // Banner del nucleo (texto superior, solo mientras este activo).
    bool bannerActive = ui_banner_active();
    bool wasHidden = lv_obj_is_hidden(cfgBannerLabel);
    if (bannerActive) {
        ui_label_set_if_changed(cfgBannerLabel, ui_banner_msg());
        if (wasHidden) lv_obj_set_hidden(cfgBannerLabel, false);
    } else if (!wasHidden) {
        lv_obj_set_hidden(cfgBannerLabel, true);
    }

    // Offset + offset efectivo
    int16_t off = hud_get_offset();
    if (off != cfgLastOff) {
        cfgLastOff = off;
        char buf[48];
        snprintf(buf, sizeof(buf), "OFF %d", (int)off);
        lv_label_set_text(cfgOffVal, buf);
    }
    int16_t efec = hud_get_effective_offset();
    if (efec != cfgLastEfec) {
        cfgLastEfec = efec;
        char buf[48];
        snprintf(buf, sizeof(buf), "efec %d", (int)efec);
        lv_label_set_text(cfgOffEfec, buf);
    }

    // Baud
    uint32_t baud = hud_get_tlm_baud();
    if (baud != cfgLastBaud) {
        cfgLastBaud = baud;
        char buf[40];
        snprintf(buf, sizeof(buf), "TLM BAUD: %lu", (unsigned long)baud);
        lv_label_set_text(ui_button_label(cfgBtnBaud), buf);
    }

    // Toggles de features
    cfg_toggle_refresh(cfgTgEasing, "EASING", FEATURE_EASING, &cfgLastTgEasing);
    cfg_toggle_refresh(cfgTgEps, "EPS", FEATURE_EPS, &cfgLastTgEps);
    cfg_toggle_refresh(cfgTgNopid, "NOPID", FEATURE_NOPID, &cfgLastTgNopid);
    cfg_toggle_refresh(cfgTgAuto, "AUTO", FEATURE_AUTODETECT, &cfgLastTgAuto);

    // AP (label + acento) y TX power
    bool apOn = wifi_mgr_get_ap_enabled();
    if (apOn != cfgLastAp) {
        cfgLastAp = apOn;
        char buf[24];
        snprintf(buf, sizeof(buf), "AP: %s", apOn ? "ON" : "OFF");
        lv_label_set_text(ui_button_label(cfgBtnAp), buf);
        ui_button_set_accent(cfgBtnAp, apOn ? C565(C_GREEN) : C565(C_BORDER));
    }
    char buf[24];
    snprintf(buf, sizeof(buf), "TX %.1fdBm", (double)wifi_mgr_get_txpower_dbm());
    ui_label_set_if_changed(ui_button_label(cfgBtnTx), buf);

    // Caja wifi/udp
    int apc = wifi_mgr_get_ap_clients();
    snprintf(buf, sizeof(buf), "AP: %s (%d cli)", wifi_mgr_get_ap_ssid(), apc < 0 ? 0 : apc);
    ui_label_set_if_changed(cfgLblAp, buf);
    snprintf(buf, sizeof(buf), "UDP %u: %lu pkts", (unsigned)wifi_mgr_get_fwd_port(),
             (unsigned long)wifi_mgr_get_fwd_packets());
    ui_label_set_if_changed(cfgLblUdp, buf);
    bool drops = (bool)wifi_mgr_get_sta_drops();
    snprintf(buf, sizeof(buf), "Cortes ELRS: %lu (m:%u)",
             (unsigned long)wifi_mgr_get_sta_drops(),
             (unsigned)wifi_mgr_get_sta_last_reason());
    ui_label_set_if_changed(cfgLblDrops, buf);
    if (drops != cfgLastDrops) {
        cfgLastDrops = drops;
        lv_obj_set_style_text_color(cfgLblDrops, drops ? C565(C_AMBER) : C565(C_GRAY),
                                    LV_PART_MAIN);
    }
}

// ---------------------------------------------------------------------------
// Pagina DIAG / SERVOS & PINS (port de render_diag_page de hud.cpp).
// Geometria: panel JP1 {16,56,376,190}, OFFSET -5 {16,300,182,62},
// OFFSET +5 {210,300,182,62}, PAN {408/537/666, 92, 118, 80}, TILT
// {408/537/666, 220, 118, 80}, caja PWM {408,376,376,88}, BACK
// {16,376,376,88}. Los botones de servo escriben pwmPan/pwmTilt y
// disparan pwmWriteServo directamente (fiel a hud.cpp).
// ---------------------------------------------------------------------------

static lv_obj_t *diagLblMagI2c = nullptr;
static lv_obj_t *diagLblTp = nullptr;
static lv_obj_t *diagLblOffset = nullptr;
static lv_obj_t *diagLblPwm = nullptr;
static lv_obj_t *diagBtnOm = nullptr;
static lv_obj_t *diagBtnOp = nullptr;
static lv_obj_t *diagBtnP1 = nullptr;
static lv_obj_t *diagBtnP2 = nullptr;
static lv_obj_t *diagBtnP3 = nullptr;
static lv_obj_t *diagBtnT1 = nullptr;
static lv_obj_t *diagBtnT2 = nullptr;
static lv_obj_t *diagBtnT3 = nullptr;
static lv_obj_t *diagBtnBack = nullptr;

static void diag_om_cb(lv_event_t *e)
{
    (void)e;
    hud_set_offset((hud_get_offset() - 5 + 360) % 360);
    ui_flash_button(diagBtnOm, C565(C_BORDER), false); // trigger_flash(21): tap
}

static void diag_op_cb(lv_event_t *e)
{
    (void)e;
    hud_set_offset((hud_get_offset() + 5) % 360);
    ui_flash_button(diagBtnOp, C565(C_BORDER), false); // trigger_flash(22): tap
}

static void diag_back_cb(lv_event_t *e)
{
    (void)e;
    ui_flash_button(diagBtnBack, C565(C_BORDER), false); // trigger_flash(29): tap
    ui_goto_page(PAGE_MENU);
}

// Botones de test de servo: mismo pwmPan/pwmTilt + pwmWriteServo que hud.cpp.
// Los 6 son estaticos (label y acento fijos); un solo cb parametrizado por
// user_data no aplica aqui (ui_make_button registra el cb en la creacion),
// asi que cada boton lleva su propio cb.
static void diag_p1_cb(lv_event_t *e)
{
    (void)e;
    pwmPan = 1200;
    pwmWriteServo(0, 1200);
    ui_flash_button(diagBtnP1, C565(C_CYAN), false); // trigger_flash(23): tap
}

static void diag_p2_cb(lv_event_t *e)
{
    (void)e;
    pwmPan = 1500;
    pwmWriteServo(0, 1500);
    ui_flash_button(diagBtnP2, C565(C_CYAN), false); // 24: tap
}

static void diag_p3_cb(lv_event_t *e)
{
    (void)e;
    pwmPan = 1800;
    pwmWriteServo(0, 1800);
    ui_flash_button(diagBtnP3, C565(C_CYAN), false); // 25: tap
}

static void diag_t1_cb(lv_event_t *e)
{
    (void)e;
    pwmTilt = 1000;
    pwmWriteServo(1, 1000);
    ui_flash_button(diagBtnT1, C565(C_GREEN), false); // 26: tap
}

static void diag_t2_cb(lv_event_t *e)
{
    (void)e;
    pwmTilt = 1500;
    pwmWriteServo(1, 1500);
    ui_flash_button(diagBtnT2, C565(C_GREEN), false); // 27: tap
}

static void diag_t3_cb(lv_event_t *e)
{
    (void)e;
    pwmTilt = 2000;
    pwmWriteServo(1, 2000);
    ui_flash_button(diagBtnT3, C565(C_GREEN), false); // 28: tap
}

void ui_build_diag_page(void)
{
    lv_obj_t *scr = lv_obj_create(nullptr);
    ui_style_screen(scr);
    ui_screens[PAGE_DIAG] = scr;

    // Titulo (scale 3 -> Montserrat 20)
    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "DIAG / SERVOS & PINS");
    lv_obj_set_style_text_color(title, C565(C_WHITE), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_pos(title, 16, 14);

    // Panel JP1: pinout (estatico, macros de target.h via platform.h) +
    // salud MAG/I2C + salud de la via tactil (dinamicos).
    lv_obj_t *jp1 = make_panel(scr, 16, 56, 376, 190);

    lv_obj_t *l;
    l = lv_label_create(jp1);
    lv_label_set_text(l, "JP1 PINS (3.3V ONLY):");
    lv_obj_set_style_text_color(l, C565(C_CYAN), LV_PART_MAIN);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(l, 12, 14); // (28,70) absolutos

    char pinsBuf[48];
    snprintf(pinsBuf, sizeof(pinsBuf), "PAN:%d  TILT:%d  BEEP:%d",
             SERVO_PAN_GPIO_PIN, SERVO_TILT_GPIO_PIN, BEEP_GPIO_PIN);
    l = lv_label_create(jp1);
    lv_label_set_text(l, pinsBuf);
    lv_obj_set_style_text_color(l, C565(C_WHITE), LV_PART_MAIN);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(l, 12, 44); // (28,100)

    snprintf(pinsBuf, sizeof(pinsBuf), "MAG I2C: %d/%d   LED:%d",
             I2C_EXT_SDA_PIN, I2C_EXT_SCL_PIN, LED0_GPIO_PIN);
    l = lv_label_create(jp1);
    lv_label_set_text(l, pinsBuf);
    lv_obj_set_style_text_color(l, C565(C_WHITE), LV_PART_MAIN);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(l, 12, 74); // (28,130)

    snprintf(pinsBuf, sizeof(pinsBuf), "TLM UART:%d/%d   GPS:%d/%d",
             UART1_TX_PIN, UART1_RX_PIN, UART2_TX_PIN, UART2_RX_PIN);
    l = lv_label_create(jp1);
    lv_label_set_text(l, pinsBuf);
    lv_obj_set_style_text_color(l, C565(C_WHITE), LV_PART_MAIN);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(l, 12, 104); // (28,160)

    diagLblMagI2c = lv_label_create(jp1);
    lv_label_set_text(diagLblMagI2c, "MAG:--  I2C ERR:--");
    lv_obj_set_style_text_color(diagLblMagI2c, C565(C_AMBER), LV_PART_MAIN);
    lv_obj_set_style_text_font(diagLblMagI2c, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(diagLblMagI2c, 12, 142); // (28,198)

    diagLblTp = lv_label_create(jp1);
    lv_label_set_text(diagLblTp, "TP: ERR:-- REC:--");
    lv_obj_set_style_text_color(diagLblTp, C565(C_GREEN), LV_PART_MAIN);
    lv_obj_set_style_text_font(diagLblTp, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(diagLblTp, 12, 170); // (28,226)

    // Offset (scale 3 -> 20), fuera del panel (y=262 > 56+190)
    diagLblOffset = lv_label_create(scr);
    lv_label_set_text(diagLblOffset, "OFFSET: -- DEG");
    lv_obj_set_style_text_color(diagLblOffset, C565(C_WHITE), LV_PART_MAIN);
    lv_obj_set_style_text_font(diagLblOffset, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_pos(diagLblOffset, 20, 262);

    // Botones de offset y vuelta
    diagBtnOm = ui_make_button(scr, "OFFSET -5", 16, 300, 182, 62,
                               C565(C_BORDER), diag_om_cb, nullptr);
    diagBtnOp = ui_make_button(scr, "OFFSET +5", 210, 300, 182, 62,
                               C565(C_BORDER), diag_op_cb, nullptr);
    diagBtnBack = ui_make_button(scr, "< BACK TO MENU", 16, 376, 376, 88,
                                 C565(C_BORDER), diag_back_cb, nullptr);

    // Columna derecha: test PAN, test TILT, PWM en vivo
    lv_obj_t *secPan = lv_label_create(scr);
    lv_label_set_text(secPan, "PAN SERVO TEST");
    lv_obj_set_style_text_color(secPan, C565(C_CYAN), LV_PART_MAIN);
    lv_obj_set_style_text_font(secPan, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(secPan, 408, 62);

    diagBtnP1 = ui_make_button(scr, "1200", 408, 92, 118, 80,
                               C565(C_CYAN), diag_p1_cb, nullptr);
    diagBtnP2 = ui_make_button(scr, "1500", 537, 92, 118, 80,
                               C565(C_CYAN), diag_p2_cb, nullptr);
    diagBtnP3 = ui_make_button(scr, "1800", 666, 92, 118, 80,
                               C565(C_CYAN), diag_p3_cb, nullptr);

    lv_obj_t *secTilt = lv_label_create(scr);
    lv_label_set_text(secTilt, "TILT SERVO TEST");
    lv_obj_set_style_text_color(secTilt, C565(C_GREEN), LV_PART_MAIN);
    lv_obj_set_style_text_font(secTilt, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(secTilt, 408, 190);

    diagBtnT1 = ui_make_button(scr, "1000", 408, 220, 118, 80,
                               C565(C_GREEN), diag_t1_cb, nullptr);
    diagBtnT2 = ui_make_button(scr, "1500", 537, 220, 118, 80,
                               C565(C_GREEN), diag_t2_cb, nullptr);
    diagBtnT3 = ui_make_button(scr, "2000", 666, 220, 118, 80,
                               C565(C_GREEN), diag_t3_cb, nullptr);

    // Caja de PWM en vivo (el tracker escribe pwmPan/pwmTilt durante el
    // tracking; el timer la refresca solo cuando cambian).
    lv_obj_t *pwmBox = make_panel(scr, 408, 376, 376, 88);
    diagLblPwm = lv_label_create(pwmBox);
    lv_label_set_text(diagLblPwm, "PAN:--  TILT:--");
    lv_obj_set_style_text_color(diagLblPwm, C565(C_WHITE), LV_PART_MAIN);
    lv_obj_set_style_text_font(diagLblPwm, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(diagLblPwm, 16, 34); // (424,410) absolutos
}

void ui_update_diag_page(void)
{
    if (ui_current_page != PAGE_DIAG) return;

    // PWM en vivo
    static uint16_t lastPan = 0xFFFF, lastTilt = 0xFFFF;
    if (pwmPan != lastPan || pwmTilt != lastTilt) {
        lastPan = pwmPan;
        lastTilt = pwmTilt;
        char buf[40];
        snprintf(buf, sizeof(buf), "PAN:%u  TILT:%u", (unsigned)pwmPan, (unsigned)pwmTilt);
        lv_label_set_text(diagLblPwm, buf);
    }

    // Offset
    static int16_t lastOff = -9999;
    int16_t off = hud_get_offset();
    if (off != lastOff) {
        lastOff = off;
        char buf[32];
        snprintf(buf, sizeof(buf), "OFFSET: %d DEG", (int)off);
        lv_label_set_text(diagLblOffset, buf);
    }

    // MAG + contador de errores I2C del bus externo
    static bool lastMag = false;
    static uint16_t lastI2cErr = 0xFFFF;
    bool mag = hud_has_mag();
    uint16_t i2cErr = i2cGetErrorCounter();
    if (mag != lastMag || i2cErr != lastI2cErr) {
        lastMag = mag;
        lastI2cErr = i2cErr;
        char buf[48];
        snprintf(buf, sizeof(buf), "MAG:%s  I2C ERR:%u", mag ? "OK" : "NO",
                 (unsigned)i2cErr);
        lv_label_set_text(diagLblMagI2c, buf);
        lv_obj_set_style_text_color(diagLblMagI2c, mag ? C565(C_GREEN) : C565(C_AMBER),
                                    LV_PART_MAIN);
    }

    // Salud de la via tactil (GT911): ERR = errores I2C totales, REC =
    // recuperaciones exitosas (Fase 17 de hud.cpp).
    static uint32_t lastTpErr = 0xFFFFFFFF, lastTpRec = 0xFFFFFFFF;
    uint32_t tpErr = gt911TouchGetTotalErrors();
    uint32_t tpRec = gt911TouchGetRecoveries();
    if (tpErr != lastTpErr || tpRec != lastTpRec) {
        lastTpErr = tpErr;
        lastTpRec = tpRec;
        char buf[40];
        snprintf(buf, sizeof(buf), "TP: ERR:%lu REC:%lu",
                 (unsigned long)tpErr, (unsigned long)tpRec);
        lv_label_set_text(diagLblTp, buf);
        lv_obj_set_style_text_color(diagLblTp,
                                    (tpErr || tpRec) ? C565(C_AMBER) : C565(C_GREEN),
                                    LV_PART_MAIN);
    }
}

// ---------------------------------------------------------------------------
// Pagina WIFI / TELEMETRY LINK (port de render_wifi_page de hud.cpp).
// Geometria: caja de estado {16,56,404,300} (radio 14), ELRS {436,56,348,66},
// MLRS {436,134,348,66}, SCAN {436,212,348,66}, RECONN {436,290,348,66},
// BACK {16,376,768,88}. Los acentos de los 3 primeros dependen del
// objetivo (wt == ELRS/MLRS -> cian; SCAN: wt == CUSTOM -> verde).
// ---------------------------------------------------------------------------

static lv_obj_t *wifiBox = nullptr;
static lv_obj_t *wifiLblEstado = nullptr;
static lv_obj_t *wifiLblModo = nullptr;
static lv_obj_t *wifiLblSsid = nullptr;
static lv_obj_t *wifiLblIp = nullptr;
static lv_obj_t *wifiLblRssi = nullptr;
static lv_obj_t *wifiLblUdp = nullptr;
static lv_obj_t *wifiBtnElrs = nullptr;
static lv_obj_t *wifiBtnMlrs = nullptr;
static lv_obj_t *wifiBtnScan = nullptr;
static lv_obj_t *wifiBtnReconn = nullptr;
static lv_obj_t *wifiBtnBack = nullptr;

static void wifi_elrs_cb(lv_event_t *e)
{
    (void)e;
    // set_target primero y flash con el acento resultante (cian), como el
    // dibujo de hud.cpp (resuelve el acento despues de la accion).
    wifi_mgr_set_target(WIFI_TARGET_ELRS);
    ui_flash_button(wifiBtnElrs, C565(C_CYAN), false); // trigger_flash(31): tap
}

static void wifi_mlrs_cb(lv_event_t *e)
{
    (void)e;
    wifi_mgr_set_target(WIFI_TARGET_MLRS);
    ui_flash_button(wifiBtnMlrs, C565(C_CYAN), false); // 32: tap
}

static void wifi_scan_cb(lv_event_t *e)
{
    (void)e;
    wifi_mgr_start_scan();
    ui_flash_button(wifiBtnScan,
                    wifi_mgr_get_target() == WIFI_TARGET_CUSTOM
                        ? C565(C_GREEN) : C565(C_CYAN),
                    false); // 35: tap
    ui_goto_page(PAGE_WIFI_SCAN); // hud.cpp 889-893: navega al instante
}

static void wifi_reconn_cb(lv_event_t *e)
{
    (void)e;
    wifi_mgr_reconnect();
    ui_flash_button(wifiBtnReconn, C565(C_AMBER), false); // 33: tap
}

static void wifi_back_cb(lv_event_t *e)
{
    (void)e;
    ui_flash_button(wifiBtnBack, C565(C_BORDER), false); // 34: tap
    ui_goto_page(PAGE_MENU);
}

void ui_build_wifi_page(void)
{
    lv_obj_t *scr = lv_obj_create(nullptr);
    ui_style_screen(scr);
    ui_screens[PAGE_WIFI] = scr;

    // Titulo
    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "WIFI / TELEMETRY LINK");
    lv_obj_set_style_text_color(title, C565(C_WHITE), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_pos(title, 16, 14);

    // Caja de estado (draw_round_border radio 14; borde verde/ambar por
    // conexion - lo fija el timer).
    wifiBox = make_panel(scr, 16, 56, 404, 300);
    lv_obj_set_style_radius(wifiBox, 14, LV_PART_MAIN);
    lv_obj_set_style_border_color(wifiBox, C565(C_AMBER), LV_PART_MAIN);

    const struct { const char *txt; lv_color_t col; int y; } lines[] = {
        { "ESTADO: BUSCANDO...",        C565(C_AMBER), 20  },
        { "MODO:   WIFI CUSTOM",        C565(C_CYAN),  62  },
        { "SSID: ",                     C565(C_WHITE), 104 },
        { "IP:     ",                   C565(C_WHITE), 146 },
        { "RSSI:   ",                   C565(C_WHITE), 188 },
        { "UDP RX: 0 (5005/14550)",     C565(C_GRAY),  230 },
    };
    lv_obj_t **lbls[] = { &wifiLblEstado, &wifiLblModo, &wifiLblSsid,
                          &wifiLblIp, &wifiLblRssi, &wifiLblUdp };
    for (int i = 0; i < 6; i++) {
        *lbls[i] = lv_label_create(wifiBox);
        lv_label_set_text(*lbls[i], lines[i].txt);
        lv_obj_set_style_text_color(*lbls[i], lines[i].col, LV_PART_MAIN);
        lv_obj_set_style_text_font(*lbls[i], &lv_font_montserrat_16, LV_PART_MAIN);
        lv_obj_set_pos(*lbls[i], 12, lines[i].y); // x=28 absolutos
    }

    wifiBtnElrs = ui_make_button(scr, "USAR ELRS BACKPACK", 436, 56, 348, 66,
                                 C565(C_BORDER), wifi_elrs_cb, nullptr);
    wifiBtnMlrs = ui_make_button(scr, "USAR MLRS AP UDP", 436, 134, 348, 66,
                                 C565(C_BORDER), wifi_mlrs_cb, nullptr);
    wifiBtnScan = ui_make_button(scr, "ESCANEAR WIFIS", 436, 212, 348, 66,
                                 C565(C_CYAN), wifi_scan_cb, nullptr);
    wifiBtnReconn = ui_make_button(scr, "RECONECTAR WIFI", 436, 290, 348, 66,
                                   C565(C_AMBER), wifi_reconn_cb, nullptr);
    wifiBtnBack = ui_make_button(scr, "< BACK TO MENU", 16, 376, 768, 88,
                                 C565(C_BORDER), wifi_back_cb, nullptr);
}

void ui_update_wifi_page(void)
{
    if (ui_current_page != PAGE_WIFI) return;

    bool conn = wifi_mgr_is_connected();
    wifi_target_t wt = wifi_mgr_get_target();
    char line[64];

    // Caja + ESTADO: color por conexion (borde de la caja y texto).
    static int lastConn = -1;
    if ((int)conn != lastConn) {
        lastConn = conn;
        lv_obj_set_style_border_color(wifiBox, conn ? C565(C_GREEN) : C565(C_AMBER),
                                      LV_PART_MAIN);
        snprintf(line, sizeof(line), "ESTADO: %s", conn ? "CONECTADO" : "BUSCANDO...");
        lv_label_set_text(wifiLblEstado, line);
        lv_obj_set_style_text_color(wifiLblEstado, conn ? C565(C_GREEN) : C565(C_AMBER),
                                    LV_PART_MAIN);
    }

    // MODO + acentos de los 3 botones de objetivo.
    static int lastWt = -1;
    if ((int)wt != lastWt) {
        lastWt = wt;
        const char *modeStr = (wt == WIFI_TARGET_ELRS) ? "ELRS BACKPACK"
                            : (wt == WIFI_TARGET_MLRS) ? "MLRS AP UDP"
                                                       : "WIFI CUSTOM";
        snprintf(line, sizeof(line), "MODO:   %s", modeStr);
        lv_label_set_text(wifiLblModo, line);
        ui_button_set_accent(wifiBtnElrs,
                             wt == WIFI_TARGET_ELRS ? C565(C_CYAN) : C565(C_BORDER));
        ui_button_set_accent(wifiBtnMlrs,
                             wt == WIFI_TARGET_MLRS ? C565(C_CYAN) : C565(C_BORDER));
        ui_button_set_accent(wifiBtnScan,
                             wt == WIFI_TARGET_CUSTOM ? C565(C_GREEN) : C565(C_CYAN));
    }

    // SSID objetivo / IP / RSSI (gate por cambio de texto).
    snprintf(line, sizeof(line), "SSID: %.24s", wifi_mgr_get_target_ssid());
    ui_label_set_if_changed(wifiLblSsid, line);
    char ipBuf[24];
    wifi_mgr_get_ip(ipBuf, sizeof(ipBuf));
    snprintf(line, sizeof(line), "IP:     %s", ipBuf);
    ui_label_set_if_changed(wifiLblIp, line);
    snprintf(line, sizeof(line), "RSSI:   %d dBm", wifi_mgr_get_rssi());
    ui_label_set_if_changed(wifiLblRssi, line);

    // UDP RX (el contador sube con cada paquete recibido).
    static uint32_t lastUdp = 0xFFFFFFFF;
    uint32_t udpPkt = wifi_mgr_get_udp_packets();
    if (udpPkt != lastUdp) {
        lastUdp = udpPkt;
        snprintf(line, sizeof(line), "UDP RX: %lu (%u/%u)", (unsigned long)udpPkt,
                 (unsigned)UDP_PORT_ELRS, (unsigned)UDP_PORT_MLRS);
        lv_label_set_text(wifiLblUdp, line);
    }
}

// ---------------------------------------------------------------------------
// Estado compartido wifi scan/teclado (equivale a las estaticas de hud.cpp:
// wifiSelectedSsid, wifiPassBuf, kbdShift, kbdSym). La pagina SCAN las
// prepara al elegir red; la pagina PASS las consume.
// ---------------------------------------------------------------------------
static char wifiSelectedSsid[33] = "";
static char wifiPassBuf[65] = "";
static bool kbdShift = false;
static bool kbdSym = false;

// ---------------------------------------------------------------------------
// Pagina WIFI SCAN (port de render_wifi_scan_page de hud.cpp).
// Geometria: status derecho ((520,20) escaneando ambar / (610,20) "%d
// REDES" cian), caja grande {16,66,768,296} radio 14 (solo escaneando /
// 0 redes), 8 tarjetas de red 376x68 radio 12 en 2 columnas (bx 16/408,
// by 60+fila*78), BACK {16,382,376,82}, RESCAN {408,382,376,82}.
// Los lv_obj de tarjeta son clickable por defecto en 9.6 (lv_obj.c
// lv_obj_constructor: obj->clickable = 1), asi que LV_EVENT_PRESSED
// dispara sin flags extra.
// ---------------------------------------------------------------------------

static lv_obj_t *scanStatus = nullptr;
static lv_obj_t *scanBox = nullptr;
static lv_obj_t *scanBoxMsg = nullptr;
static lv_obj_t *scanCards[WIFI_SCAN_MAX] = {nullptr};
static lv_obj_t *scanCardName[WIFI_SCAN_MAX] = {nullptr};
static lv_obj_t *scanCardMeta[WIFI_SCAN_MAX] = {nullptr};
static lv_obj_t *scanBtnBack = nullptr;
static lv_obj_t *scanBtnRescan = nullptr;

static void scan_item_cb(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    wifi_scan_item_t item;
    if (!wifi_mgr_get_scan_item(i, &item)) return;
    // trigger_flash(70+i): solo sonido tap (el flash verde no llega a
    // verse porque la pagina navega al instante - hud.cpp tampoco pinta
    // el flash en las tarjetas).
    audio_play_tap();
    snprintf(wifiSelectedSsid, sizeof(wifiSelectedSsid), "%s", item.ssid);
    wifiPassBuf[0] = '\0';
    kbdShift = false;
    kbdSym = false;
    if (item.open) {
        wifi_mgr_connect_custom(wifiSelectedSsid, "");
        ui_goto_page(PAGE_WIFI);
    } else {
        ui_goto_page(PAGE_WIFI_PASS);
    }
}

static void scan_back_cb(lv_event_t *e)
{
    (void)e;
    ui_flash_button(scanBtnBack, C565(C_BORDER), false); // trigger_flash(61): tap
    ui_goto_page(PAGE_WIFI);
}

static void scan_rescan_cb(lv_event_t *e)
{
    (void)e;
    if (wifi_mgr_is_scanning()) return; // fiel: durante el scan no hace nada
    ui_flash_button(scanBtnRescan, C565(C_CYAN), false); // 62: tap
    wifi_mgr_start_scan();
}

void ui_build_scan_page(void)
{
    lv_obj_t *scr = lv_obj_create(nullptr);
    ui_style_screen(scr);
    ui_screens[PAGE_WIFI_SCAN] = scr;

    // Titulo (scale 3 -> Montserrat 20)
    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "ESCANEAR REDES WIFI");
    lv_obj_set_style_text_color(title, C565(C_WHITE), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_pos(title, 16, 14);

    // Status derecho (posicion/color/texto por estado: los fija el timer)
    scanStatus = lv_label_create(scr);
    lv_label_set_text(scanStatus, "");
    lv_obj_set_style_text_font(scanStatus, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(scanStatus, C565(C_AMBER), LV_PART_MAIN);
    lv_obj_set_pos(scanStatus, 520, 20);

    // Caja grande (escaneando / 0 redes): radio 14, borde por estado.
    scanBox = lv_obj_create(scr);
    lv_obj_set_size(scanBox, 768, 296);
    lv_obj_set_pos(scanBox, 16, 66);
    lv_obj_set_style_bg_color(scanBox, C565(C_PANEL), LV_PART_MAIN);
    lv_obj_set_style_border_width(scanBox, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(scanBox, C565(C_AMBER), LV_PART_MAIN);
    lv_obj_set_style_radius(scanBox, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scanBox, 0, LV_PART_MAIN);

    scanBoxMsg = lv_label_create(scanBox);
    lv_label_set_text(scanBoxMsg, "");
    lv_obj_set_style_text_font(scanBoxMsg, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_style_text_color(scanBoxMsg, C565(C_AMBER), LV_PART_MAIN);
    lv_obj_set_pos(scanBoxMsg, 184, 132); // (200,198) absolutos

    // Tarjetas de red (2 columnas x 4 filas), ocultas hasta el primer scan.
    for (int i = 0; i < WIFI_SCAN_MAX; i++) {
        int col = i % 2;
        int row = i / 2;
        int bx = (col == 0) ? 16 : 408;
        int by = 60 + row * 78;
        scanCards[i] = lv_obj_create(scr);
        lv_obj_set_size(scanCards[i], 376, 68);
        lv_obj_set_pos(scanCards[i], bx, by);
        lv_obj_set_style_bg_color(scanCards[i], C565(C_PANEL), LV_PART_MAIN);
        lv_obj_set_style_bg_color(scanCards[i], C565(C_BTN_ON), SEL_MAIN_PRESSED);
        lv_obj_set_style_border_width(scanCards[i], 2, LV_PART_MAIN);
        lv_obj_set_style_border_color(scanCards[i], C565(C_BORDER), LV_PART_MAIN);
        lv_obj_set_style_border_color(scanCards[i], C565(C_CYAN), SEL_MAIN_PRESSED);
        lv_obj_set_style_radius(scanCards[i], 12, LV_PART_MAIN);
        lv_obj_set_style_pad_all(scanCards[i], 0, LV_PART_MAIN);
        lv_obj_add_event_cb(scanCards[i], scan_item_cb, LV_EVENT_PRESSED,
                            (void *)(intptr_t)i);
        lv_obj_set_hidden(scanCards[i], true);

        scanCardName[i] = lv_label_create(scanCards[i]);
        lv_label_set_text(scanCardName[i], "");
        lv_obj_set_style_text_color(scanCardName[i], C565(C_WHITE), LV_PART_MAIN);
        lv_obj_set_style_text_font(scanCardName[i], &lv_font_montserrat_16, LV_PART_MAIN);
        lv_obj_set_pos(scanCardName[i], 12, 12);

        scanCardMeta[i] = lv_label_create(scanCards[i]);
        lv_label_set_text(scanCardMeta[i], "");
        lv_obj_set_style_text_font(scanCardMeta[i], &lv_font_montserrat_16, LV_PART_MAIN);
        lv_obj_set_pos(scanCardMeta[i], 12, 40);
    }

    scanBtnBack = ui_make_button(scr, "< VOLVER", 16, 382, 376, 82,
                                 C565(C_BORDER), scan_back_cb, nullptr);
    scanBtnRescan = ui_make_button(scr, "REESCANEAR", 408, 382, 376, 82,
                                   C565(C_CYAN), scan_rescan_cb, nullptr);
}

void ui_update_scan_page(void)
{
    if (ui_current_page != PAGE_WIFI_SCAN) return;

    bool scanning = wifi_mgr_is_scanning();
    int count = wifi_mgr_get_scan_count();

    // Gate de refresco: modo (0 escaneando / 1 sin redes / 2 con redes),
    // flanco de scanning (el fin del scan repinta aunque el count repita
    // el anterior) y count.
    static int lastMode = -1;
    static int lastCount = -1;
    static bool scanningPrev = false;
    int mode = scanning ? 0 : (count == 0 ? 1 : 2);
    bool edge = (mode != lastMode) || (scanning != scanningPrev);
    scanningPrev = scanning;
    if (!edge && count == lastCount) return;
    lastMode = mode;
    lastCount = count;

    char stBuf[32];

    if (scanning) {
        lv_label_set_text(scanStatus, "ESCANEANDO...");
        lv_obj_set_style_text_color(scanStatus, C565(C_AMBER), LV_PART_MAIN);
        lv_obj_set_pos(scanStatus, 520, 20);
        lv_obj_set_hidden(scanBox, false);
        lv_obj_set_style_border_color(scanBox, C565(C_AMBER), LV_PART_MAIN);
        lv_label_set_text(scanBoxMsg, "BUSCANDO REDES WIFI...");
        lv_obj_set_style_text_color(scanBoxMsg, C565(C_AMBER), LV_PART_MAIN);
        lv_obj_set_pos(scanBoxMsg, 184, 132);
        for (int i = 0; i < WIFI_SCAN_MAX; i++) lv_obj_set_hidden(scanCards[i], true);
        lv_label_set_text(ui_button_label(scanBtnRescan), "ESCANEANDO...");
        return;
    }

    snprintf(stBuf, sizeof(stBuf), "%d REDES", count);
    lv_label_set_text(scanStatus, stBuf);
    lv_obj_set_style_text_color(scanStatus, C565(C_CYAN), LV_PART_MAIN);
    lv_obj_set_pos(scanStatus, 610, 20);
    lv_label_set_text(ui_button_label(scanBtnRescan), "REESCANEAR");

    if (count == 0) {
        lv_obj_set_hidden(scanBox, false);
        lv_obj_set_style_border_color(scanBox, C565(C_BORDER), LV_PART_MAIN);
        lv_label_set_text(scanBoxMsg, "NO SE ENCONTRARON REDES");
        lv_obj_set_style_text_color(scanBoxMsg, C565(C_GRAY), LV_PART_MAIN);
        lv_obj_set_pos(scanBoxMsg, 134, 132); // (150,198) absolutos
        for (int i = 0; i < WIFI_SCAN_MAX; i++) lv_obj_set_hidden(scanCards[i], true);
        return;
    }

    // Con redes: la caja grande se esconde y se pintan las tarjetas
    // (nombre %.20s + meta "ABIERTA/WPA/KEY  rssi dBm" con color por
    // senal: >= -65 verde, >= -80 ambar, resto rojo).
    lv_obj_set_hidden(scanBox, true);
    for (int i = 0; i < WIFI_SCAN_MAX; i++) {
        wifi_scan_item_t item;
        bool have = (i < count) && wifi_mgr_get_scan_item(i, &item);
        if (!have) {
            lv_obj_set_hidden(scanCards[i], true);
            continue;
        }
        lv_obj_set_hidden(scanCards[i], false);
        char nameLine[26];
        snprintf(nameLine, sizeof(nameLine), "%.20s", item.ssid);
        ui_label_set_if_changed(scanCardName[i], nameLine);
        char metaLine[28];
        snprintf(metaLine, sizeof(metaLine), "%s  %ld dBm",
                 item.open ? "ABIERTA" : "WPA/KEY", (long)item.rssi);
        ui_label_set_if_changed(scanCardMeta[i], metaLine);
        lv_obj_set_style_text_color(scanCardMeta[i],
                                    item.rssi >= -65 ? C565(C_GREEN)
                                    : (item.rssi >= -80 ? C565(C_AMBER) : C565(C_RED)),
                                    LV_PART_MAIN);
    }
}

// ---------------------------------------------------------------------------
// Pagina WIFI PASS: teclado QWERTY (port de render_wifi_pass_page de
// hud.cpp). Teclado fiel con bucle de lv_button (no lv_keyboard, aunque
// existe en 9.6): misma geometria (filas de 10/10/9 teclas de 72/78 px,
// fila 4 MAY + 7 teclas + SYM, fila de acciones), mismos estados
// shift/sym y mismo tecleo (audio_play_tap + append con guarda de buffer).
// ---------------------------------------------------------------------------

// Tabla del teclado (fiel a hud.cpp).
static const char *const kbdRowsLower[3] = { "1234567890", "qwertyuiop", "asdfghjkl" };
static const char *const kbdRowsUpper[3] = { "1234567890", "QWERTYUIOP", "ASDFGHJKL" };
static const char *const kbdRowsSym[3]   = { "!@#$%&*()-", "_+=/;:.,?'", "[]{}<>\\|~" };
static const int kbdRowKeys[3] = { 10, 10, 9 };

static const char *const *kbd_rows(void)
{
    return kbdSym ? kbdRowsSym : (kbdShift ? kbdRowsUpper : kbdRowsLower);
}

static const char *kbd_row4(void)
{
    return kbdSym ? "\"^`~-._" : (kbdShift ? "ZXCVBNM" : "zxcvbnm");
}

static lv_obj_t *passHdr = nullptr;
static lv_obj_t *passDisp = nullptr;
static lv_obj_t *passBtnBs = nullptr;
static lv_obj_t *passKeys[4][10] = {{nullptr}}; // filas 0-2 + fila 4 (7 teclas)
static lv_obj_t *passBtnMay = nullptr;
static lv_obj_t *passBtnSym = nullptr;
static lv_obj_t *passBtnCan = nullptr;
static lv_obj_t *passBtnSpc = nullptr;
static lv_obj_t *passBtnClr = nullptr;
static lv_obj_t *passBtnCon = nullptr;

static void pass_refresh_keyboard(void); // definida tras los callbacks

// user_data codifica (fila, indice) como fila*16 + i (i < 10 < 16).
static void pass_key_cb(lv_event_t *e)
{
    int v = (int)(intptr_t)lv_event_get_user_data(e);
    int r = v / 16, i = v % 16;
    char ch = (r == 3) ? kbd_row4()[i] : kbd_rows()[r][i];
    size_t plen = strlen(wifiPassBuf);
    if (plen + 1 < sizeof(wifiPassBuf)) {
        audio_play_tap();
        wifiPassBuf[plen] = ch;
        wifiPassBuf[plen + 1] = '\0';
    }
}

static void pass_bs_cb(lv_event_t *e)
{
    (void)e;
    size_t plen = strlen(wifiPassBuf);
    if (plen > 0) wifiPassBuf[plen - 1] = '\0';
    ui_flash_button(passBtnBs, C565(C_RED), false); // trigger_flash(81): tap
}

static void pass_may_cb(lv_event_t *e)
{
    (void)e;
    audio_play_tap();
    kbdSym = false;
    kbdShift = !kbdShift;
    pass_refresh_keyboard();
}

static void pass_sym_cb(lv_event_t *e)
{
    (void)e;
    audio_play_tap();
    kbdSym = !kbdSym;
    pass_refresh_keyboard();
}

static void pass_spc_cb(lv_event_t *e)
{
    (void)e;
    size_t plen = strlen(wifiPassBuf);
    if (plen + 1 < sizeof(wifiPassBuf)) {
        audio_play_tap();
        wifiPassBuf[plen] = ' ';
        wifiPassBuf[plen + 1] = '\0';
    }
}

static void pass_clr_cb(lv_event_t *e)
{
    (void)e;
    wifiPassBuf[0] = '\0';
    ui_flash_button(passBtnClr, C565(C_AMBER), false); // 83: tap
}

static void pass_can_cb(lv_event_t *e)
{
    (void)e;
    ui_flash_button(passBtnCan, C565(C_BORDER), false); // 82: tap
    ui_goto_page(PAGE_WIFI_SCAN);
}

static void pass_con_cb(lv_event_t *e)
{
    (void)e;
    wifi_mgr_connect_custom(wifiSelectedSsid, wifiPassBuf);
    ui_flash_button(passBtnCon, C565(C_GREEN), false); // 84: tap
    ui_goto_page(PAGE_WIFI);
}

// Repinta las teclas segun shift/sym (29 teclas + fila 4 + MAY/SYM).
static void pass_refresh_keyboard(void)
{
    const char *const *rows = kbd_rows();
    const char *row4 = kbd_row4();
    for (int r = 0; r < 3; r++) {
        for (int i = 0; i < kbdRowKeys[r]; i++) {
            char lbl[2] = { rows[r][i], '\0' };
            lv_label_set_text(ui_button_label(passKeys[r][i]), lbl);
        }
    }
    for (int i = 0; i < 7; i++) {
        char lbl[2] = { row4[i], '\0' };
        lv_label_set_text(ui_button_label(passKeys[3][i]), lbl);
    }
    lv_label_set_text(ui_button_label(passBtnMay), kbdShift ? "MAY*" : "MAY");
    ui_button_set_accent(passBtnMay, kbdShift ? C565(C_CYAN) : C565(C_BORDER));
    lv_label_set_text(ui_button_label(passBtnSym), kbdSym ? "ABC" : "SYM");
    ui_button_set_accent(passBtnSym, kbdSym ? C565(C_AMBER) : C565(C_BORDER));
}

void ui_build_pass_page(void)
{
    lv_obj_t *scr = lv_obj_create(nullptr);
    ui_style_screen(scr);
    ui_screens[PAGE_WIFI_PASS] = scr;

    // Cabecera RED: (la refresca el timer con el ssid seleccionado)
    passHdr = lv_label_create(scr);
    lv_label_set_text(passHdr, "RED: ");
    lv_obj_set_style_text_color(passHdr, C565(C_CYAN), LV_PART_MAIN);
    lv_obj_set_style_text_font(passHdr, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_pos(passHdr, 16, 8);

    // Caja de contrasena (radio 10, borde cian) + display
    lv_obj_t *passBox = lv_obj_create(scr);
    lv_obj_set_size(passBox, 616, 52);
    lv_obj_set_pos(passBox, 16, 34);
    lv_obj_set_style_bg_color(passBox, C565(C_PANEL), LV_PART_MAIN);
    lv_obj_set_style_border_width(passBox, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(passBox, C565(C_CYAN), LV_PART_MAIN);
    lv_obj_set_style_radius(passBox, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_all(passBox, 0, LV_PART_MAIN);

    passDisp = lv_label_create(passBox);
    lv_label_set_text(passDisp, "_");
    lv_obj_set_style_text_color(passDisp, C565(C_WHITE), LV_PART_MAIN);
    lv_obj_set_style_text_font(passDisp, &lv_font_montserrat_20, LV_PART_MAIN);
    lv_obj_set_pos(passDisp, 10, 15); // (26,49) absolutos

    passBtnBs = ui_make_button(scr, "BORRAR", 644, 34, 140, 52,
                               C565(C_RED), pass_bs_cb, nullptr);

    // Teclas: filas 0-2 (10/10/9 teclas de 72/78 px, paso 77/84) + fila 4
    // (7 teclas de 70 px entre MAY y SYM). Escala 3 del font 5x7 ->
    // Montserrat 20.
    for (int r = 0; r < 3; r++) {
        int nKeys = kbdRowKeys[r];
        int kw = (nKeys == 10) ? 72 : 78;
        int step = (nKeys == 10) ? 77 : 84;
        int x0 = (nKeys == 10) ? 16 : 22;
        int ky = 98 + r * 72;
        for (int i = 0; i < nKeys; i++) {
            int kx = x0 + i * step;
            passKeys[r][i] = ui_make_button(scr, "a", kx, ky, kw, 64,
                                            C565(C_BORDER), pass_key_cb,
                                            (void *)(intptr_t)(r * 16 + i));
            lv_obj_set_style_text_font(ui_button_label(passKeys[r][i]),
                                       &lv_font_montserrat_20, LV_PART_MAIN);
        }
    }

    int r4y = 314;
    passBtnMay = ui_make_button(scr, "MAY", 16, r4y, 110, 64,
                                C565(C_BORDER), pass_may_cb, nullptr);
    for (int i = 0; i < 7; i++) {
        int kx = 136 + i * 76;
        passKeys[3][i] = ui_make_button(scr, "a", kx, r4y, 70, 64,
                                        C565(C_BORDER), pass_key_cb,
                                        (void *)(intptr_t)(3 * 16 + i));
        lv_obj_set_style_text_font(ui_button_label(passKeys[3][i]),
                                   &lv_font_montserrat_20, LV_PART_MAIN);
    }
    passBtnSym = ui_make_button(scr, "SYM", 672, r4y, 112, 64,
                                C565(C_BORDER), pass_sym_cb, nullptr);

    // Fila de acciones (y=392)
    passBtnCan = ui_make_button(scr, "CANCELAR", 16, 392, 180, 72,
                                C565(C_BORDER), pass_can_cb, nullptr);
    passBtnSpc = ui_make_button(scr, "ESPACIO", 208, 392, 220, 72,
                                C565(C_BORDER), pass_spc_cb, nullptr);
    passBtnClr = ui_make_button(scr, "LIMPIAR", 440, 392, 128, 72,
                                C565(C_AMBER), pass_clr_cb, nullptr);
    passBtnCon = ui_make_button(scr, "CONECTAR", 580, 392, 204, 72,
                                C565(C_GREEN), pass_con_cb, nullptr);

    pass_refresh_keyboard(); // labels iniciales (shift/sym en false)
}

void ui_update_pass_page(void)
{
    if (ui_current_page != PAGE_WIFI_PASS) return;

    // Cabecera con la red seleccionada
    char hdr[48];
    snprintf(hdr, sizeof(hdr), "RED: %.30s", wifiSelectedSsid);
    ui_label_set_if_changed(passHdr, hdr);

    // Display de contrasena: escala 3 (< 24 chars -> Montserrat 20, y 49)
    // o 2 (-> 16, y 53) con cola visible si excede 46 chars (fiel a
    // hud.cpp). Gate por longitud.
    static int lastPlen = -1;
    size_t plen = strlen(wifiPassBuf);
    if ((int)plen != lastPlen) {
        lastPlen = (int)plen;
        char disp[68];
        snprintf(disp, sizeof(disp), "%s_", wifiPassBuf);
        const char *showStr = disp;
        if (plen >= 24) {
            lv_obj_set_style_text_font(passDisp, &lv_font_montserrat_16, LV_PART_MAIN);
            lv_obj_set_pos(passDisp, 10, 19); // (26,53) absolutos
            if (plen > 46) showStr = disp + (plen - 46);
        } else {
            lv_obj_set_style_text_font(passDisp, &lv_font_montserrat_20, LV_PART_MAIN);
            lv_obj_set_pos(passDisp, 10, 15); // (26,49)
        }
        lv_label_set_text(passDisp, showStr);
    }

    // Teclado: repaint si shift/sym cambiaron desde el ultimo repintado
    // (p.ej. la pagina SCAN los resetea al elegir red; MAY/SYM ya
    // repintan en su callback, esto es la red de seguridad).
    static bool lastShift = false, lastSym = false;
    if (kbdShift != lastShift || kbdSym != lastSym) {
        lastShift = kbdShift;
        lastSym = kbdSym;
        pass_refresh_keyboard();
    }
}