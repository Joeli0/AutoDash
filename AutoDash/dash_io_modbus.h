/*
  AUTO DASH - real inputs and outputs over the RS485 Modbus boards.

  What reads what is set in web setup > Inputs & outputs (cfg.in / cfg.indIn / cfg.swOut).
   - gauges      : analog board channels (mV), turned into psi / F / V / % by each input's calibration
   - indicators  : digital inputs (relay board DI1-8), optionally inverted
   - switch tiles: relays (relay board coils 1-8)
   - cab temp    : SHT30 RS485 temperature/humidity probe (cfg.cabAddr), read once a second

  The bus is shared one request at a time. io_service() is called every pass of
  loop() and does at most one short Modbus exchange per call, so the screen and
  web page stay responsive. Relay changes go out first; readings fill in between.

  "Demo data" (cfg.demo) shows made-up readings on the dash and leaves the relays
  alone, but the real channels are still read so you can calibrate on the web page.
*/
#pragma once
#include "dash_bus.h"

#define IO_STALE_MS   1500     // a board that hasn't answered for this long = its readings are lost
#define IO_REFRESH_MS 3000     // re-send each relay state this often (in case a board restarted)
#define IO_GAP_MS     12       // quiet time between exchanges
#define IO_CAB_MS     1000     // cab sensor read interval
#define IO_CAB_STALE  5000     // no cab reading for this long = cab temp unknown

// ---------------------------------------------------------------- live values (also shown on the web page)
struct IoLive {
  float mv[IN_COUNT], ohm[IN_COUNT], val[IN_COUNT];
  bool  ok[IN_COUNT];
  bool  ind[6], indOk[6];
  bool  allOk;
  float cabF, cabRh;
  float refMv;                  // measured sensor 5V supply (NAN = not monitored / no reading)
  uint16_t cabRaw[2];
  bool  cabOk;
};
static IoLive io_live;

struct IoDev {
  uint8_t addr;
  bool needAi, needDi, needTh;
  uint16_t th[2];
  unsigned long thAt;
  uint16_t ai[8];
  uint8_t di;
  unsigned long aiAt, diAt;     // when last read OK (0 = never)
};
#define IO_MAX_DEV 8
static IoDev  io_dev[IO_MAX_DEV];
static int    io_devN = 0;
static int    io_next = 0;                 // round-robin over reads
static uint8_t io_swSent[8];               // 0 off, 1 on, 255 unknown
static unsigned long io_swAt[8];
static int    io_refreshNext = 0;
static unsigned long io_lastXfer = 0;

static IoDev* io_find(uint8_t addr) {
  for (int i = 0; i < io_devN; i++) if (io_dev[i].addr == addr) return &io_dev[i];
  return nullptr;
}
static IoDev* io_add(uint8_t addr) {
  IoDev* d = io_find(addr);
  if (d || io_devN >= IO_MAX_DEV) return d;
  d = &io_dev[io_devN++];
  memset(d, 0, sizeof(*d));
  d->addr = addr;
  return d;
}

// Rebuild the read list from cfg. Call at start-up and whenever settings change.
void io_rebuild() {
  io_devN = 0;
  for (int i = 0; i < IN_COUNT; i++) if (cfg.in[i].addr) io_add(cfg.in[i].addr)->needAi = true;
  for (int i = 0; i < 6; i++) if (cfg.indIn[i].addr) { IoDev* d = io_add(cfg.indIn[i].addr); if (d) d->needDi = true; }
  if (cfg.cabAddr) { IoDev* d = io_add(cfg.cabAddr); if (d) d->needTh = true; }
  if (cfg.ref5v.addr) { IoDev* d = io_add(cfg.ref5v.addr); if (d) d->needAi = true; }
  for (int i = 0; i < 8; i++) { io_swSent[i] = 255; io_swAt[i] = millis() - 60000UL; }   // "never tried": send right away
  memset(&io_live, 0, sizeof(io_live));
  for (int i = 0; i < IN_COUNT; i++) io_live.val[i] = io_live.mv[i] = io_live.ohm[i] = NAN;
  io_live.cabF = io_live.cabRh = io_live.refMv = NAN;
  dash_simulation = cfg.demo;
  mb_open(cfg.busSwap ? 44 : 43, cfg.busSwap ? 43 : 44);
  Serial.printf("[IO] %s, %d board(s) to read\n", cfg.demo ? "demo data on dash" : "live sensors", io_devN);
}

void io_setup() { io_rebuild(); }

// ---------------------------------------------------------------- conversions
// Pull-up supply for resistive senders: the measured 5V rail if it's monitored, else the set value.
static float io_supplyMv(const InputCfg& x) {
  return (cfg.ref5vFix && !isnan(io_live.refMv)) ? io_live.refMv : x.supplyMv;
}
static float io_convert(const InputCfg& x, float mv, float& ohmOut) {
  ohmOut = NAN;
  if (x.faultLowMv > 0 && mv < x.faultLowMv) return NAN;
  if (x.faultHighMv > 0 && mv > x.faultHighMv) return NAN;
  if (x.kind == SK_LINEAR) return x.val1 + (mv - x.mv1) * (x.val2 - x.val1) / (x.mv2 - x.mv1);
  // resistive: sender to ground, pull-up to the supply. V = S * R / (R + Rp)  ->  R = Rp * V / (S - V)
  float sup = io_supplyMv(x);
  if (mv >= sup - 1) return NAN;                            // open circuit
  float r = x.pullup * mv / (sup - mv);
  ohmOut = r;
  if (r <= x.ohm[0]) return x.val[0];
  for (int k = 1; k < x.points; k++)
    if (r <= x.ohm[k]) return x.val[k - 1] + (r - x.ohm[k - 1]) * (x.val[k] - x.val[k - 1]) / (x.ohm[k] - x.ohm[k - 1]);
  return x.val[x.points - 1];
}

// Work out io_live from the latest board readings.
static void io_compute() {
  unsigned long now = millis();
  bool allOk = io_devN > 0;
  for (int i = 0; i < io_devN; i++) {
    IoDev& d = io_dev[i];
    if (d.needAi && (!d.aiAt || now - d.aiAt > IO_STALE_MS)) allOk = false;
    if (d.needDi && (!d.diAt || now - d.diAt > IO_STALE_MS)) allOk = false;
  }
  io_live.allOk = allOk;
  {                                                          // 5V supply monitor (only believed between 4 and 6 V)
    IoDev* r = cfg.ref5v.addr ? io_find(cfg.ref5v.addr) : nullptr;
    float mv = (r && r->aiAt && now - r->aiAt <= IO_STALE_MS) ? r->ai[cfg.ref5v.ch - 1] : NAN;
    io_live.refMv = (!isnan(mv) && mv > 4000 && mv < 6000) ? mv : NAN;
  }
  for (int i = 0; i < IN_COUNT; i++) {
    const InputCfg& x = cfg.in[i];
    IoDev* d = x.addr ? io_find(x.addr) : nullptr;
    bool fresh = d && d->aiAt && now - d->aiAt <= IO_STALE_MS;
    if (!fresh) { io_live.ok[i] = false; io_live.mv[i] = io_live.ohm[i] = io_live.val[i] = NAN; continue; }
    float mv = d->ai[x.ch - 1], ohm;
    float v = io_convert(x, mv, ohm);
    io_live.mv[i] = mv;
    io_live.ohm[i] = ohm;
    if (isnan(v)) { io_live.ok[i] = false; io_live.val[i] = NAN; continue; }
    // light smoothing so needles don't jitter
    io_live.val[i] = (io_live.ok[i] && !isnan(io_live.val[i])) ? io_live.val[i] * 0.7f + v * 0.3f : v;
    io_live.ok[i] = true;
  }
  for (int i = 0; i < 6; i++) {
    IoDev* d = cfg.indIn[i].addr ? io_find(cfg.indIn[i].addr) : nullptr;
    bool fresh = d && d->diAt && now - d->diAt <= IO_STALE_MS;
    io_live.indOk[i] = fresh;
    io_live.ind[i] = fresh && ((((d->di >> (cfg.indIn[i].ch - 1)) & 1) != 0) != cfg.indIn[i].invert);
  }
  // cab sensor (not part of allOk: the dash runs fine without it, climate falls back to a fixed speed)
  IoDev* c = cfg.cabAddr ? io_find(cfg.cabAddr) : nullptr;
  float f = NAN, rh = NAN;
  io_live.cabOk = c && c->thAt && now - c->thAt <= IO_CAB_STALE && th_convert(c->th, cfg.cabDiv, f, rh);
  if (c && c->thAt) memcpy(io_live.cabRaw, c->th, sizeof(io_live.cabRaw));
  if (!io_live.cabOk) { io_live.cabF = io_live.cabRh = NAN; return; }
  io_live.cabF  = isnan(io_live.cabF)  ? f  : io_live.cabF * 0.8f + f * 0.2f;
  io_live.cabRh = isnan(io_live.cabRh) ? rh : io_live.cabRh * 0.8f + rh * 0.2f;
}

// ---------------------------------------------------------------- demo data (no sensors needed)
static void io_demo(DashData& d) {
  float t = millis() / 1000.0f;
  d.ioOk     = true;
  d.oilPsi   = 42 + 6 * sinf(t * 0.7f);
  d.coolantF = min(186.0f, 90.0f + t * 2.0f);
  d.volts    = 14.2f + 0.1f * sinf(t * 1.3f);
  d.fuelPct  = 62 - fmodf(t * 0.5f, 60);
  d.cabF     = min(70.0f, 45.0f + t * 0.4f);
  d.cabRh    = 41;
  for (int i = 0; i < 4; i++) d.fitted[i] = true;
  bool blink = ((int)(t * 2)) % 2;
  for (int i = 0; i < 6; i++) d.ind[i] = false;
  d.ind[0] = blink;
  d.ind[2] = true;
}

// ---------------------------------------------------------------- the three calls loop() makes
void io_read(DashData& d) {
  io_compute();
  if (cfg.demo) { io_demo(d); return; }
  float* dst[IN_COUNT] = { &d.oilPsi, &d.coolantF, &d.volts, &d.fuelPct };
  for (int i = 0; i < IN_COUNT; i++) {
    d.fitted[i] = cfg.in[i].addr != 0;
    *dst[i] = io_live.ok[i] ? io_live.val[i] : NAN;
  }
  for (int i = 0; i < 6; i++) d.ind[i] = io_live.ind[i];
  d.cabF = io_live.cabF;
  d.cabRh = io_live.cabRh;
  d.ioOk = io_live.allOk;
}

static bool io_sendSwitch(int i, bool on) {
  if (!cfg.swOut[i].addr) return true;
  int r = mb_writeCoil(cfg.swOut[i].addr, cfg.swOut[i].ch - 1, on);
  io_lastXfer = io_swAt[i] = millis();            // time of the last attempt, good or bad
  io_swSent[i] = r == MB_OK ? on : 255;
  return r == MB_OK;
}

// Relay changes go out straight away (so the horn doesn't lag).
void io_write(const DashControls& c) {
  static unsigned long lastLog = 0;
  if (millis() - lastLog > 5000) { lastLog = millis(); Serial.printf("[IO] blower %d%% (PWM board coming later)\n", c.fanOut); }
  if (cfg.demo || bus_open) return;
  for (int i = 0; i < 8; i++) {
    if (!cfg.swOut[i].addr || io_swSent[i] == (uint8_t)c.sw[i]) continue;
    if (io_swSent[i] == 255 && millis() - io_swAt[i] < 2000) continue;   // board not answering: don't hammer it
    io_sendSwitch(i, c.sw[i]);
  }
}

// One exchange per call: refresh a relay, or read the next board.
void io_service(const DashControls& c) {
  if (bus_open || (io_devN == 0 && cfg.demo)) return;
  if (millis() - io_lastXfer < IO_GAP_MS) return;

  if (!cfg.demo) {                                   // keep relays in step with the screen
    for (int n = 0; n < 8; n++) {
      int i = (io_refreshNext + n) % 8;
      if (cfg.swOut[i].addr && millis() - io_swAt[i] > IO_REFRESH_MS) {
        io_refreshNext = (i + 1) % 8;
        io_sendSwitch(i, c.sw[i]);
        return;
      }
    }
  }
  if (io_devN == 0) return;
  // reads: each board's analog block, its digital inputs, then the cab sensor (once a second)
  int slots = io_devN * 3;
  static unsigned long cabTry = 0;
  for (int n = 0; n < slots; n++) {
    int s = (io_next + n) % slots;
    IoDev& d = io_dev[s / 3];
    int k = s % 3;
    if (k == 0 && !d.needAi) continue;
    if (k == 1 && !d.needDi) continue;
    if (k == 2 && (!d.needTh || millis() - cabTry < IO_CAB_MS)) continue;
    io_next = (s + 1) % slots;
    uint16_t v[8];
    if (k == 0)      { if (mb_read(d.addr, 4, 0, 8, v, 80) == MB_OK) { memcpy(d.ai, v, sizeof(v)); d.aiAt = millis(); } }
    else if (k == 1) { if (mb_read(d.addr, 2, 0, 8, v, 80) == MB_OK) { d.di = v[0]; d.diAt = millis(); } }
    else             { cabTry = millis(); delay(20); if (mb_read(d.addr, 3, 0, 2, v, 300) == MB_OK) { d.th[0] = v[0]; d.th[1] = v[1]; d.thAt = millis(); } }
    io_lastXfer = millis();
    return;
  }
}

// Everything off right now (before a firmware update).
void io_allOff() {
  if (bus_open) return;
  for (int i = 0; i < 8; i++) if (cfg.swOut[i].addr) io_sendSwitch(i, false);
}
