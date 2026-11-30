/*
  AUTO DASH - configuration: labels, ranges, limits, colors
  Change things here first; everything else reads from this file.
*/
#pragma once
#include <Arduino.h>

// ===================== SWITCH PANEL (relay board channels 1-8) =====================
static const char* SWITCH_LABELS[8] = {
  "Front work lights", "Rear work lights", "Beacon", "Mirror heat",
  "Seat heat", "Aux 1", "Aux 2", "Horn"
};
// true = only on while held (horn), false = tap on / tap off
static const bool SWITCH_MOMENTARY[8] = { false, false, false, false, false, false, false, true };

// ===================== INDICATOR LIGHTS (relay board digital inputs 1-6) =====================
static const char* INDICATOR_LABELS[6] = { "Left", "Right", "High beam", "Park brake", "PTO", "4WD" };
static const uint32_t INDICATOR_FG[6] = { 0x4ADE80, 0x4ADE80, 0x60A5FA, 0xF5B301, 0xF5B301, 0xF5B301 };
static const uint32_t INDICATOR_BG[6] = { 0x0F2A18, 0x0F2A18, 0x0E2340, 0x2A2205, 0x2A2205, 0x2A2205 };

// ===================== GAUGE RANGES (arc start .. arc end) =====================
#define OIL_MIN      0.0f
#define OIL_MAX      100.0f
#define COOLANT_MIN  100.0f
#define COOLANT_MAX  250.0f
#define VOLTS_MIN    8.0f
#define VOLTS_MAX    16.0f
#define FUEL_MIN     0.0f
#define FUEL_MAX     100.0f

// ===================== WARNING LIMITS =====================
#define VOLT_CRIT           11.0f
#define VOLT_LOW            12.0f
#define VOLT_HIGH           15.0f
#define NOT_CHARGING_VOLTS  12.8f
#define OIL_ALARM           10.0f    // psi, only while running
#define OIL_WARN            20.0f
#define TEMP_COLD           140.0f   // deg F, gauge shows blue below this
#define TEMP_WARN           210.0f
#define TEMP_ALARM          225.0f
#define FUEL_WARN           15.0f    // percent
#define FUEL_CRIT           5.0f

// Engine "running" detection (latches on, clears 5 s after voltage drops)
#define RUNNING_VOLTS       13.3f
#define STOPPED_VOLTS       12.6f
#define RUNNING_PSI         7.0f

// ===================== CLIMATE =====================
#define SETPOINT_MIN        50
#define SETPOINT_MAX        85
#define FAN_MIN_PCT         25       // most blowers stall below ~25% PWM
#define AUTO_WARMUP_F       120.0f   // in Auto, hold blower at minimum until coolant is this warm

// ===================== COLORS =====================
#define C_BG        0x0B0D10
#define C_CARD      0x15191E
#define C_BORDER    0x262C33
#define C_BTN       0x1E242B
#define C_BTNBORDER 0x333A42
#define C_TEXT      0xF2F4F5
#define C_MUTED     0x9AA3AD
#define C_DIM       0x6B7580
#define C_TRACK     0x262C33
#define C_GREEN     0x22C55E
#define C_AMBER     0xF5B301
#define C_AMBER_BG  0x2A2205
#define C_RED       0xEF4444
#define C_BLUE      0x3B9EFF
#define C_GREY      0x9A9A9A
