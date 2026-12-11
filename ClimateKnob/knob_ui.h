/*
  CLIMATE KNOB - screen layout (LVGL 8). Round 480x480 display.

     ( link / warning line )
          SET TEMP
            72°            <- big value: set temperature, or blower % when the knob is on "Blower"
     Cab 64°  ·  Blower 40%
   [Off] [Man] [Auto] [Defr]   <- tap to change mode
   outer ring = the value you're turning
*/
#pragma once
#include <lvgl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define K_BG     0x0B0D10
#define K_TEXT   0xF2F4F5
#define K_MUTED  0x8A939C
#define K_TRACK  0x22282F
#define K_BTN    0x1A1F25
#define K_AMBER  0xF5B301
#define K_BLUE   0x3B9EFF
#define K_GREEN  0x22C55E
#define K_RED    0xEF4444
#define KC(x) lv_color_hex(x)

LV_FONT_DECLARE(knob_font_big);    // 112 px digits, in knob_font_big.c

enum KnobFocus { KF_SET = 0, KF_FAN = 1 };

struct KnobView {
  bool    paired = false, linked = false;
  uint8_t mode = 2;                 // 0 Off, 1 Manual, 2 Auto, 3 Defrost
  int     setF = 70, fanManual = 60, fanOut = 0;
  float   cabF = NAN;
  uint8_t autoState = 0;            // 0 normal, 1 warming up, 2 cab warm (blower off)
  int     setMin = 50, setMax = 85, fanMin = 25;
  uint8_t bannerLvl = 0;
  char    banner[24] = "";
  int     focus = KF_SET;
  int     forgetIn = 0;             // >0: "keep holding to forget pairing" countdown
  const char* message = nullptr;    // short centre message (e.g. "Paired!")
};

static struct {
  lv_obj_t *ring, *top, *cap, *big, *sub, *hint, *modeRow, *modeBtn[4], *center, *center2;
  void (*onMode)(int);
} ku;

static const char* KNOB_MODE_NAMES[4] = { "Off", "Man", "Auto", "Defr" };
static const char* KNOB_MODE_LONG[4]  = { "Off", "Manual", "Auto", "Defrost" };

static void kui_modeEv(lv_event_t* e) {
  if (ku.onMode) ku.onMode((int)(intptr_t)lv_event_get_user_data(e));
}

static lv_obj_t* kui_label(lv_obj_t* p, const lv_font_t* f, uint32_t col) {
  lv_obj_t* l = lv_label_create(p);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, KC(col), 0);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(l, "");
  return l;
}

void kui_setup(void (*onMode)(int)) {
  ku.onMode = onMode;
  lv_obj_t* scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, KC(K_BG), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  ku.ring = lv_arc_create(scr);
  lv_obj_set_size(ku.ring, 452, 452);
  lv_obj_center(ku.ring);
  lv_arc_set_bg_angles(ku.ring, 145, 35);
  lv_arc_set_range(ku.ring, 0, 1000);
  lv_obj_remove_style(ku.ring, NULL, LV_PART_KNOB);
  lv_obj_clear_flag(ku.ring, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(ku.ring, 22, LV_PART_MAIN);
  lv_obj_set_style_arc_width(ku.ring, 22, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(ku.ring, KC(K_TRACK), LV_PART_MAIN);
  lv_obj_set_style_arc_color(ku.ring, KC(K_AMBER), LV_PART_INDICATOR);

  ku.top = kui_label(scr, &lv_font_montserrat_20, K_MUTED);
  lv_obj_set_width(ku.top, 300);
  lv_label_set_long_mode(ku.top, LV_LABEL_LONG_WRAP);
  lv_obj_align(ku.top, LV_ALIGN_TOP_MID, 0, 72);

  ku.cap = kui_label(scr, &lv_font_montserrat_20, K_MUTED);
  lv_obj_set_style_text_letter_space(ku.cap, 2, 0);
  lv_obj_align(ku.cap, LV_ALIGN_TOP_MID, 0, 132);

  ku.big = kui_label(scr, &knob_font_big, K_AMBER);
  lv_obj_align(ku.big, LV_ALIGN_CENTER, 0, -30);

  ku.sub = kui_label(scr, &lv_font_montserrat_20, K_TEXT);
  lv_obj_align(ku.sub, LV_ALIGN_CENTER, 0, 48);

  ku.hint = kui_label(scr, &lv_font_montserrat_16, K_MUTED);
  lv_obj_align(ku.hint, LV_ALIGN_CENTER, 0, 78);

  ku.modeRow = lv_obj_create(scr);
  lv_obj_remove_style_all(ku.modeRow);
  lv_obj_set_size(ku.modeRow, 340, 58);
  lv_obj_align(ku.modeRow, LV_ALIGN_BOTTOM_MID, 0, -92);
  lv_obj_set_flex_flow(ku.modeRow, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(ku.modeRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  for (int i = 0; i < 4; i++) {
    lv_obj_t* b = lv_btn_create(ku.modeRow);
    lv_obj_set_size(b, 80, 58);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_bg_color(b, KC(K_BTN), 0);
    lv_obj_add_event_cb(b, kui_modeEv, LV_EVENT_CLICKED, (void*)(intptr_t)i);
    lv_obj_t* l = kui_label(b, &lv_font_montserrat_20, K_TEXT);
    lv_label_set_text(l, KNOB_MODE_NAMES[i]);
    lv_obj_center(l);
    ku.modeBtn[i] = b;
  }

  ku.center = kui_label(scr, &lv_font_montserrat_28, K_TEXT);
  lv_obj_set_width(ku.center, 340);
  lv_label_set_long_mode(ku.center, LV_LABEL_LONG_WRAP);
  lv_obj_align(ku.center, LV_ALIGN_CENTER, 0, -30);
  lv_obj_add_flag(ku.center, LV_OBJ_FLAG_HIDDEN);
  ku.center2 = kui_label(scr, &lv_font_montserrat_20, K_MUTED);
  lv_obj_set_width(ku.center2, 320);
  lv_label_set_long_mode(ku.center2, LV_LABEL_LONG_WRAP);
  lv_obj_align(ku.center2, LV_ALIGN_CENTER, 0, 50);
  lv_obj_add_flag(ku.center2, LV_OBJ_FLAG_HIDDEN);
}

static void kui_show(lv_obj_t* o, bool on) { if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); }
static void kui_text(lv_obj_t* l, const char* t) { if (strcmp(lv_label_get_text(l), t)) lv_label_set_text(l, t); }

void kui_update(const KnobView& v) {
  char t[96];
  bool controls = v.paired && v.linked && !v.message && !v.forgetIn;

  // centre message replaces everything else
  const char* msg = v.message;
  const char* msg2 = "";
  if (!msg && v.forgetIn) { snprintf(t, sizeof(t), "Forget pairing in %d", v.forgetIn); msg = t; msg2 = "Let go of the knob to cancel"; }
  if (!msg && !v.paired) { msg = "Not paired"; msg2 = "On the dash: Climate > Knob > Pair knob. This knob pairs by itself."; }
  if (msg) { kui_text(ku.center, msg); kui_text(ku.center2, msg2); }
  kui_show(ku.center, msg != nullptr);
  kui_show(ku.center2, msg != nullptr && msg2[0]);
  kui_show(ku.cap, !msg); kui_show(ku.big, !msg); kui_show(ku.sub, !msg); kui_show(ku.hint, !msg); kui_show(ku.modeRow, !msg);
  kui_show(ku.top, !msg || v.paired);

  // top line: link state, or the dash's warning
  uint32_t topCol = K_MUTED;
  if (!v.linked) { kui_text(ku.top, LV_SYMBOL_WIFI "  Looking for the dash..."); topCol = K_MUTED; }
  else if (v.bannerLvl && v.banner[0]) { kui_text(ku.top, v.banner); topCol = v.bannerLvl >= 2 ? K_RED : K_AMBER; }
  else { kui_text(ku.top, LV_SYMBOL_WIFI "  Auto Dash"); topCol = K_GREEN; }
  lv_obj_set_style_text_color(ku.top, KC(topCol), 0);
  if (msg) return;

  // big value + ring
  bool fan = v.focus == KF_FAN;
  int fanNow = v.mode == 1 ? v.fanManual : v.fanOut;
  uint32_t col = !controls ? K_MUTED : fan ? K_BLUE : K_AMBER;
  if (v.bannerLvl >= 2 && v.linked) lv_obj_set_style_arc_color(ku.ring, KC(K_RED), LV_PART_MAIN);
  else lv_obj_set_style_arc_color(ku.ring, KC(K_TRACK), LV_PART_MAIN);
  lv_obj_set_style_arc_color(ku.ring, KC(col), LV_PART_INDICATOR);
  lv_obj_set_style_text_color(ku.big, KC(col), 0);
  if (fan) {
    kui_text(ku.cap, "BLOWER");
    snprintf(t, sizeof(t), "%d%%", fanNow); kui_text(ku.big, t);
    lv_arc_set_value(ku.ring, fanNow * 10);
  } else {
    kui_text(ku.cap, "SET TEMP");
    snprintf(t, sizeof(t), "%d°", v.setF); kui_text(ku.big, t);
    int span = v.setMax > v.setMin ? v.setMax - v.setMin : 1;
    lv_arc_set_value(ku.ring, (v.setF - v.setMin) * 1000 / span);
  }
  if (isnan(v.cabF)) snprintf(t, sizeof(t), fan ? "Set %d°   %s" : "Blower %d%%   %s", fan ? v.setF : fanNow, KNOB_MODE_LONG[v.mode & 3]);
  else snprintf(t, sizeof(t), fan ? "Cab %.0f°   Set %d°" : "Cab %.0f°   Blower %d%%", v.cabF, fan ? v.setF : fanNow);
  kui_text(ku.sub, t);
  bool autoNote = v.linked && v.mode == 2 && v.autoState;
  kui_text(ku.hint, !v.linked ? "Use the dash screen until the link is back" :
                    autoNote ? (v.autoState == 1 ? "Warming up: blower held low" : "Cab warm: blower off") :
                    fan ? "Press knob for set temp" : "Press knob for blower");
  lv_obj_set_style_text_color(ku.hint, KC(autoNote ? K_AMBER : K_MUTED), 0);

  for (int i = 0; i < 4; i++) {
    bool on = v.mode == i;
    lv_obj_set_style_bg_color(ku.modeBtn[i], KC(on && controls ? K_AMBER : K_BTN), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(ku.modeBtn[i], 0), KC(on && controls ? 0x111111 : controls ? K_TEXT : K_MUTED), 0);
  }
}
