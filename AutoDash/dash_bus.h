/*
  AUTO DASH - RS485 / Modbus RTU bus test.

  Settings > Bus test opens a full-screen page that:
   - scans addresses 1..32 for Modbus boards (and tries the A/B data pins both
     ways round inside the chip, in case the board's TX/RX labels are swapped)
   - shows every board it finds with its raw readings, twice a second
       analog inputs  -> AI1..AI8 raw values (mV on the (B) version, uA on the current version)
       digital inputs -> DI1..DI8 on/off
       relays         -> tap a relay to click it on/off (only while the engine is off)

  This is a wiring check only. Real sensor mapping comes in v0.5.
  Port: UART1 on GPIO43/44 (the board's RS485 terminal), 9600 8N1 - the
  Waveshare Modbus boards' factory setting. Direction switching is automatic.
*/
#pragma once
#include "dash_ui.h"

#define BUS_BAUD      9600
#define BUS_MAX_ADDR  32
#define BUS_MAX_DEV   8

// ---------------------------------------------------------------- Modbus RTU master
enum { MB_OK = 0, MB_TIMEOUT = -1, MB_BADCRC = -2, MB_EXCEPTION = -3 };

static uint16_t mb_crc(const uint8_t* b, int n) {
  uint16_t c = 0xFFFF;
  for (int i = 0; i < n; i++) {
    c ^= b[i];
    for (int j = 0; j < 8; j++) c = (c & 1) ? (c >> 1) ^ 0xA001 : (c >> 1);
  }
  return c;
}

#ifndef DASH_HOST_TEST
static int bus_rx = 43, bus_tx = 44;
static bool bus_portOn = false;

static void mb_open(int rx, int tx) {
  if (bus_portOn) Serial1.end();
  bus_rx = rx; bus_tx = tx;
  Serial1.begin(BUS_BAUD, SERIAL_8N1, rx, tx);
  bus_portOn = true;
}

// Send one request and collect the reply. Returns bytes received.
static int mb_exchange(const uint8_t* req, int len, uint8_t* resp, int maxLen, uint16_t timeoutMs) {
  while (Serial1.available()) Serial1.read();         // drop leftovers
  Serial1.write(req, len);
  Serial1.flush();
  int n = 0;
  unsigned long start = millis(), lastByte = 0;
  while (true) {
    while (Serial1.available() && n < maxLen) { resp[n++] = Serial1.read(); lastByte = millis(); }
    if (n && millis() - lastByte > 6) break;            // gap after the frame = done
    if (millis() - start > timeoutMs) break;
    delay(1);
  }
  return n;
}
#else
int mb_exchange(const uint8_t* req, int len, uint8_t* resp, int maxLen, uint16_t timeoutMs);   // host test stub
static int bus_rx = 43, bus_tx = 44;
static void mb_open(int rx, int tx) { bus_rx = rx; bus_tx = tx; }
#endif

// Read coils (1), discrete inputs (2), holding (3) or input (4) registers.
// Bits come back packed in out[0]; registers one per out[] entry.
static int mb_read(uint8_t addr, uint8_t fn, uint16_t start, uint16_t count, uint16_t* out, uint16_t timeoutMs = 120) {
  uint8_t q[8] = { addr, fn, (uint8_t)(start >> 8), (uint8_t)start, (uint8_t)(count >> 8), (uint8_t)count };
  uint16_t c = mb_crc(q, 6); q[6] = c & 0xFF; q[7] = c >> 8;
  uint8_t r[64];
  int n = mb_exchange(q, 8, r, sizeof(r), timeoutMs);
  if (n == 0) return MB_TIMEOUT;
  // find the reply in what came back (skips an echo of our own request, if any)
  for (int off = 0; off + 5 <= n; off++) {
    if (r[off] != addr) continue;
    if (r[off + 1] == (fn | 0x80) && mb_crc(r + off, 3) == (r[off + 3] | (r[off + 4] << 8))) return MB_EXCEPTION;
    if (r[off + 1] != fn) continue;
    int bc = r[off + 2], total = 3 + bc + 2;
    if (off + total > n) continue;
    if (mb_crc(r + off, 3 + bc) != (r[off + 3 + bc] | (r[off + 4 + bc] << 8))) continue;
    const uint8_t* d = r + off + 3;
    if (fn <= 2) out[0] = bc ? d[0] : 0;
    else for (int i = 0; i < count && i * 2 + 1 < bc; i++) out[i] = (d[i * 2] << 8) | d[i * 2 + 1];
    return MB_OK;
  }
  return MB_BADCRC;
}

static int mb_writeCoil(uint8_t addr, uint16_t coil, bool on) {
  uint8_t q[8] = { addr, 5, (uint8_t)(coil >> 8), (uint8_t)coil, (uint8_t)(on ? 0xFF : 0), 0 };
  uint16_t c = mb_crc(q, 6); q[6] = c & 0xFF; q[7] = c >> 8;
  uint8_t r[32];
  int n = mb_exchange(q, 8, r, sizeof(r), 150);
  for (int off = 0; off + 8 <= n; off++)
    if (memcmp(r + off, q, 8) == 0) return MB_OK;        // the board answers with a copy of the request
  return n ? MB_BADCRC : MB_TIMEOUT;
}

// ---------------------------------------------------------------- bus state
struct BusDev {
  uint8_t  addr;
  bool     ai, di, coils;        // what this board answered to
  uint16_t aiv[8];
  uint8_t  diBits, coilBits;
  uint8_t  fails;
};
static BusDev bus_dev[BUS_MAX_DEV];
static int    bus_devCount = 0;

enum BusReq { BUS_NONE, BUS_SCAN, BUS_TOGGLE, BUS_CLOSE };
static volatile BusReq bus_req = BUS_NONE;
static volatile int    bus_reqDev = 0, bus_reqCh = 0;
static bool            bus_open = false;
static bool            bus_scanned = false;
static unsigned long   bus_lastPoll = 0;
void (*dash_onBusClosed)() = nullptr;                      // set by the sketch: give the bus back to the IO layer

// ---------------------------------------------------------------- screen
static struct {
  lv_obj_t* scr;
  lv_obj_t* status;
  lv_obj_t* list;
  lv_obj_t* scanBtn;
  lv_obj_t* aiLbl[BUS_MAX_DEV][8];
  lv_obj_t* diLbl[BUS_MAX_DEV][8];
  lv_obj_t* coilBtn[BUS_MAX_DEV][8];
} bui;

static void busStatus(const char* t, uint32_t color) {      // caller holds the lock
  lv_label_set_text(bui.status, t);
  lv_obj_set_style_text_color(bui.status, C(color), 0);
}

static void onBusScan(lv_event_t* e)  { bus_req = BUS_SCAN; }
static void onBusClose(lv_event_t* e) { bus_req = BUS_CLOSE; }
static void onBusCoil(lv_event_t* e) {
  intptr_t v = (intptr_t)lv_event_get_user_data(e);
  if (ui_running && !dash_simulation) { busStatus("Stop the engine to click relays from here.", C_AMBER); return; }
  bus_reqDev = v >> 4; bus_reqCh = v & 15; bus_req = BUS_TOGGLE;
}

static lv_obj_t* busCell(lv_obj_t* parent, const char* name, int w) {
  lv_obj_t* b = box(parent);
  lv_obj_set_size(b, w, S(58));
  lv_obj_set_style_bg_color(b, C(C_BG), 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(b, S(8), 0);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  label(b, name, F_S, C_MUTED);
  return label(b, "--", F_M, C_TEXT);
}

// Rebuild the device list after a scan (caller holds the lock).
static void busBuildList() {
  lv_obj_clean(bui.list);
  memset(bui.aiLbl, 0, sizeof(bui.aiLbl));
  memset(bui.diLbl, 0, sizeof(bui.diLbl));
  memset(bui.coilBtn, 0, sizeof(bui.coilBtn));
  int cw = (ui.W - S(32) - S(48) - 7 * S(8)) / 8;
  for (int d = 0; d < bus_devCount; d++) {
    BusDev& v = bus_dev[d];
    lv_obj_t* c = card(bui.list);
    lv_obj_set_width(c, lv_pct(100));
    lv_obj_set_height(c, LV_SIZE_CONTENT);
    char t[96];
    snprintf(t, sizeof(t), "ADDRESS %d  -  %s%s%s", v.addr,
             v.ai ? "analog inputs  " : "", v.di ? "digital inputs  " : "", v.coils ? "relays" : "");
    captionRow(c, t);
    if (v.ai) {
      lv_obj_t* r = row(c, S(8)); lv_obj_set_size(r, lv_pct(100), S(58));
      for (int i = 0; i < 8; i++) { char n[8]; snprintf(n, sizeof(n), "AI%d", i + 1); bui.aiLbl[d][i] = busCell(r, n, cw); }
    }
    if (v.di) {
      lv_obj_t* r = row(c, S(8)); lv_obj_set_size(r, lv_pct(100), S(58));
      for (int i = 0; i < 8; i++) { char n[8]; snprintf(n, sizeof(n), "DI%d", i + 1); bui.diLbl[d][i] = busCell(r, n, cw); }
    }
    if (v.coils) {
      lv_obj_t* r = row(c, S(8)); lv_obj_set_size(r, lv_pct(100), S(58));
      for (int i = 0; i < 8; i++) {
        char n[12]; snprintf(n, sizeof(n), "Relay %d", i + 1);
        bui.coilBtn[d][i] = button(r, n, F_S, cw, S(58), onBusCoil, (void*)(intptr_t)((d << 4) | i));
      }
    }
  }
  if (bus_devCount == 0) {
    lv_obj_t* c = card(bui.list);
    lv_obj_set_width(c, lv_pct(100));
    lv_obj_set_height(c, LV_SIZE_CONTENT);
    lv_obj_t* l = label(c,
      "No boards answered.\n"
      "- Check A goes to A+ and B goes to B-. If unsure, swap the two wires and scan again.\n"
      "- Both boards need power, and their grounds (-) joined.\n"
      "- Boards ship at address 1, 9600 baud. Only one board at address 1 at a time.", F_S, C_MUTED);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  }
}

// Show the latest readings (caller holds the lock).
static void busShowValues() {
  for (int d = 0; d < bus_devCount; d++) {
    BusDev& v = bus_dev[d];
    bool stale = v.fails >= 3;
    char t[16];
    for (int i = 0; i < 8; i++) {
      if (bui.aiLbl[d][i]) { if (stale) strcpy(t, "--"); else snprintf(t, sizeof(t), "%u", v.aiv[i]); setText(bui.aiLbl[d][i], t); }
      if (bui.diLbl[d][i]) {
        bool on = (v.diBits >> i) & 1;
        setText(bui.diLbl[d][i], stale ? "--" : (on ? "ON" : "off"));
        lv_obj_set_style_text_color(bui.diLbl[d][i], C(!stale && on ? C_GREEN : C_TEXT), 0);
      }
      if (bui.coilBtn[d][i]) {
        bool on = !stale && ((v.coilBits >> i) & 1);
        styleBtn(bui.coilBtn[d][i], on ? C_GREEN : C_BTN, on ? 0x0B0D10 : C_TEXT, !on);
      }
    }
  }
}

static void busBuildScreen() {                              // caller holds the lock
  bui.scr = lv_obj_create(lv_layer_top());
  lv_obj_set_size(bui.scr, ui.W, ui.H);
  lv_obj_set_style_bg_color(bui.scr, C(C_BG), 0);
  lv_obj_set_style_bg_opa(bui.scr, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(bui.scr, 0, 0);
  lv_obj_set_style_radius(bui.scr, 0, 0);
  lv_obj_set_style_pad_all(bui.scr, S(16), 0);
  lv_obj_set_style_pad_row(bui.scr, S(10), 0);
  lv_obj_set_flex_flow(bui.scr, LV_FLEX_FLOW_COLUMN);

  lv_obj_t* top = row(bui.scr, S(12));
  lv_obj_set_size(top, lv_pct(100), S(56));
  lv_obj_t* title = label(top, "RS485 bus test", F_L, C_TEXT);
  lv_obj_set_flex_grow(title, 1);
  bui.scanBtn = button(top, LV_SYMBOL_REFRESH " Scan", F_M, S(150), S(56), onBusScan, NULL);
  button(top, LV_SYMBOL_CLOSE " Close", F_M, S(150), S(56), onBusClose, NULL);

  bui.status = label(bui.scr, "", F_S, C_MUTED);
  lv_obj_set_width(bui.status, lv_pct(100));
  lv_label_set_long_mode(bui.status, LV_LABEL_LONG_WRAP);

  bui.list = box(bui.scr);
  lv_obj_set_width(bui.list, lv_pct(100));
  lv_obj_set_flex_grow(bui.list, 1);
  lv_obj_set_flex_flow(bui.list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(bui.list, S(10), 0);
  lv_obj_add_flag(bui.list, LV_OBJ_FLAG_SCROLLABLE);
}

// ---------------------------------------------------------------- scan + poll (main loop)
static bool busProbe(uint8_t a) {                           // any reply, even an error, means a board is there
  uint16_t v[8];
  int r = mb_read(a, 4, 0, 1, v, 60);
  if (r == MB_TIMEOUT) r = mb_read(a, 1, 0, 1, v, 60);
  return r == MB_OK || r == MB_EXCEPTION;
}

static void busDoScan() {
  DASH_LOCK();
  busStatus("Scanning addresses 1-32...", C_BLUE);
  lv_label_set_text(lv_obj_get_child(bui.scanBtn, 0), "Scanning");
  DASH_UNLOCK();

  bus_devCount = 0;
  const int pins[2][2] = { { 43, 44 }, { 44, 43 } };
  for (int p = 0; p < 2 && bus_devCount == 0; p++) {
    mb_open(pins[p][0], pins[p][1]);
    delay(20);
    for (int a = 1; a <= BUS_MAX_ADDR && bus_devCount < BUS_MAX_DEV; a++) {
      if (!busProbe(a)) continue;
      BusDev& d = bus_dev[bus_devCount++];
      memset(&d, 0, sizeof(d));
      d.addr = a;
      uint16_t v[8];
      d.ai    = mb_read(a, 4, 0, 8, v) == MB_OK;
      d.di    = mb_read(a, 2, 0, 8, v) == MB_OK;
      d.coils = mb_read(a, 1, 0, 8, v) == MB_OK;
      Serial.printf("[BUS] address %d: ai=%d di=%d relays=%d (rx %d tx %d)\n", a, d.ai, d.di, d.coils, bus_rx, bus_tx);
    }
  }
  if (bus_devCount == 0) mb_open(cfg.busSwap ? 44 : 43, cfg.busSwap ? 43 : 44);
#ifndef DASH_HOST_TEST
  else if ((bus_rx == 44) != cfg.busSwap) {               // remember which way round the data pins worked
    Config n = cfg;
    n.busSwap = bus_rx == 44;
    if (cfg_save(n)) cfg = n;
    Serial.printf("[BUS] data pins %s - saved\n", cfg.busSwap ? "swapped" : "normal");
  }
#endif
  bus_scanned = true;

  DASH_LOCK();
  busBuildList();
  char t[96];
  if (bus_devCount) snprintf(t, sizeof(t), "Found %d board%s. Readings update twice a second.", bus_devCount, bus_devCount > 1 ? "s" : "");
  else snprintf(t, sizeof(t), "Nothing found.");
  busStatus(t, bus_devCount ? C_GREEN : C_RED);
  lv_label_set_text(lv_obj_get_child(bui.scanBtn, 0), LV_SYMBOL_REFRESH " Scan");
  DASH_UNLOCK();
}

static void busPoll() {
  for (int i = 0; i < bus_devCount; i++) {
    BusDev& d = bus_dev[i];
    bool ok = true;
    uint16_t v[8];
    if (d.ai)    { if (mb_read(d.addr, 4, 0, 8, d.aiv) != MB_OK) ok = false; }
    if (d.di)    { if (mb_read(d.addr, 2, 0, 8, v) == MB_OK) d.diBits = v[0]; else ok = false; }
    if (d.coils) { if (mb_read(d.addr, 1, 0, 8, v) == MB_OK) d.coilBits = v[0]; else ok = false; }
    d.fails = ok ? 0 : (d.fails < 255 ? d.fails + 1 : 255);
  }
  DASH_LOCK();
  busShowValues();
  bool lost = false;
  for (int i = 0; i < bus_devCount; i++) lost |= bus_dev[i].fails >= 3;
  if (lost) busStatus("A board stopped answering (shown as --). Check its wiring and power.", C_AMBER);
  DASH_UNLOCK();
}

// Opened from Settings > Bus test (runs in the LVGL task, lock already held).
static void dash_busOpenNow() {
  if (bus_open) return;
  busBuildScreen();
  busStatus("Tap Scan to look for boards.", C_MUTED);
  bus_open = true;
  bus_scanned = false;
  bus_req = BUS_SCAN;                                       // scan straight away
}

// Call from loop().
void dash_bus_loop() {
  if (!bus_open) return;
  BusReq r = bus_req;
  bus_req = BUS_NONE;
  if (r == BUS_CLOSE) {
    for (int i = 0; i < bus_devCount; i++) {               // leave no relay on that was clicked here
      if (!bus_dev[i].coils) continue;
      uint16_t v[1];
      uint8_t bits = mb_read(bus_dev[i].addr, 1, 0, 8, v) == MB_OK ? v[0] : 0xFF;
      for (int ch = 0; ch < 8; ch++) if ((bits >> ch) & 1) mb_writeCoil(bus_dev[i].addr, ch, false);
    }
    DASH_LOCK();
    lv_obj_del(bui.scr);
    bui.scr = nullptr;
    DASH_UNLOCK();
    bus_open = false;
    if (dash_onBusClosed) dash_onBusClosed();
    return;
  }
  if (r == BUS_SCAN) { busDoScan(); bus_lastPoll = 0; }
  if (r == BUS_TOGGLE && bus_reqDev < bus_devCount) {
    BusDev& d = bus_dev[bus_reqDev];
    bool on = !((d.coilBits >> bus_reqCh) & 1);
    int res = mb_writeCoil(d.addr, bus_reqCh, on);
    if (res == MB_OK) d.coilBits = on ? (d.coilBits | (1 << bus_reqCh)) : (d.coilBits & ~(1 << bus_reqCh));
    Serial.printf("[BUS] address %d relay %d -> %s (%d)\n", d.addr, bus_reqCh + 1, on ? "on" : "off", res);
    bus_lastPoll = 0;
  }
  if (bus_scanned && bus_devCount && millis() - bus_lastPoll >= 500) { bus_lastPoll = millis(); busPoll(); }
}
