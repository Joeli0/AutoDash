/*
  AUTO DASH - LVGL GUI for Waveshare ESP32-S3-Touch-LCD-4.3B / 5 / 5B
  Pages: Engine, Climate, Switches, Settings. Sizes scale to the screen
  (800x480 or 1024x600).

  THREADING: Waveshare's LVGL port runs LVGL in its own task. Every call
  from loop() into LVGL must hold the port lock. These macros default to
  Waveshare's lvgl_port_lock()/unlock(). If your setup calls
  lv_timer_handler() from loop() instead, define both as empty before
  including this file.

  lv_conf.h: enable LV_FONT_MONTSERRAT_16, _20, _28 and _48.
*/
#pragma once
#include <lvgl.h>
#include "dash_cfg.h"
#include "dash_model.h"
#include "ota.h"

#ifndef DASH_LOCK
  #define DASH_LOCK()   lvgl_port_lock(-1)
  #define DASH_UNLOCK() lvgl_port_unlock()
#endif

#if LVGL_VERSION_MAJOR >= 9
  #define UI_BTN(p)          lv_button_create(p)
  #define UI_CLEAR(o, f)     lv_obj_remove_flag(o, f)
  #define UI_SCREEN()        lv_screen_active()
  #define UI_HRES()          lv_display_get_horizontal_resolution(NULL)
  #define UI_VRES()          lv_display_get_vertical_resolution(NULL)
  #define UI_DEL_ASYNC(o)    lv_obj_delete_async(o)
  #define UI_LIST_BTN(l,i,t) lv_list_add_button(l, i, t)
#else
  #define UI_BTN(p)          lv_btn_create(p)
  #define UI_CLEAR(o, f)     lv_obj_clear_flag(o, f)
  #define UI_SCREEN()        lv_scr_act()
  #define UI_HRES()          lv_disp_get_hor_res(NULL)
  #define UI_VRES()          lv_disp_get_ver_res(NULL)
  #define UI_DEL_ASYNC(o)    lv_obj_del_async(o)
  #define UI_LIST_BTN(l,i,t) lv_list_add_btn(l, i, t)
#endif

#define F_XL (&lv_font_montserrat_48)
#define F_L  (&lv_font_montserrat_28)
#define F_M  (&lv_font_montserrat_20)
#define F_S  (&lv_font_montserrat_16)

// ===================== UI STATE =====================
enum Page { PG_ENGINE, PG_CLIMATE, PG_SWITCHES, PG_SETTINGS };

struct UiGauge { lv_obj_t* arc; lv_obj_t* val; float mn, mx; int dec; uint32_t last; char text[12]; };

static struct {
  int W, H, top;
  DashControls* ctl;
  Page page;
  lv_obj_t* panel[4];
  lv_obj_t* tab[3];
  lv_obj_t* gear;
  lv_obj_t* cabLbl;
  lv_obj_t* badge; lv_obj_t* badgeLbl;
  lv_obj_t* allOff;
  // engine
  UiGauge g[4];
  lv_obj_t* ind[6]; lv_obj_t* indLbl[6]; int8_t indLast[6];
  lv_obj_t* banner; lv_obj_t* bannerLbl;
  // climate
  lv_obj_t* cabBig; lv_obj_t* rhLbl; lv_obj_t* setLbl; lv_obj_t* fanBig; lv_obj_t* fanNote;
  lv_obj_t* fanBtnLbl;
  lv_obj_t* seg[10]; lv_obj_t* modeBtn[4];
  // switches
  lv_obj_t* tile[8]; lv_obj_t* tileDot[8]; lv_obj_t* tileState[8]; int8_t tileLast[8];
  lv_obj_t* tileName[8]; lv_obj_t* tileKind[8];
  // settings
  lv_obj_t* status; lv_obj_t* bar; lv_obj_t* updBtn; bool updInstall; lv_obj_t* ssid; lv_obj_t* pass;
  lv_obj_t* repoLbl; lv_obj_t* webBtn; lv_obj_t* webInfo; bool webOn;
  lv_obj_t* wifiNote; lv_obj_t* kb;
} ui;

enum OtaReq { OTA_NONE, OTA_CHECK, OTA_INSTALL, NET_SCAN, WEB_START, WEB_STOP };
static volatile OtaReq ui_otaReq = OTA_NONE;
static bool ui_running = false;          // copy of state.running for event callbacks
bool dash_simulation = false;            // set by dash_io_sim.h: demo data, engine check off
void (*dash_onUpdateStart)() = nullptr;  // set by the sketch: switch every output OFF
void (*dash_onDisplayResync)() = nullptr; // set by the sketch: re-sync the RGB panel image
bool (*dash_webStart)(String& info) = nullptr; // set by the sketch (dash_web.h)
void (*dash_webStop)() = nullptr;
void (*dash_busOpen)() = nullptr;        // set by the sketch (dash_bus.h)
// climate knob link (dash_link.h) - set by the sketch
bool (*dash_knobConnected)() = nullptr;
bool (*dash_knobPairing)() = nullptr;
int  (*dash_knobPairSecs)() = nullptr;
void (*dash_knobPair)() = nullptr;
void (*dash_knobForget)() = nullptr;
const char* (*dash_knobVersion)() = nullptr;
void (*dash_knobUpdate)(bool force) = nullptr;
bool (*dash_knobUpdating)() = nullptr;
const char* (*dash_knobUpdateMsg)(int& pct) = nullptr;
bool (*dash_blowerPaired)() = nullptr;
bool (*dash_blowerConnected)() = nullptr;
const char* (*dash_blowerVersion)() = nullptr;
int  (*dash_blowerOutput)() = nullptr;
void (*dash_blowerForget)() = nullptr;
void (*dash_pairStop)() = nullptr;

// ===================== HELPERS =====================
static int S(int v) { return v * ui.H / 480; }          // scale from the 480-px-tall design
static lv_color_t C(uint32_t hex) { return lv_color_hex(hex); }

static lv_obj_t* box(lv_obj_t* parent) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  UI_CLEAR(o, LV_OBJ_FLAG_SCROLLABLE);
  UI_CLEAR(o, LV_OBJ_FLAG_CLICKABLE);     // let taps reach the button underneath
  return o;
}

// Only touch LVGL when something changed (every style/text set forces a redraw)
static void setText(lv_obj_t* l, const char* t) {
  if (strcmp(lv_label_get_text(l), t) != 0) lv_label_set_text(l, t);
}

static lv_obj_t* row(lv_obj_t* parent, int gap) {
  lv_obj_t* o = box(parent);
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(o, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(o, gap, 0);
  return o;
}

static lv_obj_t* col(lv_obj_t* parent, int gap) {
  lv_obj_t* o = box(parent);
  lv_obj_set_flex_flow(o, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(o, gap, 0);
  return o;
}

static lv_obj_t* label(lv_obj_t* parent, const char* txt, const lv_font_t* f, uint32_t color) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, C(color), 0);
  lv_label_set_text(l, txt);
  return l;
}

static lv_obj_t* card(lv_obj_t* parent) {
  lv_obj_t* o = col(parent, S(10));
  lv_obj_set_style_bg_color(o, C(C_CARD), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(o, C(C_BORDER), 0);
  lv_obj_set_style_border_width(o, 1, 0);
  lv_obj_set_style_radius(o, S(16), 0);
  lv_obj_set_style_pad_all(o, S(18), 0);
  return o;
}

static void styleBtn(lv_obj_t* b, uint32_t bg, uint32_t fg, bool border) {
  lv_obj_set_style_bg_color(b, C(bg), 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(b, border ? 1 : 0, 0);
  lv_obj_set_style_border_color(b, C(C_BTNBORDER), 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_t* l = lv_obj_get_child(b, 0);
  if (l) lv_obj_set_style_text_color(l, C(fg), 0);
}

static lv_obj_t* button(lv_obj_t* parent, const char* txt, const lv_font_t* f, int w, int h,
                        lv_event_cb_t cb, void* user) {
  lv_obj_t* b = UI_BTN(parent);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_radius(b, S(12), 0);
  lv_obj_t* l = label(b, txt, f, C_TEXT);
  lv_obj_center(l);
  styleBtn(b, C_BTN, C_TEXT, true);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
  return b;
}

static uint32_t lvlColor(Lvl l) {
  switch (l) {
    case L_OFF:   return C_GREY;
    case L_COLD:  return C_BLUE;
    case L_OK:    return C_GREEN;
    case L_WARN:  return C_AMBER;
    default:      return C_RED;
  }
}

// ===================== KEYBOARD =====================
static void kbShow(lv_obj_t* ta) {
  lv_keyboard_set_textarea(ui.kb, ta);
  UI_CLEAR(ui.kb, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_translate_y(ui.panel[PG_SETTINGS], -S(150), 0);   // keep the field above the keys
}
static void kbHide() {
  lv_obj_add_flag(ui.kb, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_style_translate_y(ui.panel[PG_SETTINGS], 0, 0);
}

// ===================== NAVIGATION =====================
static void showPage(Page p) {
  ui.page = p;
  for (int i = 0; i < 4; i++) {
    if (i == p) UI_CLEAR(ui.panel[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(ui.panel[i], LV_OBJ_FLAG_HIDDEN);
  }
  for (int i = 0; i < 3; i++)
    styleBtn(ui.tab[i], i == p ? C_AMBER : C_CARD, i == p ? 0x111111 : 0xC9CFD6, false);
  styleBtn(ui.gear, p == PG_SETTINGS ? C_AMBER : C_CARD, p == PG_SETTINGS ? 0x111111 : 0xC9CFD6, false);
  if (p == PG_ENGINE) UI_CLEAR(ui.cabLbl, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(ui.cabLbl, LV_OBJ_FLAG_HIDDEN);
  if (p == PG_SWITCHES) UI_CLEAR(ui.allOff, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(ui.allOff, LV_OBJ_FLAG_HIDDEN);
  kbHide();
}
static void onTab(lv_event_t* e) { showPage((Page)(intptr_t)lv_event_get_user_data(e)); }

// ===================== TOP BAR =====================
static void onAllOff(lv_event_t* e) { for (int i = 0; i < 8; i++) ui.ctl->sw[i] = false; }

static void buildTopBar(lv_obj_t* scr) {
  lv_obj_t* bar = row(scr, S(8));
  lv_obj_set_size(bar, ui.W, ui.top);
  lv_obj_set_style_pad_hor(bar, S(16), 0);
  lv_obj_set_style_border_side(bar, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_width(bar, 1, 0);
  lv_obj_set_style_border_color(bar, C(0x1F242B), 0);

  const char* names[3] = { "Engine", "Climate", "Switches" };
  for (int i = 0; i < 3; i++)
    ui.tab[i] = button(bar, names[i], F_M, S(132), S(44), onTab, (void*)(intptr_t)i);

  lv_obj_t* spacer = box(bar);
  lv_obj_set_flex_grow(spacer, 1);
  lv_obj_set_height(spacer, 1);

  ui.cabLbl = label(bar, "Cab --", F_S, C_MUTED);

  ui.badge = box(bar);
  lv_obj_set_size(ui.badge, LV_SIZE_CONTENT, S(34));
  lv_obj_set_style_pad_hor(ui.badge, S(12), 0);
  lv_obj_set_style_radius(ui.badge, S(8), 0);
  lv_obj_set_style_bg_opa(ui.badge, LV_OPA_COVER, 0);
  ui.badgeLbl = label(ui.badge, "", F_S, C_AMBER);
  lv_obj_center(ui.badgeLbl);
  lv_obj_add_flag(ui.badge, LV_OBJ_FLAG_HIDDEN);

  ui.allOff = button(bar, "All off", F_S, S(96), S(44), onAllOff, NULL);

  ui.gear = button(bar, LV_SYMBOL_SETTINGS, F_M, S(52), S(44), onTab, (void*)(intptr_t)PG_SETTINGS);
}

// ===================== ENGINE PAGE =====================
static UiGauge makeGauge(lv_obj_t* parent, int size, const char* name, const char* units,
                         float mn, float mx, int dec) {
  UiGauge g = {};
  g.mn = mn; g.mx = mx; g.dec = dec; g.last = 0xFFFFFFFF;
  lv_obj_t* c = col(parent, 0);
  lv_obj_set_size(c, size, LV_SIZE_CONTENT);
  lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  g.arc = lv_arc_create(c);
  lv_obj_set_size(g.arc, size, size);
  lv_arc_set_rotation(g.arc, 135);
  lv_arc_set_bg_angles(g.arc, 0, 270);
  lv_arc_set_range(g.arc, 0, 1000);
  lv_arc_set_value(g.arc, 0);
  lv_obj_remove_style(g.arc, NULL, LV_PART_KNOB);
  UI_CLEAR(g.arc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(g.arc, size / 11, LV_PART_MAIN);
  lv_obj_set_style_arc_width(g.arc, size / 11, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(g.arc, false, LV_PART_MAIN);
  lv_obj_set_style_arc_rounded(g.arc, false, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(g.arc, C(C_TRACK), LV_PART_MAIN);

  g.val = label(g.arc, "---", F_XL, C_TEXT);
  lv_obj_align(g.val, LV_ALIGN_CENTER, 0, -S(8));
  lv_obj_t* u = label(g.arc, units, F_S, C_MUTED);
  lv_obj_align(u, LV_ALIGN_CENTER, 0, S(30));

  lv_obj_t* n = label(c, name, F_M, C_TEXT);
  lv_obj_set_style_text_letter_space(n, 1, 0);
  lv_obj_set_style_pad_top(n, 0, 0);
  lv_obj_set_style_translate_y(n, -S(16), 0);   // tuck the name into the arc's open bottom
  return g;
}

static void buildEngine(lv_obj_t* p) {
  lv_obj_set_flex_flow(p, LV_FLEX_FLOW_COLUMN);

  int contentH = ui.H - ui.top;
  int gsize = min((ui.W - S(24)) / 4 - S(16), contentH - S(52) - S(60) - S(60));
  lv_obj_t* gr = row(p, 0);
  lv_obj_set_width(gr, ui.W);
  lv_obj_set_flex_grow(gr, 1);
  lv_obj_set_flex_align(gr, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  ui.g[0] = makeGauge(gr, gsize, "OIL",     "PSI",   cfg.oilMin, cfg.oilMax, 0);
  ui.g[1] = makeGauge(gr, gsize, "COOLANT", "DEG F", cfg.coolMin, cfg.coolMax, 0);
  ui.g[2] = makeGauge(gr, gsize, "BATTERY", "VOLTS", cfg.voltMin, cfg.voltMax, 1);
  ui.g[3] = makeGauge(gr, gsize, "FUEL",    "%",     FUEL_MIN, FUEL_MAX, 0);

  lv_obj_t* ir = row(p, S(8));
  lv_obj_set_size(ir, ui.W, S(64));
  lv_obj_set_style_pad_hor(ir, S(16), 0);
  for (int i = 0; i < 6; i++) {
    ui.ind[i] = box(ir);
    lv_obj_set_height(ui.ind[i], S(44));
    lv_obj_set_flex_grow(ui.ind[i], 1);
    lv_obj_set_style_radius(ui.ind[i], S(10), 0);
    lv_obj_set_style_bg_opa(ui.ind[i], LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(ui.ind[i], C(C_CARD), 0);
    ui.indLbl[i] = label(ui.ind[i], "", F_S, C_DIM);
    lv_obj_center(ui.indLbl[i]);
    ui.indLast[i] = -1;     // force first draw
  }

  ui.banner = box(p);
  lv_obj_set_size(ui.banner, ui.W, S(60));
  lv_obj_set_style_bg_opa(ui.banner, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(ui.banner, C(C_BG), 0);
  ui.bannerLbl = label(ui.banner, "", F_L, C_GREY);
  lv_obj_set_style_text_letter_space(ui.bannerLbl, 2, 0);
  lv_obj_center(ui.bannerLbl);
}

// ===================== CLIMATE PAGE =====================
static void onSet(lv_event_t* e) {
  int d = (int)(intptr_t)lv_event_get_user_data(e);
  ui.ctl->setF = constrain(ui.ctl->setF + d, SETPOINT_MIN, SETPOINT_MAX);
}
static unsigned long ui_strengthSaveAt = 0;          // save the Auto strength a few seconds after the last tap
static void onFan(lv_event_t* e) {
  int d = (int)(intptr_t)lv_event_get_user_data(e);
  if (ui.ctl->mode == MODE_AUTO) {                     // in Auto the buttons set how hard Auto pushes
    cfg.autoStrength = constrain((int)cfg.autoStrength + (d > 0 ? 1 : -1), 1, 10);
    ui_strengthSaveAt = millis() + 4000;
    return;
  }
  int base = ui.ctl->mode == MODE_MANUAL ? ui.ctl->fanManual : ui.ctl->fanOut;
  ui.ctl->fanManual = constrain(base + d, cfg.fanMinPct, 100);
  ui.ctl->mode = MODE_MANUAL;
}
static void onMode(lv_event_t* e) { ui.ctl->mode = (uint8_t)(intptr_t)lv_event_get_user_data(e); }

// ---- wireless devices popup (climate knob + blower node)
static struct { lv_obj_t* btn; lv_obj_t* btnK; lv_obj_t* btnB; lv_obj_t* pop; lv_obj_t* status;
                lv_obj_t* kLbl; lv_obj_t* kForget; lv_obj_t* bLbl; lv_obj_t* bForget;
                lv_obj_t* pairBtn; lv_obj_t* pairLbl;
                lv_obj_t* updBtn; lv_obj_t* updLbl; lv_obj_t* bar; } kn;
static void knobClose(lv_event_t* e) { if (kn.pop) { lv_obj_del(kn.pop); kn.pop = nullptr; } }
static void knobPair(lv_event_t* e) {
  bool pairing = dash_knobPairing && dash_knobPairing();
  if (pairing) { if (dash_pairStop) dash_pairStop(); }
  else if (dash_knobPair) dash_knobPair();
}
static void knobForget(lv_event_t* e) { if (dash_knobForget) dash_knobForget(); }
static void blowerForget(lv_event_t* e) { if (dash_blowerForget) dash_blowerForget(); }
static void knobUpdate(lv_event_t* e) {
  if (ui_running && !dash_simulation) { setText(kn.updLbl, "Stop the engine to update the knob."); return; }
  if (dash_knobUpdate) dash_knobUpdate(false);
}
static lv_obj_t* devRow(lv_obj_t* parent, lv_obj_t** lbl, lv_obj_t** forget, lv_event_cb_t cb) {
  lv_obj_t* r = row(parent, S(12));
  lv_obj_set_size(r, lv_pct(100), S(60));
  *lbl = label(r, "", F_M, C_MUTED);
  lv_obj_set_flex_grow(*lbl, 1);
  lv_label_set_long_mode(*lbl, LV_LABEL_LONG_WRAP);
  *forget = button(r, "Forget", F_M, S(130), S(56), cb, NULL);
  lv_obj_set_style_opa(*forget, LV_OPA_40, LV_STATE_DISABLED);
  return r;
}
static void onKnobBtn(lv_event_t* e) {
  if (kn.pop) return;
  kn.pop = lv_obj_create(lv_layer_top());
  lv_obj_set_size(kn.pop, ui.W, ui.H);
  lv_obj_set_style_bg_color(kn.pop, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(kn.pop, LV_OPA_70, 0);
  lv_obj_set_style_border_width(kn.pop, 0, 0);
  lv_obj_set_style_radius(kn.pop, 0, 0);
  lv_obj_t* c = card(kn.pop);
  lv_obj_set_size(c, S(620), LV_SIZE_CONTENT);
  lv_obj_center(c);
  lv_obj_set_style_pad_row(c, S(10), 0);
  label(c, "Wireless devices", F_L, C_TEXT);
  devRow(c, &kn.kLbl, &kn.kForget, knobForget);
  devRow(c, &kn.bLbl, &kn.bForget, blowerForget);
  kn.status = label(c, "", F_S, C_MUTED);
  lv_obj_set_width(kn.status, lv_pct(100));
  lv_label_set_long_mode(kn.status, LV_LABEL_LONG_WRAP);
  lv_obj_t* r = row(c, S(12));
  lv_obj_set_size(r, lv_pct(100), S(60));
  kn.pairBtn = button(r, "Pair a device", F_M, 10, S(60), knobPair, NULL); lv_obj_set_flex_grow(kn.pairBtn, 1);
  kn.pairLbl = lv_obj_get_child(kn.pairBtn, 0);
  lv_obj_set_style_opa(kn.pairBtn, LV_OPA_40, LV_STATE_DISABLED);
  lv_obj_t* cl = button(r, "Close", F_M, 10, S(60), knobClose, NULL);     lv_obj_set_flex_grow(cl, 1);
  // knob firmware update
  lv_obj_t* u = row(c, S(12));
  lv_obj_set_size(u, lv_pct(100), S(60));
  kn.updBtn = button(u, LV_SYMBOL_DOWNLOAD " Update knob", F_M, S(240), S(60), knobUpdate, NULL);
  lv_obj_set_style_opa(kn.updBtn, LV_OPA_40, LV_STATE_DISABLED);
  kn.updLbl = label(u, "", F_S, C_MUTED);
  lv_obj_set_flex_grow(kn.updLbl, 1);
  lv_label_set_long_mode(kn.updLbl, LV_LABEL_LONG_WRAP);
  kn.bar = lv_bar_create(c);
  lv_obj_set_size(kn.bar, lv_pct(100), S(12));
  lv_obj_set_style_bg_color(kn.bar, C(C_TRACK), 0);
  lv_obj_set_style_bg_opa(kn.bar, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(kn.bar, C(C_BLUE), LV_PART_INDICATOR);
  lv_obj_add_flag(kn.bar, LV_OBJ_FLAG_HIDDEN);
}
static void setDis(lv_obj_t* o, bool dis) { if (dis) lv_obj_add_state(o, LV_STATE_DISABLED); else lv_obj_clear_state(o, LV_STATE_DISABLED); }
// green = connected, amber = paired but not heard from, grey = not paired
static uint32_t devColor(bool paired, bool linked) { return linked ? C_GREEN : paired ? C_AMBER : C_MUTED; }

// keep the climate-page button + popup current (called from dash_ui_update)
static void knobRefresh() {
  bool kLinked = dash_knobConnected && dash_knobConnected();
  bool kPaired = cfg.knobPaired;
  bool bLinked = dash_blowerConnected && dash_blowerConnected();
  bool bPaired = dash_blowerPaired && dash_blowerPaired();
  bool pairing = dash_knobPairing && dash_knobPairing();
  static int lastK = -1, lastB = -1;
  int kc = devColor(kPaired, kLinked), bc = devColor(bPaired, bLinked);
  if (kn.btnK && kc != lastK) { lastK = kc; lv_obj_set_style_text_color(kn.btnK, C(kc), 0); }
  if (kn.btnB && bc != lastB) { lastB = bc; lv_obj_set_style_text_color(kn.btnB, C(bc), 0); }
  if (!kn.pop) return;

  char t[160];
  const char* kv = dash_knobVersion ? dash_knobVersion() : "";
  if (kLinked) snprintf(t, sizeof(t), LV_SYMBOL_OK " Climate knob: connected%s%s", kv[0] ? "  v" : "", kv);
  else if (kPaired) snprintf(t, sizeof(t), "Climate knob: paired, not connected (off or out of range)");
  else snprintf(t, sizeof(t), "Climate knob: not paired");
  setText(kn.kLbl, t);
  lv_obj_set_style_text_color(kn.kLbl, C(kc), 0);

  const char* bv = dash_blowerVersion ? dash_blowerVersion() : "";
  if (bLinked) snprintf(t, sizeof(t), LV_SYMBOL_OK " Blower node: connected, running %d%%%s%s",
                        dash_blowerOutput ? dash_blowerOutput() : 0, bv[0] ? "  v" : "", bv);
  else if (bPaired) snprintf(t, sizeof(t), "Blower node: paired, not connected (no power?)");
  else snprintf(t, sizeof(t), "Blower node: not paired");
  setText(kn.bLbl, t);
  lv_obj_set_style_text_color(kn.bLbl, C(bc), 0);

  if (pairing) snprintf(t, sizeof(t), "Pairing for %d s... Power up the knob and/or blower node now. Each pairs by itself.", dash_knobPairSecs ? dash_knobPairSecs() : 0);
  else snprintf(t, sizeof(t), "The dash screen always controls the climate too, with or without these devices.");
  setText(kn.status, t);
  lv_obj_set_style_text_color(kn.status, C(pairing ? C_BLUE : C_MUTED), 0);
  setText(kn.pairLbl, pairing ? "Stop pairing" : "Pair a device");

  bool updating = dash_knobUpdating && dash_knobUpdating();
  setDis(kn.kForget, pairing || !kPaired || updating);
  setDis(kn.bForget, pairing || !bPaired);
  setDis(kn.pairBtn, updating);

  // knob firmware update row
  int pct = 0;
  const char* um = dash_knobUpdateMsg ? dash_knobUpdateMsg(pct) : "";
  char u[128];
  if (um && um[0]) snprintf(u, sizeof(u), "%s", um);
  else if (kLinked && kv[0]) snprintf(u, sizeof(u), "Checks GitHub for newer knob firmware.");
  else if (kLinked) snprintf(u, sizeof(u), "Knob firmware older than 0.2 (update it once over USB)");
  else snprintf(u, sizeof(u), "Turn the knob on to update it.");
  setText(kn.updLbl, u);
  bool failed = um && strstr(um, "failed");
  lv_obj_set_style_text_color(kn.updLbl, C(failed ? C_RED : updating ? C_BLUE : C_MUTED), 0);
  setDis(kn.updBtn, updating || !kLinked || !kv[0]);
  if (updating) { lv_obj_clear_flag(kn.bar, LV_OBJ_FLAG_HIDDEN); lv_bar_set_value(kn.bar, pct, LV_ANIM_OFF); }
  else lv_obj_add_flag(kn.bar, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t* captionRow(lv_obj_t* parent, const char* txt) {
  lv_obj_t* l = label(parent, txt, F_S, C_MUTED);
  lv_obj_set_style_text_letter_space(l, 1, 0);
  return l;
}

static void buildClimate(lv_obj_t* p) {
  lv_obj_set_flex_flow(p, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_all(p, S(16), 0);
  lv_obj_set_style_pad_row(p, S(14), 0);

  lv_obj_t* cards = row(p, S(16));
  lv_obj_set_width(cards, lv_pct(100));
  lv_obj_set_flex_grow(cards, 1);
  lv_obj_set_flex_align(cards, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  // --- cab temperature + setpoint
  lv_obj_t* l = card(cards);
  lv_obj_set_flex_grow(l, 1);
  lv_obj_set_height(l, lv_pct(100));
  captionRow(l, "CAB TEMPERATURE");
  lv_obj_t* tr = row(l, S(16));
  lv_obj_set_width(tr, lv_pct(100));
  lv_obj_set_height(tr, LV_SIZE_CONTENT);
  lv_obj_set_flex_align(tr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  ui.cabBig = label(tr, "--°", F_XL, C_TEXT);
  ui.rhLbl = label(tr, "", F_S, C_MUTED);
  lv_obj_t* sp1 = box(l); lv_obj_set_flex_grow(sp1, 1);
  captionRow(l, "SET TO");
  lv_obj_t* sr = row(l, 0);
  lv_obj_set_size(sr, lv_pct(100), S(64));
  lv_obj_set_flex_align(sr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  button(sr, LV_SYMBOL_MINUS, F_L, S(72), S(64), onSet, (void*)(intptr_t)-1);
  ui.setLbl = label(sr, "70°F", F_XL, C_AMBER);
  button(sr, LV_SYMBOL_PLUS, F_L, S(72), S(64), onSet, (void*)(intptr_t)1);

  // --- blower
  lv_obj_t* r = card(cards);
  lv_obj_set_flex_grow(r, 1);
  lv_obj_set_height(r, lv_pct(100));
  lv_obj_t* hr = row(r, 0);
  lv_obj_set_width(hr, lv_pct(100));
  lv_obj_set_height(hr, LV_SIZE_CONTENT);
  lv_obj_set_flex_align(hr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  captionRow(hr, "BLOWER");
  ui.fanNote = label(hr, "", F_S, C_MUTED);
  ui.fanBig = label(r, "--%", F_XL, C_TEXT);
  lv_obj_t* segs = row(r, S(5));
  lv_obj_set_size(segs, lv_pct(100), S(22));
  for (int i = 0; i < 10; i++) {
    ui.seg[i] = box(segs);
    lv_obj_set_height(ui.seg[i], S(22));
    lv_obj_set_flex_grow(ui.seg[i], 1);
    lv_obj_set_style_radius(ui.seg[i], S(4), 0);
    lv_obj_set_style_bg_opa(ui.seg[i], LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(ui.seg[i], C(C_TRACK), 0);
  }
  lv_obj_t* sp2 = box(r); lv_obj_set_flex_grow(sp2, 1);
  lv_obj_t* fr = row(r, 0);
  lv_obj_set_size(fr, lv_pct(100), S(64));
  lv_obj_set_flex_align(fr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  button(fr, LV_SYMBOL_MINUS, F_L, S(72), S(64), onFan, (void*)(intptr_t)-10);
  ui.fanBtnLbl = label(fr, "Speed", F_S, C_MUTED);
  button(fr, LV_SYMBOL_PLUS, F_L, S(72), S(64), onFan, (void*)(intptr_t)10);

  // --- modes
  lv_obj_t* mr = row(p, S(10));
  lv_obj_set_size(mr, lv_pct(100), S(64));
  const char* names[4] = { "Off", "Manual", "Auto", "Defrost" };
  for (int i = 0; i < 4; i++) {
    ui.modeBtn[i] = button(mr, names[i], F_M, 10, S(64), onMode, (void*)(intptr_t)i);
    lv_obj_set_flex_grow(ui.modeBtn[i], 1);
  }
  kn.btn = button(mr, "Knob", F_S, S(130), S(64), onKnobBtn, NULL);    // tap: wireless devices
  kn.btnK = lv_obj_get_child(kn.btn, 0);
  lv_obj_set_flex_flow(kn.btn, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(kn.btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(kn.btn, S(2), 0);
  lv_label_set_text(kn.btnK, LV_SYMBOL_WIFI " Knob");
  kn.btnB = label(kn.btn, LV_SYMBOL_WIFI " Blower", F_S, C_MUTED);
}

// ===================== SWITCHES PAGE =====================
static void onTile(lv_event_t* e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  lv_event_code_t code = lv_event_get_code(e);
  if (cfg.sw[i].momentary) {
    if (code == LV_EVENT_PRESSED) ui.ctl->sw[i] = true;
    else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) ui.ctl->sw[i] = false;
  } else if (code == LV_EVENT_CLICKED) {
    ui.ctl->sw[i] = !ui.ctl->sw[i];
  }
}

static void buildSwitches(lv_obj_t* p) {
  int pad = S(16), gap = S(12);
  lv_obj_set_flex_flow(p, LV_FLEX_FLOW_ROW_WRAP);
  lv_obj_set_style_pad_all(p, pad, 0);
  lv_obj_set_style_pad_column(p, gap, 0);
  lv_obj_set_style_pad_row(p, gap, 0);
  int tw = (ui.W - 2 * pad - 3 * gap) / 4;
  int th = (ui.H - ui.top - 2 * pad - gap) / 2;

  for (int i = 0; i < 8; i++) {
    lv_obj_t* t = UI_BTN(p);
    ui.tile[i] = t;
    lv_obj_set_size(t, tw, th);
    lv_obj_set_style_radius(t, S(16), 0);
    lv_obj_set_style_border_width(t, 2, 0);
    lv_obj_set_style_shadow_width(t, 0, 0);
    lv_obj_set_style_pad_all(t, S(16), 0);
    lv_obj_set_flex_flow(t, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(t, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_add_event_cb(t, onTile, LV_EVENT_ALL, (void*)(intptr_t)i);

    lv_obj_t* top = row(t, 0);
    lv_obj_set_size(top, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui.tileDot[i] = box(top);
    lv_obj_set_size(ui.tileDot[i], S(14), S(14));
    lv_obj_set_style_radius(ui.tileDot[i], LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(ui.tileDot[i], LV_OPA_COVER, 0);
    ui.tileKind[i] = label(top, "", F_S, C_MUTED);

    lv_obj_t* name = label(t, "", F_M, C_TEXT);
    ui.tileName[i] = name;
    lv_obj_set_width(name, lv_pct(100));
    lv_label_set_long_mode(name, LV_LABEL_LONG_WRAP);

    ui.tileState[i] = label(t, "", F_M, C_MUTED);
    ui.tileLast[i] = -1;    // force first draw
  }
}

// ===================== SETTINGS PAGE =====================
static void setStatus(const char* msg, uint32_t color) {   // caller holds the lock
  lv_label_set_text(ui.status, msg);
  lv_obj_set_style_text_color(ui.status, C(color), 0);
}
static void onBusBtn(lv_event_t* e) { if (dash_busOpen) dash_busOpen(); }
static void onWebBtn(lv_event_t* e) {
  if (!ui.webOn && ui_running && !dash_simulation) { lv_label_set_text(ui.webInfo, "Stop the engine first."); return; }
  lv_label_set_text(ui.webInfo, ui.webOn ? "Stopping web setup..." : "Starting web setup...");
  ui_otaReq = ui.webOn ? WEB_STOP : WEB_START;
}
static void onCheck(lv_event_t* e);
static void onInstall(lv_event_t* e);
static void onUpdBtn(lv_event_t* e) { if (ui.updInstall) onInstall(e); else onCheck(e); }
static void onCheck(lv_event_t* e) {
  if (ui_running && !dash_simulation) { setStatus("Stop the engine first", C_AMBER); return; }
  setStatus("Starting...", C_MUTED); ui_otaReq = OTA_CHECK;
}
static void onInstall(lv_event_t* e) {
  if (ui_running && !dash_simulation) { setStatus("Stop the engine first", C_AMBER); return; }
  setStatus("Starting...", C_MUTED); ui_otaReq = OTA_INSTALL;
}
static void onSaveWifi(lv_event_t* e) {
  ota_saveWifi(lv_textarea_get_text(ui.ssid), lv_textarea_get_text(ui.pass));
  if (dash_onDisplayResync) dash_onDisplayResync();   // flash write can shift the image
  kbHide();
  lv_label_set_text(ui.wifiNote, "Saved.");
}
// Show / hide the Wi-Fi password while typing
static void onShowPass(lv_event_t* e) {
  lv_obj_t* btn = (lv_obj_t*)lv_event_get_target(e);
  bool hidden = lv_textarea_get_password_mode(ui.pass);
  lv_textarea_set_password_mode(ui.pass, !hidden);
  lv_label_set_text(lv_obj_get_child(btn, 0), hidden ? LV_SYMBOL_EYE_CLOSE " Hide" : LV_SYMBOL_EYE_OPEN " Show");
}

static void onTextarea(lv_event_t* e) { kbShow((lv_obj_t*)lv_event_get_target(e)); }
static void onKeyboard(lv_event_t* e) {
  lv_event_code_t c = lv_event_get_code(e);
  if (c == LV_EVENT_READY || c == LV_EVENT_CANCEL) kbHide();
}

// ---------- Wi-Fi network scan ----------
#define MAX_NETS 15
static String ui_nets[MAX_NETS];
static int ui_netRssi[MAX_NETS];
static int ui_netCount = 0;
static lv_obj_t* ui_netPopup = nullptr;
static lv_obj_t* ui_updOverlay = nullptr;
static lv_obj_t* ui_updBar = nullptr;
static lv_obj_t* ui_updPct = nullptr;

static void closeNetPopup() {
  if (ui_netPopup) { UI_DEL_ASYNC(ui_netPopup); ui_netPopup = nullptr; }
}
static void onNetCancel(lv_event_t* e) { closeNetPopup(); }
static void onNetPick(lv_event_t* e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  lv_textarea_set_text(ui.ssid, ui_nets[i].c_str());
  lv_textarea_set_text(ui.pass, "");
  closeNetPopup();
  kbShow(ui.pass);                                    // straight to the password
  lv_label_set_text(ui.wifiNote, "Enter the password, then Save Wi-Fi.");
}
static void onScan(lv_event_t* e) {
  kbHide();
  lv_label_set_text(ui.wifiNote, "Scanning for networks...");
  ui_otaReq = NET_SCAN;
}

static const char* signalWord(int rssi) {
  return rssi >= -60 ? "Strong" : rssi >= -72 ? "Good" : "Weak";
}

static void showNetPopup() {                         // caller holds the lock
  closeNetPopup();
  kbHide();

  ui_netPopup = box(lv_layer_top());                 // dimmed full-screen backdrop
  lv_obj_set_size(ui_netPopup, ui.W, ui.H);
  lv_obj_set_style_bg_color(ui_netPopup, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(ui_netPopup, LV_OPA_60, 0);
  lv_obj_add_flag(ui_netPopup, LV_OBJ_FLAG_CLICKABLE);  // swallow taps behind it

  lv_obj_t* panel = card(ui_netPopup);
  lv_obj_set_size(panel, S(540), ui.H - S(60));
  lv_obj_center(panel);

  lv_obj_t* head = row(panel, 0);
  lv_obj_set_size(head, lv_pct(100), S(52));
  lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  label(head, "Choose a network", F_L, C_TEXT);
  button(head, "Cancel", F_M, S(120), S(48), onNetCancel, NULL);

  if (ui_netCount <= 0) {
    label(panel, "No networks found. Move closer to the router and scan again.", F_M, C_MUTED);
    return;
  }
  lv_obj_t* list = lv_list_create(panel);
  lv_obj_set_width(list, lv_pct(100));
  lv_obj_set_flex_grow(list, 1);
  lv_obj_set_style_bg_color(list, C(C_BG), 0);
  lv_obj_set_style_border_width(list, 0, 0);
  lv_obj_set_style_pad_row(list, S(6), 0);
  lv_obj_set_style_pad_all(list, S(6), 0);
  for (int i = 0; i < ui_netCount; i++) {
    char txt[64];
    snprintf(txt, sizeof(txt), "%s   (%s)", ui_nets[i].c_str(), signalWord(ui_netRssi[i]));
    lv_obj_t* b = UI_LIST_BTN(list, LV_SYMBOL_WIFI, txt);
    lv_obj_set_height(b, S(56));
    lv_obj_set_style_bg_color(b, C(C_CARD), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(b, C(C_TEXT), 0);
    lv_obj_set_style_text_font(b, F_M, 0);
    lv_obj_set_style_radius(b, S(10), 0);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_add_event_cb(b, onNetPick, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  }
}

static lv_obj_t* textarea(lv_obj_t* parent, const char* placeholder, bool password) {
  lv_obj_t* ta = lv_textarea_create(parent);
  lv_obj_set_size(ta, lv_pct(100), S(52));
  lv_textarea_set_one_line(ta, true);
  lv_textarea_set_password_mode(ta, password);
  lv_textarea_set_placeholder_text(ta, placeholder);
  lv_obj_set_style_text_font(ta, F_M, 0);
  lv_obj_set_style_bg_color(ta, C(C_BG), 0);
  lv_obj_set_style_text_color(ta, C(C_TEXT), 0);
  lv_obj_set_style_border_color(ta, C(C_BTNBORDER), 0);
  lv_obj_add_event_cb(ta, onTextarea, LV_EVENT_FOCUSED, NULL);
  return ta;
}

static void buildSettings(lv_obj_t* p) {
  lv_obj_set_flex_flow(p, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_all(p, S(16), 0);
  lv_obj_set_style_pad_column(p, S(16), 0);

  // --- firmware
  lv_obj_t* f = card(p);
  lv_obj_set_flex_grow(f, 1);
  lv_obj_set_height(f, lv_pct(100));
  captionRow(f, "SYSTEM");
  char ver[32];
  snprintf(ver, sizeof(ver), "Version %s", FW_VERSION);
  label(f, ver, F_L, C_TEXT);
  ui.repoLbl = label(f, "", F_S, C_MUTED);
  lv_obj_t* br = row(f, S(10));
  lv_obj_set_size(br, lv_pct(100), S(56));
  ui.updBtn = button(br, "Check updates", F_M, 10, S(56), onUpdBtn, NULL);
  lv_obj_set_flex_grow(ui.updBtn, 1);
  ui.webBtn = button(br, "Web setup", F_M, 10, S(56), onWebBtn, NULL);
  lv_obj_set_flex_grow(ui.webBtn, 1);
  button(f, "RS485 bus test", F_M, lv_pct(100), S(56), onBusBtn, NULL);
  ui.bar = lv_bar_create(f);
  lv_obj_set_size(ui.bar, lv_pct(100), S(12));
  lv_bar_set_range(ui.bar, 0, 100);
  lv_obj_set_style_bg_color(ui.bar, C(C_TRACK), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(ui.bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(ui.bar, C(C_BLUE), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(ui.bar, LV_OPA_COVER, LV_PART_INDICATOR);
  ui.status = label(f, "Engine must be off to update", F_S, C_MUTED);
  lv_obj_set_width(ui.status, lv_pct(100));
  lv_label_set_long_mode(ui.status, LV_LABEL_LONG_WRAP);
  ui.webInfo = label(f, "Web setup is off.", F_S, C_MUTED);
  lv_obj_set_width(ui.webInfo, lv_pct(100));
  lv_label_set_long_mode(ui.webInfo, LV_LABEL_LONG_WRAP);

  // --- wi-fi
  lv_obj_t* w = card(p);
  lv_obj_set_flex_grow(w, 1);
  lv_obj_set_height(w, lv_pct(100));
  captionRow(w, "WI-FI");
  label(w, "Network name", F_S, C_MUTED);
  lv_obj_t* sr = row(w, S(10));
  lv_obj_set_size(sr, lv_pct(100), S(52));
  ui.ssid = textarea(sr, "Network name", false);
  lv_obj_set_width(ui.ssid, 10);
  lv_obj_set_flex_grow(ui.ssid, 1);
  lv_textarea_set_text(ui.ssid, ota_savedSsid().c_str());
  button(sr, LV_SYMBOL_REFRESH " Scan", F_M, S(120), S(52), onScan, NULL);
  label(w, "Password", F_S, C_MUTED);
  lv_obj_t* pr = row(w, S(10));
  lv_obj_set_size(pr, lv_pct(100), S(52));
  ui.pass = textarea(pr, "Password", true);
  lv_obj_set_width(ui.pass, 10);
  lv_obj_set_flex_grow(ui.pass, 1);
  button(pr, LV_SYMBOL_EYE_OPEN " Show", F_M, S(120), S(52), onShowPass, NULL);
  button(w, "Save Wi-Fi", F_M, lv_pct(100), S(60), onSaveWifi, NULL);
  ui.wifiNote = label(w, "Wi-Fi is only on while checking or installing.", F_S, C_MUTED);
  lv_obj_set_width(ui.wifiNote, lv_pct(100));
  lv_label_set_long_mode(ui.wifiNote, LV_LABEL_LONG_WRAP);

  // keyboard floats above everything
  ui.kb = lv_keyboard_create(lv_layer_top());
  lv_obj_set_size(ui.kb, ui.W, S(220));
  lv_obj_align(ui.kb, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_add_event_cb(ui.kb, onKeyboard, LV_EVENT_ALL, NULL);
  lv_obj_set_style_bg_color(ui.kb, C(C_CARD), 0);
  lv_obj_set_style_bg_opa(ui.kb, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(ui.kb, C(C_BTN), LV_PART_ITEMS);
  lv_obj_set_style_text_color(ui.kb, C(C_TEXT), LV_PART_ITEMS);
  lv_obj_set_style_text_font(ui.kb, F_M, LV_PART_ITEMS);
  lv_obj_add_flag(ui.kb, LV_OBJ_FLAG_HIDDEN);
}

// ===================== APPLY SETTINGS =====================
// Pushes the current cfg (labels, colors, ranges, update source) onto the screen.
void dash_ui_applyConfig() {
  DASH_LOCK();
  float mn[3] = { cfg.oilMin, cfg.coolMin, cfg.voltMin }, mx[3] = { cfg.oilMax, cfg.coolMax, cfg.voltMax };
  for (int i = 0; i < 4; i++) {
    if (i < 3) { ui.g[i].mn = mn[i]; ui.g[i].mx = mx[i]; }
    ui.g[i].last = 0xFFFFFFFF; ui.g[i].text[0] = 0;      // force a redraw
  }
  for (int i = 0; i < 6; i++) {
    lv_label_set_text(ui.indLbl[i], cfg.ind[i].label);   // exactly what's typed in web setup
    ui.indLast[i] = -1;
  }
  for (int i = 0; i < 8; i++) {
    char kind[24];
    snprintf(kind, sizeof(kind), cfg.sw[i].momentary ? "Hold - Relay %d" : "Relay %d", i + 1);
    lv_label_set_text(ui.tileKind[i], kind);
    lv_label_set_text(ui.tileName[i], cfg.sw[i].label);
    ui.tileLast[i] = -1;
  }
  ota_repo = cfg.repo;
  char rb[96];
  snprintf(rb, sizeof(rb), "Updates from %s", cfg.repo);
  lv_label_set_text(ui.repoLbl, rb);
  DASH_UNLOCK();
}

void dash_ui_webStopped(const char* why) {
  DASH_LOCK();
  ui.webOn = false;
  lv_label_set_text(ui.webInfo, why);
  lv_obj_set_style_text_color(ui.webInfo, C(C_MUTED), 0);
  lv_label_set_text(lv_obj_get_child(ui.webBtn, 0), "Web setup");
  styleBtn(ui.webBtn, C_BTN, C_TEXT, true);
  DASH_UNLOCK();
}

// ===================== PUBLIC: SETUP =====================
void dash_ui_setup(DashControls* ctl) {
  DASH_LOCK();
  ui.ctl = ctl;
  ui.W = UI_HRES();
  ui.H = UI_VRES();
  ui.top = S(64);

  lv_obj_t* scr = UI_SCREEN();
  lv_obj_clean(scr);
  lv_obj_set_style_bg_color(scr, C(C_BG), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_set_style_text_color(scr, C(C_TEXT), 0);
  lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
  UI_CLEAR(scr, LV_OBJ_FLAG_SCROLLABLE);

  buildTopBar(scr);

  lv_obj_t* content = box(scr);
  lv_obj_set_size(content, ui.W, ui.H - ui.top);
  for (int i = 0; i < 4; i++) {
    ui.panel[i] = box(content);
    lv_obj_set_size(ui.panel[i], ui.W, ui.H - ui.top);
  }
  buildSettings(ui.panel[PG_SETTINGS]);   // creates the keyboard showPage() uses
  buildEngine(ui.panel[PG_ENGINE]);
  buildClimate(ui.panel[PG_CLIMATE]);
  buildSwitches(ui.panel[PG_SWITCHES]);

  showPage(PG_ENGINE);
  DASH_UNLOCK();
  dash_ui_applyConfig();
}

// ===================== PUBLIC: UPDATE (call ~10x/sec) =====================
static void setGauge(UiGauge& g, float v, Lvl l, uint32_t warnCol) {
  char buf[12];
  if (l == L_FAULT || isnan(v)) strcpy(buf, "---");
  else snprintf(buf, sizeof(buf), "%.*f", g.dec, v);
  if (!isnan(v)) {
    float f = constrain((v - g.mn) / (g.mx - g.mn), 0.0f, 1.0f);
    lv_arc_set_value(g.arc, (int)(f * 1000));
  } else lv_arc_set_value(g.arc, 0);
  uint32_t col = (l == L_OK && warnCol) ? warnCol : lvlColor(l);   // a matching warning's colour wins
  if (col != g.last) {
    lv_obj_set_style_arc_color(g.arc, C(col), LV_PART_INDICATOR);
    lv_obj_set_style_text_color(g.val, C(col), 0);
    g.last = col;
  }
  if (strcmp(buf, g.text) != 0) { lv_label_set_text(g.val, buf); strcpy(g.text, buf); }
}

void dash_ui_update(const DashData& d, const DashState& s, const DashControls& c) {
  DASH_LOCK();
  ui_running = s.running;
  bool flash = (millis() / 400) % 2;
  knobRefresh();

  // top bar
  char buf[48];
  if (isnan(d.cabF)) setText(ui.cabLbl, "Cab --");
  else { snprintf(buf, sizeof(buf), "Cab %.0f°F", d.cabF); setText(ui.cabLbl, buf); }

  static int lastBadge = -1;
  int badgeKey = (ui.page != PG_ENGINE && s.bannerLvl > 0) ? (s.bannerLvl * 2 + (flash ? 1 : 0)) : 0;
  if (badgeKey != lastBadge) {
    lastBadge = badgeKey;
    if (badgeKey) {
      UI_CLEAR(ui.badge, LV_OBJ_FLAG_HIDDEN);
      bool alarm = s.bannerLvl == 2;
      lv_obj_set_style_bg_color(ui.badge, C(alarm ? (flash ? C_RED : 0x3A0D0D) : C_AMBER_BG), 0);
      lv_obj_set_style_text_color(ui.badgeLbl, C(alarm ? 0xFFFFFF : C_AMBER), 0);
    } else lv_obj_add_flag(ui.badge, LV_OBJ_FLAG_HIDDEN);
  }
  if (badgeKey) setText(ui.badgeLbl, s.banner);

  // engine
  setGauge(ui.g[0], d.oilPsi, s.lvl[0], s.col[0]);
  setGauge(ui.g[1], d.coolantF, s.lvl[1], s.col[1]);
  setGauge(ui.g[2], d.volts, s.lvl[2], s.col[2]);
  setGauge(ui.g[3], d.fuelPct, s.lvl[3], s.col[3]);
  for (int i = 0; i < 6; i++) {
    if ((int8_t)d.ind[i] == ui.indLast[i]) continue;
    ui.indLast[i] = d.ind[i];
    uint8_t col = cfg.ind[i].color;
    lv_obj_set_style_bg_color(ui.ind[i], C(d.ind[i] ? IND_COLOR_BG[col] : C_CARD), 0);
    lv_obj_set_style_text_color(ui.indLbl[i], C(d.ind[i] ? IND_COLOR_FG[col] : C_DIM), 0);
  }
  static int lastBanner = -1;
  int bannerKey = s.bannerLvl * 2 + (flash ? 1 : 0);
  if (bannerKey != lastBanner) {
    lastBanner = bannerKey;
    uint32_t bbg = C_BG, bfg = C_GREY;
    if (s.bannerLvl == 1) { bbg = C_AMBER; bfg = 0x111111; }
    if (s.bannerLvl == 2) { bbg = flash ? C_RED : C_BG; bfg = flash ? 0xFFFFFF : C_RED; }
    lv_obj_set_style_bg_color(ui.banner, C(bbg), 0);
    lv_obj_set_style_text_color(ui.bannerLbl, C(bfg), 0);
  }
  setText(ui.bannerLbl, s.banner);

  // climate
  {                                                    // cab temp turns the warning colour too
    static uint32_t lastCab = 1;
    uint32_t cc = s.col[4];
    if (cc != lastCab) {
      lastCab = cc;
      lv_obj_set_style_text_color(ui.cabBig, C(cc ? cc : C_TEXT), 0);
      lv_obj_set_style_text_color(ui.cabLbl, C(cc ? cc : C_MUTED), 0);
    }
  }
  if (isnan(d.cabF)) setText(ui.cabBig, "--°");
  else { snprintf(buf, sizeof(buf), "%.0f°", d.cabF); setText(ui.cabBig, buf); }
  if (isnan(d.cabRh)) setText(ui.rhLbl, "");
  else { snprintf(buf, sizeof(buf), "Humidity %.0f%%", d.cabRh); setText(ui.rhLbl, buf); }
  snprintf(buf, sizeof(buf), "%d°F", (int)c.setF);
  setText(ui.setLbl, buf);
  snprintf(buf, sizeof(buf), "%d%%", c.fanOut);
  setText(ui.fanBig, buf);
  const char* notes[4] = { "Off", "Manual", "Auto from cab temp", "Max for defrost" };
  {
    char sb[24];
    if (c.mode == MODE_AUTO) snprintf(sb, sizeof(sb), "Auto strength %d", cfg.autoStrength); else strcpy(sb, "Speed");
    setText(ui.fanBtnLbl, sb);
  }
  bool autoNote = c.mode == MODE_AUTO && c.autoState;
  setText(ui.fanNote, !autoNote ? notes[c.mode] : c.autoState == 1 ? "Warming up: held low" : "Cab warm: blower off");
  lv_obj_set_style_text_color(ui.fanNote, C(autoNote ? C_AMBER : C_MUTED), 0);
  static int lastLit = -1, lastMode = -1;
  int lit = (c.fanOut + 5) / 10;
  if (lit != lastLit) {
    lastLit = lit;
    for (int i = 0; i < 10; i++) lv_obj_set_style_bg_color(ui.seg[i], C(i < lit ? C_BLUE : C_TRACK), 0);
  }
  if (c.mode != lastMode) {
    lastMode = c.mode;
    for (int i = 0; i < 4; i++)
      styleBtn(ui.modeBtn[i], i == c.mode ? C_AMBER : C_BTN, i == c.mode ? 0x111111 : 0xC9CFD6, true);
  }

  // switches
  for (int i = 0; i < 8; i++) {
    bool on = c.sw[i];
    if ((int8_t)on == ui.tileLast[i]) continue;
    ui.tileLast[i] = on;
    lv_obj_set_style_bg_color(ui.tile[i], C(on ? C_AMBER_BG : C_CARD), 0);
    lv_obj_set_style_border_color(ui.tile[i], C(on ? C_AMBER : C_BORDER), 0);
    lv_obj_set_style_bg_color(ui.tileDot[i], C(on ? C_AMBER : 0x3A424B), 0);
    lv_label_set_text(ui.tileState[i], on ? "ON" : (cfg.sw[i].momentary ? "HOLD" : "OFF"));
    lv_obj_set_style_text_color(ui.tileState[i], C(on ? C_AMBER : C_MUTED), 0);
  }
  DASH_UNLOCK();
}

// ===================== PUBLIC: SERVICE (call every loop, outside the lock) =====================
// Full-screen "Updating" overlay (caller holds the lock)
static void showUpdateOverlay() {
  if (ui_updOverlay) return;
  kbHide();
  ui_updOverlay = col(lv_layer_top(), S(18));
  lv_obj_set_size(ui_updOverlay, ui.W, ui.H);
  lv_obj_set_style_bg_color(ui_updOverlay, C(C_BG), 0);
  lv_obj_set_style_bg_opa(ui_updOverlay, LV_OPA_COVER, 0);
  lv_obj_add_flag(ui_updOverlay, LV_OBJ_FLAG_CLICKABLE);       // block touches
  lv_obj_set_flex_align(ui_updOverlay, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  label(ui_updOverlay, "Updating firmware", F_XL, C_AMBER);
  label(ui_updOverlay, "Do not turn off the power", F_L, C_TEXT);
  ui_updBar = lv_bar_create(ui_updOverlay);
  lv_obj_set_size(ui_updBar, ui.W * 2 / 3, S(18));
  lv_bar_set_range(ui_updBar, 0, 100);
  lv_obj_set_style_bg_color(ui_updBar, C(C_TRACK), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(ui_updBar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(ui_updBar, C(C_BLUE), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(ui_updBar, LV_OPA_COVER, LV_PART_INDICATOR);
  ui_updPct = label(ui_updOverlay, "Starting...", F_M, C_MUTED);
  label(ui_updOverlay, "The screen may flicker while writing. It restarts by itself when done.", F_S, C_MUTED);
}
static void hideUpdateOverlay() {
  if (ui_updOverlay) { lv_obj_del(ui_updOverlay); ui_updOverlay = nullptr; ui_updBar = nullptr; ui_updPct = nullptr; }
}

static void uiStatus(const char* msg, uint32_t color) { DASH_LOCK(); setStatus(msg, color); DASH_UNLOCK(); }
static void wifiOffUnlessWeb() { if (!ui.webOn) ota_wifiOff(); }
static void uiProgress(int pct) {
  char buf[32]; snprintf(buf, sizeof(buf), "Downloading... %d%%", pct);
  DASH_LOCK();
  lv_bar_set_value(ui.bar, pct, LV_ANIM_OFF); setStatus(buf, C_MUTED);
  if (ui_updBar) { lv_bar_set_value(ui_updBar, pct, LV_ANIM_OFF); lv_label_set_text(ui_updPct, buf); }
  DASH_UNLOCK();
  if (dash_onDisplayResync) dash_onDisplayResync();   // pull the image back in place between flash writes
}

void dash_ui_service(const DashState& s) {
  static bool marked = false;
  if (!marked && s.ioOk && millis() > 15000) { ota_markGood(); marked = true; }

  if (ui_otaReq == OTA_NONE) return;
  OtaReq req = ui_otaReq;
  ui_otaReq = OTA_NONE;

  if (req == WEB_START) {
    String info = "Web setup not available";
    bool ok = dash_webStart && dash_webStart(info);
    DASH_LOCK();
    ui.webOn = ok;
    lv_label_set_text(ui.webInfo, info.c_str());
    lv_obj_set_style_text_color(ui.webInfo, C(ok ? C_GREEN : C_RED), 0);
    if (ok) {
      lv_label_set_text(lv_obj_get_child(ui.webBtn, 0), "Stop web setup");
      styleBtn(ui.webBtn, C_AMBER, 0x111111, false);
    }
    DASH_UNLOCK();
    if (dash_onDisplayResync) dash_onDisplayResync();
    return;
  }
  if (req == WEB_STOP) {
    if (dash_webStop) dash_webStop();
    dash_ui_webStopped("Web setup is off.");
    if (dash_onDisplayResync) dash_onDisplayResync();
    return;
  }

  if (req == NET_SCAN) {                              // takes 2-4 seconds
    if (ui.webOn) {
      DASH_LOCK(); lv_label_set_text(ui.wifiNote, "Stop web setup before scanning."); DASH_UNLOCK();
      return;
    }
    ui_netCount = ota_scan(ui_nets, ui_netRssi, MAX_NETS);
    wifiOffUnlessWeb();
    if (dash_onDisplayResync) dash_onDisplayResync();
    DASH_LOCK();
    if (ui_netCount < 0) lv_label_set_text(ui.wifiNote, ota_lastError.c_str());
    else { lv_label_set_text(ui.wifiNote, "Pick your network from the list."); showNetPopup(); }
    DASH_UNLOCK();
    return;
  }
  if (s.running && !dash_simulation) { uiStatus("Stop the engine first", C_AMBER); return; }

  if (dash_onUpdateStart) dash_onUpdateStart();     // outputs OFF before Wi-Fi / flashing

  uiStatus("Connecting to Wi-Fi...", C_MUTED);
  if (!ota_wifiConnect()) { uiStatus(ota_lastError.c_str(), C_RED); wifiOffUnlessWeb(); return; }

  if (req == OTA_CHECK) {
    uiStatus("Checking for updates...", C_MUTED);
    int r = ota_check();
    if (r < 0) uiStatus(ota_lastError.c_str(), C_RED);
    else if (r == 0) uiStatus("Up to date", C_GREEN);
    else {
      String msg = "Version " + ota_latest + " available";
      uiStatus(msg.c_str(), C_AMBER);
      DASH_LOCK();
      ui.updInstall = true;
      lv_label_set_text(lv_obj_get_child(ui.updBtn, 0), "Install update");
      styleBtn(ui.updBtn, C_AMBER, 0x111111, false);
      DASH_UNLOCK();
    }
    wifiOffUnlessWeb();
    if (dash_onDisplayResync) dash_onDisplayResync();
    return;
  }

  DASH_LOCK(); showUpdateOverlay(); DASH_UNLOCK();
  delay(300);                                          // let the overlay draw before flash writes start
  if (ota_install(uiProgress)) {
    DASH_LOCK();
    if (ui_updPct) lv_label_set_text(ui_updPct, "Installed. Restarting...");
    DASH_UNLOCK();
    if (dash_onDisplayResync) dash_onDisplayResync();
    delay(1500);
    ESP.restart();
  }
  DASH_LOCK(); hideUpdateOverlay(); DASH_UNLOCK();
  uiStatus(ota_lastError.c_str(), C_RED);
  wifiOffUnlessWeb();
  if (dash_onDisplayResync) dash_onDisplayResync();
}
