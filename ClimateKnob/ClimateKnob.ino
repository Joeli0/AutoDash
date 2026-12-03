/*
  AUTO DASH - CLIMATE KNOB
  Board: Makerfabs MaTouch ESP32-S3 Rotary IPS Display with Touch 2.1" (ST7701, 480x480)

  A wireless remote for the dash's climate controls (ESP-NOW, no router needed).
   - Turn the knob: set temperature (or blower speed)
   - Press the knob: switch between set temperature and blower
   - Tap a mode button: Off / Manual / Auto / Defrost
   - Hold the knob 5 s: forget pairing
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
#include <Preferences.h>
#include <lvgl.h>
#include <Arduino_GFX_Library.h>
#include "autodash_link.h"
#include "knob_ui.h"

#define KNOB_VERSION "0.1.1"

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

Arduino_DataBus* bus = new Arduino_SWSPI(GFX_NOT_DEFINED /* DC */, 1 /* CS */, 46 /* SCK */, 0 /* SDA */, GFX_NOT_DEFINED /* MISO */);
Arduino_ESP32RGBPanel* rgbpanel = new Arduino_ESP32RGBPanel(
    2 /* DE */, 42 /* VSYNC */, 3 /* HSYNC */, 45 /* PCLK */,
    11 /* R0 */, 15 /* R1 */, 12 /* R2 */, 16 /* R3 */, 21 /* R4 */,
    39 /* G0 */, 7 /* G1 */, 47 /* G2 */, 8 /* G3 */, 48 /* G4 */, 9 /* G5 */,
    4 /* B0 */, 41 /* B1 */, 5 /* B2 */, 40 /* B3 */, 6 /* B4 */,
    1 /* hsync_polarity */, 10 /* hsync_front_porch */, 8 /* hsync_pulse_width */, 50 /* hsync_back_porch */,
    1 /* vsync_polarity */, 10 /* vsync_front_porch */, 8 /* vsync_pulse_width */, 20 /* vsync_back_porch */,
    0 /* pclk_active_neg */, 12000000 /* pixel clock: kept low so Wi-Fi doesn't upset the picture */);
Arduino_RGB_Display* gfx = new Arduino_RGB_Display(
    480, 480, rgbpanel, 0 /* rotation */, true /* auto_flush */,
    bus, GFX_NOT_DEFINED /* RST */, st7701_type5_init_operations, sizeof(st7701_type5_init_operations));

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
static bool touch_read(int& x, int& y) {
  uint8_t d[7];
  Wire.beginTransmission(TOUCH_ADDR);
  Wire.write(0x02);
  if (Wire.endTransmission(true)) return false;
  if (Wire.requestFrom((uint8_t)TOUCH_ADDR, (uint8_t)7) != 7) return false;
  for (int i = 0; i < 7; i++) d[i] = Wire.read();
  if ((d[1] >> 6) != 2) return false;            // 2 = finger on the screen
  x = d[2] | ((d[1] & 0x0F) << 8);
  y = d[4] | ((d[3] & 0x0F) << 8);
  return x < 480 && y < 480;
}

// ---------------------------------------------------------------- LVGL glue
static void lv_flush(lv_disp_drv_t* drv, const lv_area_t* a, lv_color_t* px) {
  gfx->draw16bitRGBBitmap(a->x1, a->y1, (uint16_t*)px, a->x2 - a->x1 + 1, a->y2 - a->y1 + 1);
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
  } else if (link_ok(d, len, LK_PAIR_ACK, sizeof(LinkHdr))) {
    if (!paired && memcmp(info->src_addr, candMac, 6) == 0 && ((const LinkHdr*)d)->key == myKey) pairAck = true;
  }
}

static void sendCmd(uint8_t what, int value) {
  if (!paired) return;
  LinkCmd c;
  link_hdr(c.h, LK_CMD, seq++, myKey);
  c.what = what;
  c.value = value;
  esp_now_send(dashMac, (uint8_t*)&c, sizeof(c));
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

  // display
  if (!gfx->begin()) Serial.println("[KNOB] display start failed");
  // same panel direction / colour order as Makerfabs' own firmware
  bus->beginWrite();
  bus->writeCommand(0xFF); bus->write(0x77); bus->write(0x01); bus->write(0x00); bus->write(0x00); bus->write(0x10);
  bus->writeCommand(0xC7); bus->write(0x00);
  bus->writeCommand(0xFF); bus->write(0x77); bus->write(0x01); bus->write(0x00); bus->write(0x00); bus->write(0x00);
  bus->writeCommand(0x36); bus->write(PANEL_MADCTL);
  bus->endWrite();
  gfx->fillScreen(0x0000);
  digitalWrite(PIN_BL, HIGH);

  // LVGL
  lv_init();
  static lv_disp_draw_buf_t db;
  size_t n = 480 * 48;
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

  // pairing memory
  prefs.begin("knob", false);
  paired = prefs.getBool("paired", false);
  prefs.getBytes("dash", dashMac, 6);
  myKey = prefs.getUInt("key", 0);
  if (!myKey) { myKey = esp_random() | 1; prefs.putUInt("key", myKey); }

  // radio: ESP-NOW only, no router
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
  esp_read_mac(myMac, ESP_MAC_WIFI_STA);        // this knob's radio address (read straight from the chip)
  if (esp_now_init() != ESP_OK) Serial.println("[KNOB] ESP-NOW start failed");
  esp_now_register_recv_cb(onRecv);
  if (paired) addPeer(dashMac);
  Serial.printf("[KNOB] v%s  %02X:%02X:%02X:%02X:%02X:%02X  %s\n", KNOB_VERSION,
                myMac[0], myMac[1], myMac[2], myMac[3], myMac[4], myMac[5], paired ? "paired" : "not paired");
}

void loop() {
  static unsigned long lastTick = millis();
  unsigned long now = millis();
  lv_tick_inc(now - lastTick);
  lastTick = now;

  // ---- pairing
  if (!paired && pairCandidate) {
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
  if (!haveDash && now - hopAt > 450) {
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
  if (paired && now - pingAt > 2000) { pingAt = now; sendCmd(LC_PING, 0); }

  // ---- what to show
  if (view.message && now > editUntil) view.message = nullptr;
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
    view.setMin = st.setMin; view.setMax = st.setMax; view.fanMin = st.fanMin;
    view.bannerLvl = st.bannerLvl;
    memcpy(view.banner, st.banner, sizeof(view.banner));
    view.banner[sizeof(view.banner) - 1] = 0;
  }
  static unsigned long logAt = 0;
  if (now - logAt > 5000) {
    logAt = now;
    Serial.printf("[KNOB] %s, channel %d, %s\n", paired ? "paired" : "not paired", channel,
                  linked() ? "dash connected" : pairCandidate ? "dash found (pairing)" : "looking for dash");
  }
  static unsigned long uiAt = 0;
  if (now - uiAt > 50) { uiAt = now; kui_update(view); }
  lv_timer_handler();
  delay(5);
}
