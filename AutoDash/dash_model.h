/*
  AUTO DASH - data model, alarm logic and climate logic.
  No LVGL and no hardware here: the IO layer fills DashData, the GUI shows
  DashState and edits DashControls, and the IO layer drives outputs from it.
*/
#pragma once
#include "dash_cfg.h"   // runtime settings (cfg), defaults from dash_config.h

// ---------- inputs (filled by the IO layer; NAN = sensor fault / not present) ----------
struct DashData {
  float oilPsi   = NAN;
  float coolantF = NAN;
  float volts    = NAN;
  float fuelPct  = NAN;
  float cabF     = NAN;
  float cabRh    = NAN;
  bool  ind[6]   = {};      // indicator inputs
  bool  ioOk     = false;   // true once the bus/devices are answering
  bool  fitted[4] = { true, true, true, true };   // oil, coolant, volts, fuel: false = no sensor set up
};

// ---------- outputs (edited by the GUI, written by the IO layer) ----------
enum ClimateMode : uint8_t { MODE_OFF, MODE_MANUAL, MODE_AUTO, MODE_DEFROST };

struct DashControls {
  volatile bool sw[8]     = {};          // relay outputs
  volatile uint8_t mode   = MODE_AUTO;
  volatile int setF       = 70;
  volatile int fanManual  = 60;          // % in Manual
  int fanOut              = 0;           // % actually sent to the blower (computed)
  uint8_t autoState       = 0;           // Auto only: 0 normal, 1 warming up (held low), 2 cab warm (blower off)
};

// ---------- evaluated state (what the GUI shows) ----------
enum Lvl : uint8_t { L_OFF, L_COLD, L_OK, L_WARN, L_ALARM, L_FAULT };

struct DashState {
  bool running = false;
  bool ioOk    = false;
  Lvl oil = L_FAULT, coolant = L_FAULT, volts = L_FAULT, fuel = L_FAULT;
  uint8_t bannerLvl = 0;          // 0 normal, 1 warning, 2 alarm
  const char* banner = "ENGINE OFF";
};

static inline bool ok(float v) { return !isnan(v); }

// ---------- alarm logic ----------
void dash_evaluate(const DashData& d, DashState& s) {
  static unsigned long belowSince = 0;

  // running latch
  float v = ok(d.volts) ? d.volts : 0;
  if (v > cfg.runningVolts || (ok(d.oilPsi) && d.oilPsi > cfg.runningPsi)) { s.running = true; belowSince = 0; }
  else if (v < cfg.stoppedVolts) {
    if (!belowSince) belowSince = millis();
    if (millis() - belowSince > 5000) s.running = false;
  } else belowSince = 0;

  s.ioOk = d.ioOk;

  s.oil = !d.fitted[0] ? L_OFF : !ok(d.oilPsi) ? L_FAULT : !s.running ? L_OFF
        : d.oilPsi < cfg.oilAlarm ? L_ALARM : d.oilPsi < cfg.oilWarn ? L_WARN : L_OK;
  s.coolant = !d.fitted[1] ? L_OFF : !ok(d.coolantF) ? L_FAULT : d.coolantF >= cfg.tempAlarm ? L_ALARM
            : d.coolantF >= cfg.tempWarn ? L_WARN : d.coolantF < cfg.tempCold ? L_COLD : L_OK;
  s.volts = !d.fitted[2] ? L_OFF : !ok(d.volts) ? L_FAULT : d.volts < cfg.voltCrit ? L_ALARM
          : (d.volts < cfg.voltLow || d.volts > cfg.voltHigh) ? L_WARN : L_OK;
  s.fuel = !d.fitted[3] ? L_OFF : !ok(d.fuelPct) ? L_FAULT : d.fuelPct <= cfg.fuelCrit ? L_ALARM
         : d.fuelPct <= cfg.fuelWarn ? L_WARN : L_OK;

  // banner, highest priority first
  if (!d.ioOk)                                  { s.bannerLvl = 1; s.banner = "NO SENSOR DATA"; }
  else if (s.oil == L_ALARM)                    { s.bannerLvl = 2; s.banner = "LOW OIL PRESSURE"; }
  else if (s.coolant == L_ALARM)                { s.bannerLvl = 2; s.banner = "ENGINE OVERHEAT"; }
  else if (s.volts == L_ALARM)                  { s.bannerLvl = 2; s.banner = "LOW VOLTAGE"; }
  else if (s.volts == L_FAULT)                  { s.bannerLvl = 1; s.banner = "CHECK VOLTAGE WIRE"; }
  else if (s.oil == L_FAULT)                    { s.bannerLvl = 1; s.banner = "CHECK OIL SENSOR"; }
  else if (s.coolant == L_FAULT)                { s.bannerLvl = 1; s.banner = "CHECK TEMP SENSOR"; }
  else if (s.fuel == L_FAULT)                   { s.bannerLvl = 1; s.banner = "CHECK FUEL SENDER"; }
  else if (s.coolant == L_WARN)                 { s.bannerLvl = 1; s.banner = "TEMP HIGH"; }
  else if (s.fuel == L_WARN || s.fuel == L_ALARM) { s.bannerLvl = 1; s.banner = "LOW FUEL"; }
  else if (s.running && ok(d.volts) && d.volts < cfg.notCharging) { s.bannerLvl = 1; s.banner = "NOT CHARGING"; }
  else if (ok(d.volts) && d.volts > cfg.voltHigh)                { s.bannerLvl = 1; s.banner = "OVERCHARGING"; }
  else                                          { s.bannerLvl = 0; s.banner = s.running ? "RUNNING" : "ENGINE OFF"; }
}

// ---------- climate logic: works out the blower % ----------
void dash_climate(const DashData& d, const DashState& s, DashControls& c) {
  int out = 0;
  c.autoState = 0;
  switch (c.mode) {
    case MODE_OFF:     out = 0; break;
    case MODE_DEFROST: out = 100; break;
    case MODE_MANUAL:  out = c.fanManual; break;
    case MODE_AUTO: {
      static bool idle = false;                                    // blower off because the cab is warm enough
      if (!ok(d.cabF)) { idle = false; out = 60; break; }          // no cab sensor: fixed medium
      if (!cfg.autoOff) idle = false;
      else if (d.cabF >= c.setF + cfg.autoOffAbove) idle = true;   // warm enough: off
      else if (d.cabF <= c.setF) idle = false;                     // cooled to the set temp: back on
      if (idle) { out = 0; c.autoState = 2; break; }
      if (ok(d.coolantF) && d.coolantF < cfg.autoWarmupF) { out = cfg.fanMinPct; c.autoState = 1; break; } // no cold blast
      {
        float deficit = c.setF - d.cabF;                           // how far below setpoint
        out = deficit <= 0 ? cfg.fanMinPct : (int)(cfg.fanMinPct + deficit * 8);
      }
      break;
    }
  }
  if (out > 0 && out < cfg.fanMinPct) out = cfg.fanMinPct;
  c.fanOut = constrain(out, 0, 100);
}
