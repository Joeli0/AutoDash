/*
  AUTO DASH - CLIMATE KNOB
  Board: Makerfabs MaTouch ESP32-S3 Rotary IPS Display with Touch 2.1" (ST7701, 480x480)

  A wireless remote for the dash's climate controls (ESP-NOW, no router needed).
   - Turn the knob: set temperature (or blower speed)
   - Press the knob: switch between set temperature and blower
   - Tap a mode button: Off / Manual / Auto / Defrost
   - Hold the knob 5 s: forget pairing
  Updates: once this version is on the knob, later versions are installed from the
  dash (Climate > Knob > Update knob) - no USB needed.
  The dash stays in charge - if this knob is off or out of range, the dash screen
  works exactly as before.

  First time: on the dash go to Climate > Knob > Pair knob, then power up this knob.

  Arduino IDE settings (Tools menu):
    Board: ESP32S3 Dev Module         USB CDC On Boot: Enabled
    Flash Size: 16MB (128Mb)          PSRAM: OPI PSRAM
    Partition Scheme: 16M Flash (3MB APP/9.9MB FATFS)
  Libraries: lvgl 8.4.0 (same lv_conf.h as the dash), "GFX Library for Arduino" 1.5.0 (newer versions need a newer ESP32 core than the dash uses)
*/
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>
#include <esp_lcd_panel_rgb.h>
#include <esp_lcd_panel_ops.h>
#include <Preferences.h>
#include <Update.h>
#include <lvgl.h>
#include <Arduino_GFX_Library.h>
#include "autodash_link.h"
#include "knob_ui.h"

#define KNOB_VERSION "0.2.3"

// ---------------------------------------------------------------- board pins (from Makerfabs' examples)
#define PIN_BL        38      // backlight
#define PIN_BUTTON    14      // knob press (low = pressed)
#define PIN_ENC_A     13      // encoder CLK
#define PIN_ENC_B     10      // encoder DT
#define PIN_SDA       17      // touch I2C (also the J1 connector)
#define PIN_SCL       18
#define TOUCH_ADDR    0x15    // CST826

// If the knob counts 2 steps per click (or half a step), change this:
#define ENC_COUNTS_PER_CLICK 2
// If turning clockwise goes the wrong way, change to -1:
#define ENC_DIRECTION 1
// If red and blue look swapped on screen, change to 0x08:
#define PANEL_MADCTL  0x00
// If taps land in the wrong place, flip these (1 = on). The serial monitor prints each tap.
#define TOUCH_SWAP_XY 0
#define TOUCH_FLIP_X  0
#define TOUCH_FLIP_Y  0
// Set to 0 to test the screen with the radio switched off:
#define KNOB_RADIO    1

// The ST7701 is set up over a 3-wire SPI link (Arduino_GFX does that part), then the
// picture is streamed over the 16-bit RGB bus by the ESP32's own LCD driver - with a
// bounce buffer and a regular re-sync, the same recipe that keeps the 5" dash steady.
Arduino_DataBus* bus = new Arduino_SWSPI(GFX_NOT_DEFINED /* DC */, 1 /* CS */, 46 /* SCK */, 0 /* SDA */, GFX_NOT_DEFINED /* MISO */);
static esp_lcd_panel_handle_t panel = nullptr;

static bool panel_start() {
  // 1) ST7701 registers (Makerfabs' settings)
  bus->begin();
  bus->batchOperation(st7701_type5_init_operations, sizeof(st7701_type5_init_operations));
  bus->beginWrite();
  bus->writeCommand(0xFF); bus->write(0x77); bus->write(0x01); bus->write(0x00); bus->write(0x00); bus->write(0x10);
  bus->writeCommand(0xC7); bus->write(0x00);
  bus->writeCommand(0xFF); bus->write(0x77); bus->write(0x01); bus->write(0x00); bus->write(0x00); bus->write(0x00);
  bus->writeCommand(0x36); bus->write(PANEL_MADCTL);
  bus->endWrite();

  // 2) RGB stream
  esp_lcd_rgb_panel_config_t c = {};
  c.clk_src = LCD_CLK_SRC_DEFAULT;
  c.timings.pclk_hz = 12 * 1000 * 1000;
  c.timings.h_res = 480;
  c.timings.v_res = 480;
  c.timings.hsync_pulse_width = 8;  c.timings.hsync_back_porch = 50; c.timings.hsync_front_porch = 10;
  c.timings.vsync_pulse_width = 8;  c.timings.vsync_back_porch = 20; c.timings.vsync_front_porch = 10;
  c.data_width = 16;
  c.bits_per_pixel = 16;
  c.num_fbs = 1;
  c.bounce_buffer_size_px = 480 * 10;
  c.sram_trans_align = 8;
  c.psram_trans_align = 64;
  c.hsync_gpio_num = 3; c.vsync_gpio_num = 42; c.de_gpio_num = 2; c.pclk_gpio_num = 45;
  c.disp_gpio_num = -1;
  const int data[16] = { 4, 41, 5, 40, 6,            // B0-B4
                         39, 7, 47, 8, 48, 9,        // G0-G5
                         11, 15, 12, 16, 21 };       // R0-R4
  for (int i = 0; i < 16; i++) c.data_gpio_nums[i] = data[i];
  c.flags.fb_in_psram = 1;
  if (esp_lcd_new_rgb_panel(&c, &panel) != ESP_OK) return false;
  esp_lcd_panel_reset(panel);
  esp_lcd_panel_init(panel);
  return true;
}

// ---------------------------------------------------------------- encoder (interrupt)
static volatile int  enc_count = 0;
static volatile int  enc_lastA = 0;
static void IRAM_ATTR enc_isr() {
  int a = digitalRead(PIN_ENC_A);
  if (a != enc_lastA) enc_count += (digitalRead(PIN_ENC_B) == a) ? 1 : -1;
  enc_lastA = a;
}
static int enc_takeClicks() {                    // whole clicks since last call
  static int used = 0;
  int now = enc_count;
  int clicks = (now - used) / ENC_COUNTS_PER_CLICK;
  used += clicks * ENC_COUNTS_PER_CLICK;
  return clicks * ENC_DIRECTION;
}

// ---------------------------------------------------------------- touch (CST826)
static uint32_t touch_errors = 0;
static bool touch_read(int& x, int& y) {
  uint8_t d[7];
  Wire.beginTransmission(TOUCH_ADDR);
  Wire.write(0x02);
  if (Wire.endTransmission(true)) { touch_errors++; return false; }
  if (Wire.requestFrom((uint8_t)TOUCH_ADDR, (uint8_t)7) != 7) { touch_errors++; return false; }
  for (int i = 0; i < 7; i++) d[i] = Wire.read();
  int ev = d[1] >> 6;
  int points = d[0] & 0x0F;
  if (ev != 2 && !(ev == 0 && points > 0)) return false;   // 2 = finger on the screen (0 = just touched)
  int rx = d[2] | ((d[1] & 0x0F) << 8);
  int ry = d[4] | ((d[3] & 0x0F) << 8);
  x = rx; y = ry;
  if (TOUCH_SWAP_XY) { int t = x; x = y; y = t; }
  if (TOUCH_FLIP_X) x = 479 - x;
  if (TOUCH_FLIP_Y) y = 479 - y;
  x = constrain(x, 0, 479);
  y = constrain(y, 0, 479);
  static unsigned long lastLog = 0;
  if (millis() - lastLog > 300) {                       // one line per tap, not a flood
    lastLog = millis();
    Serial.printf("[TOUCH] raw %d,%d -> screen %d,%d\n", rx, ry, x, y);
  }
  return true;
}

// ---------------------------------------------------------------- LVGL glue
static void lv_flush(lv_disp_drv_t* drv, const lv_area_t* a, lv_color_t* px) {
  esp_lcd_panel_draw_bitmap(panel, a->x1, a->y1, a->x2 + 1, a->y2 + 1, px);   // copies into the frame buffer
  lv_disp_flush_ready(drv);
}
static void lv_touch(lv_indev_drv_t* drv, lv_indev_data_t* data) {
  static int lx = 0, ly = 0;
  int x, y;
  if (touch_read(x, y)) { lx = x; ly = y; data->state = LV_INDEV_STATE_PR; }
  else data->state = LV_INDEV_STATE_REL;
  data->point.x = lx; data->point.y = ly;
}

// ---------------------------------------------------------------- link state
Preferences prefs;
static bool     paired = false;
static uint8_t  dashMac[6];
static uint32_t myKey = 0;
static uint8_t  myMac[6];

static volatile bool st_new = false;
static LinkStatus    st_buf, st;                 // latest STATUS from our dash
static unsigned long st_at = 0;                  // when it arrived
static volatile bool pairCandidate = false;      // heard a dash that is pairing
static uint8_t       candMac[6];
static volatile bool pairAck = false;
static uint8_t       channel = LINK_CHANNEL;
static unsigned long hopAt = 0;

// firmware update from the dash (pieces arrive in the radio task, get written in loop())
static volatile bool updBeginNew = false, updDataNew = false, updEndNew = false;
static LinkUpdBegin  updBeginBuf;
static LinkUpdData   updDataBuf;
static uint16_t      seq = 0;

static void addPeer(const uint8_t* mac) {
  if (esp_now_is_peer_exist(mac)) return;
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, mac, 6);
  p.channel = 0;
  p.ifidx = WIFI_IF_STA;
  esp_now_add_peer(&p);
}

static void onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int len) {
  if (link_ok(d, len, LK_STATUS, sizeof(LinkStatus))) {
    const LinkStatus* s = (const LinkStatus*)d;
    if (paired) {
      if (memcmp(info->src_addr, dashMac, 6) != 0) return;     // some other dash
      memcpy(&st_buf, s, sizeof(st_buf));
      st_new = true;
    } else if ((s->flags & LK_F_PAIRING) && !pairCandidate) {
      memcpy(candMac, info->src_addr, 6);
      pairCandidate = true;
    }
  } else if (link_ok(d, len, LK_UPD_DATA, sizeof(LinkUpdData))) {
    if (!paired || memcmp(info->src_addr, dashMac, 6) || ((const LinkHdr*)d)->key != myKey) return;
    if (!updDataNew) { memcpy(&updDataBuf, d, sizeof(updDataBuf)); updDataNew = true; }   // busy: dash resends
  } else if (link_ok(d, len, LK_UPD_BEGIN, sizeof(LinkUpdBegin))) {
    if (!paired || memcmp(info->src_addr, dashMac, 6) || ((const LinkHdr*)d)->key != myKey) return;
    if (!updBeginNew) { memcpy(&updBeginBuf, d, sizeof(updBeginBuf)); updBeginNew = true; }
  } else if (link_ok(d, len, LK_UPD_END, sizeof(LinkHdr))) {
    if (!paired || memcmp(info->src_addr, dashMac, 6) || ((const LinkHdr*)d)->key != myKey) return;
    updEndNew = true;
  } else if (link_ok(d, len, LK_PAIR_ACK, sizeof(LinkHdr))) {
    if (!paired && memcmp(info->src_addr, candMac, 6) == 0 && ((const LinkHdr*)d)->key == myKey) pairAck = true;
  }
}

static void sendCmd(uint8_t what, int value) {
  if (!paired || !KNOB_RADIO) return;
  LinkCmd c;
  link_hdr(c.h, LK_CMD, seq++, myKey);
  c.what = what;
  c.value = value;
  esp_now_send(dashMac, (uint8_t*)&c, sizeof(c));
}

static void sendInfo() {
  if (!paired || !KNOB_RADIO) return;
  LinkInfo in = {};
  link_hdr(in.h, LK_INFO, seq++, myKey);
  strncpy(in.version, KNOB_VERSION, sizeof(in.version) - 1);
  esp_now_send(dashMac, (uint8_t*)&in, sizeof(in));
}

// ---- firmware update
static bool     upd_on = false;
static uint32_t upd_size = 0, upd_next = 0;
static unsigned long upd_at = 0;
static char     upd_ver[12] = "";

static void updAck(uint8_t status, const char* msg = "") {
  LinkUpdAck a = {};
  link_hdr(a.h, LK_UPD_ACK, seq++, myKey);
  a.next = upd_next;
  a.status = status;
  strncpy(a.msg, msg, sizeof(a.msg) - 1);
  esp_now_send(dashMac, (uint8_t*)&a, sizeof(a));
}

// Returns true while an update is running (the screen shows progress instead of controls).
static bool updService(KnobView& view) {
  unsigned long now = millis();
  if (updBeginNew) {
    LinkUpdBegin b = updBeginBuf;
    updBeginNew = false;
    if (!upd_on || b.size != upd_size) {                 // new update (a repeat BEGIN just gets re-acked)
      if (upd_on) Update.abort();
      upd_on = false;
      if (!Update.begin(b.size)) { updAck(LU_FAIL, "no room for it on the knob"); return false; }
      b.md5[32] = 0;
      Update.setMD5(b.md5);
      upd_on = true; upd_size = b.size; upd_next = 0;
      memcpy(upd_ver, b.version, sizeof(upd_ver)); upd_ver[sizeof(upd_ver) - 1] = 0;
      Serial.printf("[KNOB] update to v%s starting, %u bytes\n", upd_ver, (unsigned)upd_size);
    }
    upd_at = now;
    updAck(LU_OK);
  }
  if (updDataNew) {
    LinkUpdData d = updDataBuf;
    updDataNew = false;
    if (!upd_on) { updAck(LU_FAIL, "update not started"); return false; }
    if (d.offset == upd_next && d.len <= LINK_UPD_CHUNK && upd_next + d.len <= upd_size) {
      if (Update.write(d.data, d.len) != d.len) {
        updAck(LU_FAIL, Update.errorString());
        Update.abort(); upd_on = false;
        return false;
      }
      upd_next += d.len;
    }
    upd_at = now;
    updAck(LU_OK);                                         // tells the dash which piece is next
  }
  if (updEndNew) {
    updEndNew = false;
    if (upd_on && upd_next == upd_size) {
      if (Update.end(true)) {                              // MD5 checked here
        Serial.println("[KNOB] update OK - restarting");
        for (int i = 0; i < 3; i++) { updAck(LU_DONE); delay(40); }
        view.message = "Updated - restarting";
        kui_update(view); lv_timer_handler();
        delay(500);
        ESP.restart();
      }
      updAck(LU_FAIL, Update.errorString());
      Serial.printf("[KNOB] update failed: %s\n", Update.errorString());
      upd_on = false;
    } else if (!upd_on) updAck(LU_FAIL, "update not started");
    else updAck(LU_OK);                                    // not finished yet: dash keeps sending
  }
  if (upd_on && now - upd_at > 20000) {                    // dash went quiet: keep the old firmware
    Update.abort();
    upd_on = false;
    Serial.println("[KNOB] update abandoned (dash went quiet)");
  }
  if (upd_on) {
    static char m[48];
    snprintf(m, sizeof(m), "Updating to v%s\n%d%%", upd_ver, (int)(100LL * upd_next / (upd_size ? upd_size : 1)));
    view.message = m;
  }
  return upd_on;
}

static void forgetPairing() {
  prefs.putBool("paired", false);
  paired = false;
  st_at = 0;
  Serial.println("[KNOB] pairing forgotten");
}

static bool linked() { return paired && st_at && millis() - st_at < LINK_LOST_MS; }

// ---------------------------------------------------------------- UI actions
static KnobView view;
static unsigned long editUntil = 0;              // show our own edits until the dash confirms
static int  wantSet = 70, wantFan = 60, wantMode = 2;
static bool dirtySet = false, dirtyFan = false;
static unsigned long lastSend = 0;

static void onModeTap(int m) {
  if (!linked()) return;
  wantMode = m;
  view.mode = m;
  editUntil = millis() + 900;
  sendCmd(LC_MODE, m);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BL, OUTPUT);
  digitalWrite(PIN_BL, LOW);                     // dark until the panel is set up
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  enc_lastA = digitalRead(PIN_ENC_A);
  attachInterrupt(PIN_ENC_A, enc_isr, CHANGE);
  Wire.begin(PIN_SDA, PIN_SCL);
  // what's on the touch I2C bus (expect 0x15 = touch chip)
  Serial.print("[KNOB] I2C devices:");
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) { Wire.beginTransmission(a); if (Wire.endTransmission() == 0) { Serial.printf(" 0x%02X", a); found++; } }
  Serial.println(found ? "" : " none (touch chip not answering)");

  // display
  if (!panel_start()) Serial.println("[KNOB] display start FAILED");
  digitalWrite(PIN_BL, HIGH);
  Serial.printf("[KNOB] memory free: internal %u, PSRAM %u\n",
                heap_caps_get_free_size(MALLOC_CAP_INTERNAL), heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

  // LVGL
  lv_init();
  static lv_disp_draw_buf_t db;
  size_t n = 480 * 30;
  lv_color_t* b1 = (lv_color_t*)heap_caps_malloc(n * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  lv_color_t* b2 = (lv_color_t*)heap_caps_malloc(n * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  lv_disp_draw_buf_init(&db, b1, b2, n);
  static lv_disp_drv_t dd;
  lv_disp_drv_init(&dd);
  dd.hor_res = 480; dd.ver_res = 480;
  dd.flush_cb = lv_flush;
  dd.draw_buf = &db;
  lv_disp_drv_register(&dd);
  static lv_indev_drv_t id;
  lv_indev_drv_init(&id);
  id.type = LV_INDEV_TYPE_POINTER;
  id.read_cb = lv_touch;
  lv_indev_drv_register(&id);
  kui_setup(onModeTap);
  view.message = "Climate knob\nv" KNOB_VERSION;        // shown for a moment at power-up
  editUntil = millis() + 2500;

  // pairing memory
  prefs.begin("knob", false);
  paired = prefs.getBool("paired", false);
  prefs.getBytes("dash", dashMac, 6);
  myKey = prefs.getUInt("key", 0);
  if (!myKey) { myKey = esp_random() | 1; prefs.putUInt("key", myKey); }

  // radio: ESP-NOW only, no router
#if KNOB_RADIO
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
  esp_read_mac(myMac, ESP_MAC_WIFI_STA);        // this knob's radio address (read straight from the chip)
  if (esp_now_init() != ESP_OK) Serial.println("[KNOB] ESP-NOW start failed");
  esp_now_register_recv_cb(onRecv);
  if (paired) addPeer(dashMac);
#else
  esp_read_mac(myMac, ESP_MAC_WIFI_STA);
  Serial.println("[KNOB] radio OFF (KNOB_RADIO 0) - screen test only");
#endif
  Serial.printf("[KNOB] v%s  %02X:%02X:%02X:%02X:%02X:%02X  %s\n", KNOB_VERSION,
                myMac[0], myMac[1], myMac[2], myMac[3], myMac[4], myMac[5], paired ? "paired" : "not paired");
}

void loop() {
  static unsigned long lastTick = millis();
  unsigned long now = millis();
  lv_tick_inc(now - lastTick);
  lastTick = now;

  // ---- pairing
  if (KNOB_RADIO && !paired && pairCandidate) {
    static unsigned long reqAt = 0;
    if (now - reqAt > 500) {                      // ask until the dash answers
      reqAt = now;
      addPeer(candMac);
      LinkPair p = {};
      link_hdr(p.h, LK_PAIR_REQ, seq++, myKey);
      strncpy(p.name, "Climate knob", sizeof(p.name) - 1);
      esp_now_send(candMac, (uint8_t*)&p, sizeof(p));
    }
    if (pairAck) {
      memcpy(dashMac, candMac, 6);
      prefs.putBytes("dash", dashMac, 6);
      prefs.putBool("paired", true);
      paired = true;
      pairAck = pairCandidate = false;
      view.message = "Paired!";
      editUntil = now + 1500;
      Serial.println("[KNOB] paired");
    }
  }

  // ---- STATUS from the dash
  if (st_new) {
    st_new = false;
    memcpy(&st, &st_buf, sizeof(st));
    st_at = now;
    // the dash forgot us or paired another knob: give it a couple of seconds (packets in flight
    // around pairing), then go back to "not paired"
    static int notMine = 0;
    notMine = memcmp(st.knobMac, myMac, 6) == 0 ? 0 : notMine + 1;
    if (notMine >= 10) { notMine = 0; forgetPairing(); }
  }

  // ---- find the dash: step through channels while we can't hear it
  bool haveDash = paired ? linked() : pairCandidate;
  if (KNOB_RADIO && !haveDash && now - hopAt > 450) {
    hopAt = now;
    channel = channel % 13 + 1;
    esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
  }

  // ---- knob button: short press = switch value, hold 5 s = forget pairing
  static unsigned long downAt = 0;
  static bool wasDown = false;
  bool down = digitalRead(PIN_BUTTON) == LOW;
  view.forgetIn = 0;
  if (down && !wasDown) downAt = now;
  if (down && paired && now - downAt > 1000) {
    int left = 5 - (int)((now - downAt) / 1000);
    if (left <= 0) { forgetPairing(); downAt = now + 600000UL; }
    else view.forgetIn = left;
  }
  if (!down && wasDown && now - downAt < 600) view.focus = view.focus == KF_SET ? KF_FAN : KF_SET;
  wasDown = down;

  // ---- turning
  int clicks = enc_takeClicks();
  if (clicks && linked()) {
    if (view.focus == KF_SET) {
      wantSet = constrain(view.setF + clicks, st.setMin, st.setMax);
      view.setF = wantSet;
      dirtySet = true;
    } else {
      int base = view.mode == 1 ? view.fanManual : view.fanOut;
      wantFan = constrain(base + clicks * 5, st.fanMin, 100);
      view.fanManual = wantFan;
      view.mode = 1;
      dirtyFan = true;
    }
    editUntil = now + 900;
  }
  if ((dirtySet || dirtyFan) && now - lastSend > 60) {   // don't flood the radio while spinning
    if (dirtySet) { sendCmd(LC_SET_F, wantSet); dirtySet = false; }
    if (dirtyFan) { sendCmd(LC_FAN, wantFan); dirtyFan = false; }
    lastSend = now;
  }
  static unsigned long pingAt = 0;
  if (paired && now - pingAt > 2000) { pingAt = now; sendCmd(LC_PING, 0); sendInfo(); }

  // ---- firmware update from the dash
  static bool wasUpdating = false;
  bool updating = updService(view);
  if (wasUpdating && !updating) view.message = nullptr;
  wasUpdating = updating;

  // ---- what to show
  if (view.message && now > editUntil && !updating) view.message = nullptr;
  view.paired = paired;
  view.linked = linked();
  if (view.linked && now > editUntil) {            // dash values, unless we just changed something
    view.mode = st.mode;
    view.setF = st.setF;
    view.fanManual = st.fanManual;
  }
  if (view.linked) {
    view.fanOut = st.fanOut;
    view.cabF = (st.flags & LK_F_CAB_OK) ? st.cabF10 / 10.0f : NAN;
    view.autoState = (st.flags & LK_F_WARMUP) ? 1 : (st.flags & LK_F_CAB_WARM) ? 2 : 0;
    view.setMin = st.setMin; view.setMax = st.setMax; view.fanMin = st.fanMin;
    view.bannerLvl = st.bannerLvl;
    memcpy(view.banner, st.banner, sizeof(view.banner));
    view.banner[sizeof(view.banner) - 1] = 0;
  }
  // keep the picture locked in place (same fix as the dash)
  static unsigned long syncAt = 0;
  if (panel && now - syncAt > 2000) { syncAt = now; esp_lcd_rgb_panel_restart(panel); }

  static unsigned long logAt = 0;
  if (now - logAt > 5000) {
    logAt = now;
    Serial.printf("[KNOB] %s, channel %d, %s, touch read errors %u\n", paired ? "paired" : "not paired", channel,
                  linked() ? "dash connected" : pairCandidate ? "dash found (pairing)" : "looking for dash",
                  (unsigned)touch_errors);
  }
  static unsigned long uiAt = 0;
  if (now - uiAt > 50) { uiAt = now; kui_update(view); }
  lv_timer_handler();
  delay(5);
}
