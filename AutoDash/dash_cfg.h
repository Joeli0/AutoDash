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
  // system
  char  repo[64];
  char  deviceName[24];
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
  cfg_copyStr(c.repo, sizeof(c.repo), OTA_REPO);
  cfg_copyStr(c.deviceName, sizeof(c.deviceName), "autodash");
}
