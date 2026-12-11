/*
  AUTO DASH - runtime settings (the values you can change from the web page).
  Defaults come from dash_config.h. dash_settings.h loads/saves them.
*/
#pragma once
#include <Arduino.h>
#include <string.h>
#include "dash_config.h"

#ifndef OTA_REPO
  #define OTA_REPO "Joeli0/AutoDash"
#endif

enum IndColor : uint8_t { IC_GREEN, IC_BLUE, IC_AMBER, IC_RED };
static const char*    IND_COLOR_NAMES[4] = { "green", "blue", "amber", "red" };
static const uint32_t IND_COLOR_FG[4]    = { 0x4ADE80, 0x60A5FA, 0xF5B301, 0xF87171 };
static const uint32_t IND_COLOR_BG[4]    = { 0x0F2A18, 0x0E2340, 0x2A2205, 0x3A0D0D };

#define CFG_SWITCH_LABEL_MAX 24
#define CFG_IND_LABEL_MAX    16

struct SwitchCfg { char label[CFG_SWITCH_LABEL_MAX + 1]; bool momentary; };
struct IndCfg    { char label[CFG_IND_LABEL_MAX + 1]; uint8_t color; };

// ---------- inputs / outputs on the RS485 boards ----------
// A gauge input reads one analog channel (mV) and turns it into a value:
//   linear    : two calibration points (mV -> value), e.g. 0.5-4.5 V pressure sensor, battery divider
//   resistive : sender wired with a pull-up resistor to a steady supply; the dash works out the
//               sender's ohms and looks the value up in a table (fuel, most temp senders)
enum SensorKind : uint8_t { SK_LINEAR, SK_RESISTIVE };
static const char* SENSOR_KIND_NAMES[2] = { "linear", "resistive" };
#define IO_TABLE_MAX 8
enum GaugeIn : uint8_t { IN_OIL, IN_COOLANT, IN_VOLTS, IN_FUEL, IN_COUNT };
static const char* GAUGE_IN_KEYS[IN_COUNT] = { "oil", "coolant", "volts", "fuel" };

struct InputCfg {
  uint8_t addr;                 // board address, 0 = not fitted
  uint8_t ch;                   // 1..8
  uint8_t kind;                 // SensorKind
  float   mv1, val1, mv2, val2; // linear calibration
  float   pullup;               // resistive: pull-up resistor, ohms
  float   supplyMv;             // resistive: pull-up supply, mV (e.g. 5000)
  uint8_t points;               // resistive: table rows used
  float   ohm[IO_TABLE_MAX], val[IO_TABLE_MAX];
  float   faultLowMv, faultHighMv;   // readings outside this = broken wire / sensor fault (0 = off)
};
struct PinCfg { uint8_t addr, ch; bool invert; };   // digital input or relay output

struct Config {
  SwitchCfg sw[8];
  IndCfg    ind[6];
  // gauge ranges (fuel is always 0-100 %)
  float oilMin, oilMax, coolMin, coolMax, voltMin, voltMax;
  // warning limits
  float voltCrit, voltLow, voltHigh, notCharging;
  float oilAlarm, oilWarn;
  float tempCold, tempWarn, tempAlarm;
  float fuelWarn, fuelCrit;
  // engine-running detection
  float runningVolts, stoppedVolts, runningPsi;
  // climate
  int   setpointDefault, fanMinPct;
  float autoWarmupF;
  bool  autoOff;                // Auto: blower fully off when the cab is warm enough
  float autoOffAbove;           //   ...this many F over the set temperature (back on at the set temperature)
  // inputs / outputs
  bool     demo;                // show demo data on the dash instead of real sensors
  bool     busSwap;             // RS485 data pins the other way round (found by the bus test)
  uint8_t  cabAddr;             // RS485 cab temperature/humidity sensor address (0 = none)
  uint8_t  cabDiv;
  PinCfg   ref5v;               // analog channel watching the sensor 5V supply (addr 0 = not used)
  bool     ref5vFix;            // use that reading as the pull-up supply for resistive senders              // its readings divided by: 10, 100, or 0 = work it out from the humidity
  InputCfg in[IN_COUNT];
  PinCfg   indIn[6];            // indicator lights <- digital inputs
  PinCfg   swOut[8];            // switch tiles -> relays
  // system
  char  repo[64];
  char  deviceName[24];
  // climate knob (wireless) - set by pairing, not by the web page
  bool     knobPaired;
  uint8_t  knobMac[6];
  uint32_t knobKey;
};

Config cfg;

static void cfg_copyStr(char* dst, size_t n, const char* src) {
  strncpy(dst, src, n - 1);
  dst[n - 1] = 0;
}

void cfg_defaults(Config& c) {
  memset(&c, 0, sizeof(c));
  for (int i = 0; i < 8; i++) {
    cfg_copyStr(c.sw[i].label, sizeof(c.sw[i].label), SWITCH_LABELS[i]);
    c.sw[i].momentary = SWITCH_MOMENTARY[i];
  }
  for (int i = 0; i < 6; i++) {
    cfg_copyStr(c.ind[i].label, sizeof(c.ind[i].label), INDICATOR_LABELS[i]);
    uint32_t fg = INDICATOR_FG[i];
    c.ind[i].color = fg == 0x4ADE80 ? IC_GREEN : fg == 0x60A5FA ? IC_BLUE : IC_AMBER;
  }
  c.oilMin = OIL_MIN;       c.oilMax = OIL_MAX;
  c.coolMin = COOLANT_MIN;  c.coolMax = COOLANT_MAX;
  c.voltMin = VOLTS_MIN;    c.voltMax = VOLTS_MAX;
  c.voltCrit = VOLT_CRIT;   c.voltLow = VOLT_LOW;   c.voltHigh = VOLT_HIGH;
  c.notCharging = NOT_CHARGING_VOLTS;
  c.oilAlarm = OIL_ALARM;   c.oilWarn = OIL_WARN;
  c.tempCold = TEMP_COLD;   c.tempWarn = TEMP_WARN; c.tempAlarm = TEMP_ALARM;
  c.fuelWarn = FUEL_WARN;   c.fuelCrit = FUEL_CRIT;
  c.runningVolts = RUNNING_VOLTS; c.stoppedVolts = STOPPED_VOLTS; c.runningPsi = RUNNING_PSI;
  c.setpointDefault = 70;   c.fanMinPct = FAN_MIN_PCT; c.autoWarmupF = AUTO_WARMUP_F;
  c.autoOff = false;        c.autoOffAbove = 2;
  // I/O: nothing wired yet; sensible starting calibrations for common parts
  c.demo = true;
  c.cabAddr = 3;
  c.ref5v.ch = 8; c.ref5vFix = true;                   // SHT30 RS485 probe, moved off address 1 with the bus test
  for (int i = 0; i < IN_COUNT; i++) { c.in[i].ch = i + 1; c.in[i].supplyMv = 5000; c.in[i].pullup = 100; }
  InputCfg& o = c.in[IN_OIL];      // 0.5-4.5 V, 0-100 psi pressure sensor
  o.kind = SK_LINEAR; o.mv1 = 500; o.val1 = 0; o.mv2 = 4500; o.val2 = 100; o.faultLowMv = 250; o.faultHighMv = 4800;
  InputCfg& t = c.in[IN_COOLANT];  // VDO-style 120 C sender, 100 ohm pull-up to 5 V
  t.kind = SK_RESISTIVE;
  const float tOhm[6] = { 23, 38, 51, 70, 134, 291 }, tVal[6] = { 248, 212, 194, 176, 140, 104 };
  t.points = 6; for (int k = 0; k < 6; k++) { t.ohm[k] = tOhm[k]; t.val[k] = tVal[k]; }
  t.faultHighMv = 4900;
  InputCfg& v = c.in[IN_VOLTS];    // 3:1 divider (e.g. 20k + 10k): 15 V reads as 5000 mV
  v.kind = SK_LINEAR; v.mv1 = 0; v.val1 = 0; v.mv2 = 5000; v.val2 = 15;
  InputCfg& f = c.in[IN_FUEL];     // US standard 240 ohm empty / 33 ohm full, 100 ohm pull-up
  f.kind = SK_RESISTIVE; f.points = 2; f.ohm[0] = 33; f.val[0] = 100; f.ohm[1] = 240; f.val[1] = 0;
  f.faultHighMv = 4900;
  for (int i = 0; i < 6; i++) { c.indIn[i].ch = i + 1; }
  for (int i = 0; i < 8; i++) { c.swOut[i].ch = i + 1; }

  cfg_copyStr(c.repo, sizeof(c.repo), OTA_REPO);
  cfg_copyStr(c.deviceName, sizeof(c.deviceName), "autodash");
}
