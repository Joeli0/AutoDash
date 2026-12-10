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

// Write one holding register (function 06). Waveshare boards: 0x4000 = device address.
static int mb_writeReg(uint8_t addr, uint16_t reg, uint16_t val) {
  uint8_t q[8] = { addr, 6, (uint8_t)(reg >> 8), (uint8_t)reg, (uint8_t)(val >> 8), (uint8_t)val };
  uint16_t c = mb_crc(q, 6); q[6] = c & 0xFF; q[7] = c >> 8;
  uint8_t r[32];
  int n = mb_exchange(q, 8, r, sizeof(r), 200);
  return n ? MB_OK : MB_TIMEOUT;          // some boards answer from the new address; the rescan confirms
}

// ---------------------------------------------------------------- temperature/humidity sensor
// SHT30 RS485 probe (Taidacent): holding registers 0 = temperature, 1 = humidity,
// 0x66 = its own address (write it with function 06 to move it). Negative temps are two's complement.
#define TH_REG_ADDR 0x66
// div: 10 or 100; 0 = decide from the humidity (more than 100.0 at /10 means it must be /100)
static bool th_convert(const uint16_t raw[2], uint8_t div, float& f, float& rh) {
  int d = div ? div : (raw[1] > 1000 ? 100 : 10);
  float c = (int16_t)raw[0] / (float)d;
  rh = raw[1] / (float)d;
  f = c * 9.0f / 5.0f + 32.0f;
  return c > -50 && c < 100 && rh >= 0 && rh <= 100.5f;
}

// ---------------------------------------------------------------- bus state
struct BusDev {
  uint8_t  addr;
  bool     ai, di, coils;        // what this board answered to
  bool     th;                   // temperature/humidity sensor
  uint16_t thv[2];
  uint16_t aiv[8];
  uint8_t  diBits, coilBits;
  uint8_t  fails;
};
static BusDev bus_dev[BUS_MAX_DEV];
static int    bus_devCount = 0;

enum BusReq { BUS_NONE, BUS_SCAN, BUS_TOGGLE, BUS_CLOSE, BUS_SETADDR };
static volatile BusReq bus_req = BUS_NONE;
static volatile int    bus_reqDev = 0, bus_reqCh = 0, bus_reqAddr = 0;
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
  lv_obj_t* thLbl[BUS_MAX_DEV][3];
} bui;

static void busStatus(const char* t, uint32_t color) {      // caller holds the lock
  lv_label_set_text(bui.status, t);
  lv_obj_set_style_text_color(bui.status, C(color), 0);
}

static void onBusScan(lv_event_t* e)  { bus_req = BUS_SCAN; }
static void onBusClose(lv_event_t* e) { bus_req = BUS_CLOSE; }
// ---- change-address popup
static struct { lv_obj_t* pop; lv_obj_t* val; int dev; int addr; } ba;
static bool busAddrUsed(int a) { for (int i = 0; i < bus_devCount; i++) if (bus_dev[i].addr == a) return true; return false; }
static void baShow() { char t[8]; snprintf(t, sizeof(t), "%d", ba.addr); lv_label_set_text(ba.val, t); }
static void baStep(lv_event_t* e) {
  int d = (int)(intptr_t)lv_event_get_user_data(e);
  int a = ba.addr;
  for (int i = 0; i < 247; i++) { a += d; if (a < 1) a = 247; if (a > 247) a = 1; if (!busAddrUsed(a)) break; }
  ba.addr = a; baShow();
}
static void baClose(lv_event_t* e) { if (ba.pop) { lv_obj_del(ba.pop); ba.pop = nullptr; } }
static void baSet(lv_event_t* e) {
  bus_reqDev = ba.dev; bus_reqAddr = ba.addr; bus_req = BUS_SETADDR;
  baClose(e);
}
static void onBusAddr(lv_event_t* e) {
  if (ba.pop) return;
  ba.dev = (int)(intptr_t)lv_event_get_user_data(e);
  ba.addr = bus_dev[ba.dev].addr;
  int a = ba.addr;
  for (int i = 0; i < 247; i++) { a = a % 247 + 1; if (!busAddrUsed(a)) break; }
  ba.addr = a;
  ba.pop = lv_obj_create(lv_layer_top());
  lv_obj_set_size(ba.pop, ui.W, ui.H);
  lv_obj_set_style_bg_color(ba.pop, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(ba.pop, LV_OPA_70, 0);
  lv_obj_set_style_border_width(ba.pop, 0, 0);
  lv_obj_set_style_radius(ba.pop, 0, 0);
  lv_obj_t* c = card(ba.pop);
  lv_obj_set_size(c, S(520), LV_SIZE_CONTENT);
  lv_obj_center(c);
  lv_obj_set_style_pad_row(c, S(12), 0);
  char t[96];
  snprintf(t, sizeof(t), "Change board address %d to:", bus_dev[ba.dev].addr);
  label(c, t, F_M, C_TEXT);
  lv_obj_t* r = row(c, S(16));
  lv_obj_set_size(r, lv_pct(100), S(70));
  button(r, LV_SYMBOL_MINUS, F_L, S(90), S(64), baStep, (void*)(intptr_t)-1);
  ba.val = label(r, "", F_XL, C_AMBER);
  lv_obj_set_flex_grow(ba.val, 1);
  lv_obj_set_style_text_align(ba.val, LV_TEXT_ALIGN_CENTER, 0);
  button(r, LV_SYMBOL_PLUS, F_L, S(90), S(64), baStep, (void*)(intptr_t)1);
  lv_obj_t* note = label(c, "Only one board may use an address. If two boards still share one, connect just the new board's A/B wires while you change it.", F_S, C_MUTED);
  lv_obj_set_width(note, lv_pct(100));
  lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
  lv_obj_t* r2 = row(c, S(12));
  lv_obj_set_size(r2, lv_pct(100), S(60));
  lv_obj_t* b1 = button(r2, "Set address", F_M, 10, S(60), baSet, NULL);  lv_obj_set_flex_grow(b1, 1);
  lv_obj_t* b2 = button(r2, "Cancel", F_M, 10, S(60), baClose, NULL);     lv_obj_set_flex_grow(b2, 1);
  baShow();
}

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
  memset(bui.thLbl, 0, sizeof(bui.thLbl));
  int cw = (ui.W - S(32) - S(48) - 7 * S(8)) / 8;
  for (int d = 0; d < bus_devCount; d++) {
    BusDev& v = bus_dev[d];
    lv_obj_t* c = card(bui.list);
    lv_obj_set_width(c, lv_pct(100));
    lv_obj_set_height(c, LV_SIZE_CONTENT);
    char t[96];
    if (v.th) snprintf(t, sizeof(t), "ADDRESS %d  -  temperature / humidity sensor%s", v.addr, v.addr == cfg.cabAddr ? " (cab)" : "");
    else snprintf(t, sizeof(t), "ADDRESS %d  -  %s%s%s", v.addr,
             v.ai ? "analog inputs  " : "", v.di ? "digital inputs  " : "", v.coils ? "relays" : "");
    lv_obj_t* hr = row(c, S(12));
    lv_obj_set_size(hr, lv_pct(100), S(48));
    lv_obj_t* cap = captionRow(hr, t);
    lv_obj_set_flex_grow(cap, 1);
    button(hr, "Change address", F_S, S(190), S(44), onBusAddr, (void*)(intptr_t)d);
    if (v.th) {
      lv_obj_t* r = row(c, S(8)); lv_obj_set_size(r, lv_pct(100), S(58));
      const char* n[3] = { "Temperature", "Humidity", "Raw registers" };
      for (int i = 0; i < 3; i++) bui.thLbl[d][i] = busCell(r, n[i], cw * 2 + S(8));
    }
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
      "- Boards and the cab sensor ship at address 1, 9600 baud. Only one device at address 1 at a time.", F_S, C_MUTED);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  }
}

// Show the latest readings (caller holds the lock).
static void busShowValues() {
  for (int d = 0; d < bus_devCount; d++) {
    BusDev& v = bus_dev[d];
    bool stale = v.fails >= 3;
    char t[24];
    if (v.th && bui.thLbl[d][0]) {
      float f, rh;
      bool ok = th_convert(v.thv, cfg.cabDiv, f, rh);
      if (stale) { setText(bui.thLbl[d][0], "--"); setText(bui.thLbl[d][1], "--"); setText(bui.thLbl[d][2], "--"); }
      else {
        if (ok) snprintf(t, sizeof(t), "%.1f°F", f); else strcpy(t, "out of range");
        setText(bui.thLbl[d][0], t);
        if (ok) snprintf(t, sizeof(t), "%.0f%%", rh); else strcpy(t, "--");
        setText(bui.thLbl[d][1], t);
        snprintf(t, sizeof(t), "%u  /  %u", v.thv[0], v.thv[1]);
        setText(bui.thLbl[d][2], t);
      }
    }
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
  lv_obj_add_flag(bui.list, LV_OBJ_FLAG_CLICKABLE);             // so a drag anywhere on the list scrolls it
  lv_obj_set_scroll_dir(bui.list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(bui.list, LV_SCROLLBAR_MODE_ON);    // shows there's more below
  lv_obj_set_style_pad_right(bui.list, S(10), 0);
  lv_obj_set_style_pad_bottom(bui.list, S(20), 0);
  lv_obj_set_style_bg_color(bui.list, C(C_MUTED), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(bui.list, LV_OPA_70, LV_PART_SCROLLBAR);
  lv_obj_set_style_width(bui.list, S(6), LV_PART_SCROLLBAR);
}

// ---------------------------------------------------------------- scan + poll (main loop)
static bool busProbe(uint8_t a) {                           // any reply, even an error, means a board is there
  uint16_t v[8];
  int r = mb_read(a, 4, 0, 1, v, 60);
  if (r == MB_TIMEOUT) r = mb_read(a, 1, 0, 1, v, 60);
  if (r == MB_TIMEOUT) r = mb_read(a, 3, 0, 1, v, 60);      // sensors that only answer holding registers
  return r == MB_OK || r == MB_EXCEPTION;
}
// The temp/humidity probe reports its own address in register 0x66.
static bool busIsTh(uint8_t a) {
  uint16_t v[2];
  return mb_read(a, 3, TH_REG_ADDR, 1, v, 80) == MB_OK && v[0] == a;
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
      d.th = busIsTh(a);
      if (d.th) {
        if (mb_read(a, 3, 0, 2, d.thv) != MB_OK) d.fails = 1;
        Serial.printf("[BUS] address %d: temp/humidity sensor, raw %u %u (rx %d tx %d)\n", a, d.thv[0], d.thv[1], bus_rx, bus_tx);
        continue;
      }
      d.ai    = mb_read(a, 4, 0, 8, v) == MB_OK;
      d.di    = mb_read(a, 2, 0, 8, v) == MB_OK;
      d.coils = mb_read(a, 1, 0, 8, v) == MB_OK;
      if (!d.ai && !d.di && !d.coils && mb_read(a, 3, 0, 2, d.thv) == MB_OK) {   // answers only holding registers:
        d.th = true;                                                          // treat it as the temp/humidity sensor
        uint16_t r66 = 0;
        int rr = mb_read(a, 3, TH_REG_ADDR, 1, &r66, 80);
        Serial.printf("[BUS] address %d: holding registers only, raw %u %u, reg 0x66 = %u (%d)\n", a, d.thv[0], d.thv[1], r66, rr);
        continue;
      }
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
    if (d.th) {                                             // slow little sensor: quiet bus first, longer wait, one retry
      delay(30);
      int r = mb_read(d.addr, 3, 0, 2, d.thv, 400);
      if (r != MB_OK) { delay(50); r = mb_read(d.addr, 3, 0, 2, d.thv, 400); }
      if (r != MB_OK) { ok = false; Serial.printf("[BUS] sensor %d no answer (%d)\n", d.addr, r); }
      delay(30);
    }
    if (d.ai)    { if (mb_read(d.addr, 4, 0, 8, d.aiv) != MB_OK) ok = false; }
    if (d.di)    { if (mb_read(d.addr, 2, 0, 8, v) == MB_OK) d.diBits = v[0]; else ok = false; }
    if (d.coils) { if (mb_read(d.addr, 1, 0, 8, v) == MB_OK) d.coilBits = v[0]; else ok = false; }
    d.fails = ok ? 0 : (d.fails < 255 ? d.fails + 1 : 255);
  }
  DASH_LOCK();
  busShowValues();
  bool lost = false;
  for (int i = 0; i < bus_devCount; i++) lost |= bus_dev[i].fails >= 3;
  if (lost) {
    char t[96]; int n = 0;
    n += snprintf(t, sizeof(t), "Stopped answering:");
    for (int i = 0; i < bus_devCount && n < (int)sizeof(t) - 6; i++) if (bus_dev[i].fails >= 3) n += snprintf(t + n, sizeof(t) - n, " %d", bus_dev[i].addr);
    snprintf(t + n, sizeof(t) - n, " (shown as --)");
    busStatus(t, C_AMBER);
  }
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
  if (r == BUS_SETADDR && bus_reqDev < bus_devCount) {
    uint8_t from = bus_dev[bus_reqDev].addr;
    int to = bus_reqAddr;
    mb_writeReg(from, bus_dev[bus_reqDev].th ? TH_REG_ADDR : 0x4000, (uint16_t)to);   // sensor vs Waveshare board
    Serial.printf("[BUS] address %d -> %d\n", from, to);
    delay(300);
    busDoScan();                                            // shows whether it took
    DASH_LOCK();
    char t[96];
    bool ok = false;
    for (int i = 0; i < bus_devCount; i++) if (bus_dev[i].addr == to) ok = true;
    snprintf(t, sizeof(t), ok ? "Now at address %d. Update web setup if it was in use." : "Address %d didn't show up - try power-cycling the board, then Scan.", to);
    busStatus(t, ok ? C_GREEN : C_AMBER);
    DASH_UNLOCK();
    bus_lastPoll = 0;
  }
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
