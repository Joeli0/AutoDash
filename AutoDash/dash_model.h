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
  Lvl lvl[ALERT_SENSORS] = { L_FAULT, L_FAULT, L_FAULT, L_FAULT, L_OFF };   // oil, coolant, volts, fuel, cab: off/fault/ok
  uint32_t col[ALERT_SENSORS] = {};           // colour from a matching warning (0 = normal)
  uint8_t  alert[ALERT_SENSORS] = {};         // banner level of that warning (0 none, 1 warning, 2 alarm)
  const char* alertText[ALERT_SENSORS] = {};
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

  static const char* AUTO_TEXT[ALERT_SENSORS][2] = {
    { "OIL PRESSURE LOW", "OIL PRESSURE HIGH" }, { "COOLANT LOW", "COOLANT HIGH" },
    { "BATTERY LOW", "BATTERY HIGH" }, { "FUEL LOW", "FUEL HIGH" }, { "CAB COLD", "CAB HOT" } };
  const float val[ALERT_SENSORS] = { d.oilPsi, d.coolantF, d.volts, d.fuelPct, d.cabF };
  const bool fit[ALERT_SENSORS]  = { d.fitted[0], d.fitted[1], d.fitted[2], d.fitted[3], cfg.cabAddr != 0 };
  for (int i = 0; i < ALERT_SENSORS; i++) {
    s.col[i] = 0; s.alert[i] = 0; s.alertText[i] = nullptr;
    s.lvl[i] = !fit[i] ? L_OFF : !ok(val[i]) ? L_FAULT : L_OK;
    if (s.lvl[i] != L_OK) continue;
    int best = -1;                                   // the most serious matching warning; then the most extreme
    for (int k = 0; k < cfg.alertN[i]; k++) {
      const AlertRule& r = cfg.alert[i][k];
      if (r.run && !s.running) continue;
      if (!(r.above ? val[i] > r.val : val[i] < r.val)) continue;
      if (best < 0) { best = k; continue; }
      const AlertRule& b = cfg.alert[i][best];
      if (r.banner > b.banner || (r.banner == b.banner && (r.above ? r.val > b.val : r.val < b.val))) best = k;
    }
    if (best < 0) continue;
    const AlertRule& r = cfg.alert[i][best];
    s.col[i] = ALERT_COLOR_HEX[r.color];
    s.alert[i] = r.banner;
    s.alertText[i] = r.text[0] ? r.text : AUTO_TEXT[i][r.above ? 1 : 0];
  }

  // banner: alarms, then sensor faults, then warnings
  s.bannerLvl = 0; s.banner = s.running ? "RUNNING" : "ENGINE OFF";
  if (!d.ioOk) { s.bannerLvl = 1; s.banner = "NO SENSOR DATA"; return; }
  for (int i = 0; i < ALERT_SENSORS; i++) if (s.alert[i] == 2) { s.bannerLvl = 2; s.banner = s.alertText[i]; return; }
  static const int faultOrder[4] = { 2, 0, 1, 3 };
  static const char* faultText[4] = { "CHECK OIL SENSOR", "CHECK TEMP SENSOR", "CHECK VOLTAGE WIRE", "CHECK FUEL SENDER" };
  for (int k = 0; k < 4; k++) { int i = faultOrder[k]; if (s.lvl[i] == L_FAULT) { s.bannerLvl = 1; s.banner = faultText[i]; return; } }
  for (int i = 0; i < ALERT_SENSORS; i++) if (s.alert[i] == 1) { s.bannerLvl = 1; s.banner = s.alertText[i]; return; }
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
      static float trim = 0;                                       // slow extra push that builds while the cab stays short
      static unsigned long lastMs = 0;
      unsigned long now = millis();
      float dtMin = lastMs ? min((now - lastMs) / 60000.0f, 0.1f) : 0;
      lastMs = now;
      if (!ok(d.cabF)) { idle = false; trim = 0; out = 60; break; }   // no cab sensor: fixed medium
      if (!cfg.autoOff) idle = false;
      else if (d.cabF >= c.setF + cfg.autoOffAbove) idle = true;   // warm enough: off
      else if (d.cabF <= c.setF) idle = false;                     // cooled to the set temp: back on
      if (idle) { out = 0; trim = 0; c.autoState = 2; break; }
      if (cfg.autoWarmupOn && ok(d.coolantF) && d.coolantF < cfg.autoWarmupF) { out = cfg.fanMinPct; trim = 0; c.autoState = 1; break; } // no cold blast
      {
        // Strength 1-10: blower % per degree short (2x strength), plus a trim that keeps adding
        // (strength/4 % per degree short per minute) so a drafty cab still climbs to the set temp.
        float err = c.setF - d.cabF;                               // >0: cab is short of the set temp
        float gain = 2.0f * cfg.autoStrength, ki = 0.25f * cfg.autoStrength;
        float raw = cfg.fanMinPct + err * gain + trim;
        bool pinnedHi = raw >= 100 && err > 0, pinnedLo = raw <= cfg.fanMinPct && err < 0;
        if (!pinnedHi && !pinnedLo) trim = constrain(trim + err * ki * dtMin, -50.0f, 100.0f);
        out = (int)constrain(cfg.fanMinPct + err * gain + trim, (float)cfg.fanMinPct, 100.0f);
      }
      break;
    }
  }
  if (out > 0 && out < cfg.fanMinPct) out = cfg.fanMinPct;
  c.fanOut = constrain(out, 0, 100);
}
