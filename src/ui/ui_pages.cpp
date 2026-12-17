// Paginas LVGL del tracker (port de las paginas de hud.cpp).
//
// Sub-commits de feat/ui-lvgl:
//   C2: MENU + SETTINGS (CFG)   <- este fichero
//   C3: DIAG + WIFI
//   C4: WIFI SCAN + WIFI PASS (teclado QWERTY)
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

extern "C" {
#include "platform.h"
#include "tracker/defines.h"
#include "config/runtime_config.h"

// Puente con el nucleo tracker (hud_bridge.c): mismo bloque extern "C" que
// usaba hud.cpp. Sobreviven a la eliminacion de hud.cpp (sub-commit C5).
uint16_t hud_get_protocol(void);
void hud_set_protocol(uint16_t proto);
void hud_start_cal_mag(void);
void hud_start_cal_pan(void);
bool hud_is_calibrating_mag(void);
bool hud_is_calibrating_pan(void);
int16_t hud_get_offset(void);
void hud_save_config(void);
void hud_offset_step(int16_t delta);
int16_t hud_get_effective_offset(void);
uint32_t hud_get_tlm_baud(void);
uint32_t hud_cycle_tlm_baud(void);
bool hud_feature_enabled(uint32_t mask);
void hud_feature_toggle(uint32_t mask);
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
// Geometria: OFF- {16,56,92,76}, panel offset {116,56,176,76}, OFF+
// {300,56,92,76}, BAUD {16,144,376,64}, toggles {16,220,182,64} /
// {210,220,182,64} / {16,296,182,64} / {210,296,182,64}, AP {408,56,182,68},
// TX {602,56,182,68}, FLIP {408,136,376,60}, caja wifi/udp {408,210,376,150},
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

// Crea un panel (fill_rect + draw_rect de hud.cpp: fondo PANEL, borde 2 px).
static lv_obj_t *cfg_make_panel(lv_obj_t *parent, int x, int y, int w, int h)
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
    lv_obj_t *offPanel = cfg_make_panel(scr, 116, 56, 176, 76);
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
    cfgBtnAp = ui_make_button(scr, "AP: OFF", 408, 56, 182, 68,
                              C565(C_BORDER), cfg_ap_cb, nullptr);
    cfgBtnTx = ui_make_button(scr, "TX 0.0dBm", 602, 56, 182, 68,
                              C565(C_AMBER), cfg_tx_cb, nullptr);
    cfgBtnFlip = ui_make_button(scr, "ROTAR PANTALLA 180", 408, 136, 376, 60,
                                C565(C_CYAN), cfg_flip_cb, nullptr);

    // Caja de estado wifi/udp ( texts en (420,228/266/304) -> relativos 12,18/56/94)
    lv_obj_t *statusBox = cfg_make_panel(scr, 408, 210, 376, 150);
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
// Stubs de las paginas pendientes (C3/C4).
// ---------------------------------------------------------------------------

void ui_build_diag_page(void) { /* pendiente C3 */ }
void ui_update_diag_page(void) { /* pendiente C3 */ }

void ui_build_wifi_page(void) { /* pendiente C3 */ }
void ui_update_wifi_page(void) { /* pendiente C3 */ }

void ui_build_scan_page(void) { /* pendiente C4 */ }
void ui_update_scan_page(void) { /* pendiente C4 */ }

void ui_build_pass_page(void) { /* pendiente C4 */ }
void ui_update_pass_page(void) { /* pendiente C4 */ }