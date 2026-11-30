/*
  AUTO DASH - load / save / check settings.
  Settings live in /config.json on the board's FAT partition (survives power
  cycles and firmware updates). The web login PIN lives in Preferences.
  Needs the ArduinoJson library (Library Manager: "ArduinoJson" by Benoit Blanchon).
*/
#pragma once
#include <FFat.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include "dash_cfg.h"

#define CFG_PATH "/config.json"
static bool cfg_fsOk = false;

// ---------------------------------------------------------------- to JSON
void cfg_toJson(const Config& c, JsonDocument& doc) {
  JsonArray sw = doc["switches"].to<JsonArray>();
  for (int i = 0; i < 8; i++) {
    JsonObject o = sw.add<JsonObject>();
    o["label"] = c.sw[i].label;
    o["momentary"] = c.sw[i].momentary;
  }
  JsonArray ind = doc["indicators"].to<JsonArray>();
  for (int i = 0; i < 6; i++) {
    JsonObject o = ind.add<JsonObject>();
    o["label"] = c.ind[i].label;
    o["color"] = IND_COLOR_NAMES[c.ind[i].color];
  }
  JsonObject g = doc["gauges"].to<JsonObject>();
  g["oil"]["min"] = c.oilMin;      g["oil"]["max"] = c.oilMax;
  g["coolant"]["min"] = c.coolMin; g["coolant"]["max"] = c.coolMax;
  g["volts"]["min"] = c.voltMin;   g["volts"]["max"] = c.voltMax;
  JsonObject l = doc["limits"].to<JsonObject>();
  l["voltCrit"] = c.voltCrit; l["voltLow"] = c.voltLow; l["voltHigh"] = c.voltHigh;
  l["notCharging"] = c.notCharging;
  l["oilAlarm"] = c.oilAlarm; l["oilWarn"] = c.oilWarn;
  l["tempCold"] = c.tempCold; l["tempWarn"] = c.tempWarn; l["tempAlarm"] = c.tempAlarm;
  l["fuelWarn"] = c.fuelWarn; l["fuelCrit"] = c.fuelCrit;
  JsonObject e = doc["engine"].to<JsonObject>();
  e["runningVolts"] = c.runningVolts; e["stoppedVolts"] = c.stoppedVolts; e["runningPsi"] = c.runningPsi;
  JsonObject cl = doc["climate"].to<JsonObject>();
  cl["setpoint"] = c.setpointDefault; cl["fanMin"] = c.fanMinPct; cl["warmup"] = c.autoWarmupF;
  JsonObject s = doc["system"].to<JsonObject>();
  s["repo"] = c.repo; s["name"] = c.deviceName;
}

// ---------------------------------------------------------------- from JSON + checks
// Reads into a copy of `cur` (missing fields keep their current value), checks
// everything, and only then copies it out. Returns false with `err` set.
static bool cfg_label(const char* in, char* out, size_t n, size_t maxLen, const char* what, String& err) {
  String s = in ? String(in) : String("");
  s.trim();
  if (s.length() == 0) { err = String(what) + " can't be empty"; return false; }
  if (s.length() > maxLen) { err = String(what) + " is longer than " + maxLen + " characters"; return false; }
  for (size_t i = 0; i < s.length(); i++)
    if ((uint8_t)s[i] < 32 || (uint8_t)s[i] > 126) { err = String(what) + " has an unsupported character"; return false; }
  cfg_copyStr(out, n, s.c_str());
  return true;
}

static bool cfg_validRepo(const char* r) {
  const char* slash = strchr(r, '/');
  if (!slash || slash == r || !slash[1] || strchr(slash + 1, '/')) return false;
  for (const char* p = r; *p; p++) {
    char ch = *p;
    bool ok = isalnum((unsigned char)ch) || ch == '-' || ch == '_' || ch == '.' || ch == '/';
    if (!ok) return false;
  }
  return true;
}

static bool cfg_validName(const char* n) {
  size_t len = strlen(n);
  if (len < 1 || len > 23) return false;
  for (const char* p = n; *p; p++)
    if (!(islower((unsigned char)*p) || isdigit((unsigned char)*p) || *p == '-')) return false;
  return true;
}

#define CFG_NUM(obj, key, field) do { if (!(obj)[key].isNull()) n.field = (obj)[key].as<float>(); } while (0)

bool cfg_fromJson(JsonVariantConst doc, const Config& cur, Config& out, String& err) {
  Config n = cur;

  JsonArrayConst sw = doc["switches"];
  if (!sw.isNull()) {
    if (sw.size() != 8) { err = "Expected 8 switches"; return false; }
    for (int i = 0; i < 8; i++) {
      String what = "Switch " + String(i + 1) + " name";
      if (!cfg_label(sw[i]["label"] | "", n.sw[i].label, sizeof(n.sw[i].label), CFG_SWITCH_LABEL_MAX, what.c_str(), err)) return false;
      n.sw[i].momentary = sw[i]["momentary"] | false;
    }
  }
  JsonArrayConst ind = doc["indicators"];
  if (!ind.isNull()) {
    if (ind.size() != 6) { err = "Expected 6 indicators"; return false; }
    for (int i = 0; i < 6; i++) {
      String what = "Indicator " + String(i + 1) + " name";
      if (!cfg_label(ind[i]["label"] | "", n.ind[i].label, sizeof(n.ind[i].label), CFG_IND_LABEL_MAX, what.c_str(), err)) return false;
      const char* col = ind[i]["color"] | "amber";
      int found = -1;
      for (int k = 0; k < 4; k++) if (strcmp(col, IND_COLOR_NAMES[k]) == 0) found = k;
      if (found < 0) { err = "Indicator " + String(i + 1) + ": unknown color"; return false; }
      n.ind[i].color = found;
    }
  }
  JsonObjectConst g = doc["gauges"];
  if (!g.isNull()) {
    CFG_NUM(g["oil"], "min", oilMin);      CFG_NUM(g["oil"], "max", oilMax);
    CFG_NUM(g["coolant"], "min", coolMin); CFG_NUM(g["coolant"], "max", coolMax);
    CFG_NUM(g["volts"], "min", voltMin);   CFG_NUM(g["volts"], "max", voltMax);
  }
  JsonObjectConst l = doc["limits"];
  if (!l.isNull()) {
    CFG_NUM(l, "voltCrit", voltCrit); CFG_NUM(l, "voltLow", voltLow); CFG_NUM(l, "voltHigh", voltHigh);
    CFG_NUM(l, "notCharging", notCharging);
    CFG_NUM(l, "oilAlarm", oilAlarm); CFG_NUM(l, "oilWarn", oilWarn);
    CFG_NUM(l, "tempCold", tempCold); CFG_NUM(l, "tempWarn", tempWarn); CFG_NUM(l, "tempAlarm", tempAlarm);
    CFG_NUM(l, "fuelWarn", fuelWarn); CFG_NUM(l, "fuelCrit", fuelCrit);
  }
  JsonObjectConst e = doc["engine"];
  if (!e.isNull()) {
    CFG_NUM(e, "runningVolts", runningVolts); CFG_NUM(e, "stoppedVolts", stoppedVolts); CFG_NUM(e, "runningPsi", runningPsi);
  }
  JsonObjectConst cl = doc["climate"];
  if (!cl.isNull()) {
    if (!cl["setpoint"].isNull()) n.setpointDefault = cl["setpoint"].as<int>();
    if (!cl["fanMin"].isNull())   n.fanMinPct = cl["fanMin"].as<int>();
    CFG_NUM(cl, "warmup", autoWarmupF);
  }
  JsonObjectConst s = doc["system"];
  if (!s.isNull()) {
    if (!s["repo"].isNull()) cfg_copyStr(n.repo, sizeof(n.repo), s["repo"] | "");
    if (!s["name"].isNull()) cfg_copyStr(n.deviceName, sizeof(n.deviceName), s["name"] | "");
  }

  // ---- sanity checks (so a typo can't leave the dash showing nonsense)
  if (!(n.oilMin < n.oilMax))   { err = "Oil gauge: min must be below max"; return false; }
  if (!(n.coolMin < n.coolMax)) { err = "Coolant gauge: min must be below max"; return false; }
  if (!(n.voltMin < n.voltMax)) { err = "Battery gauge: min must be below max"; return false; }
  if (!(n.voltCrit < n.voltLow && n.voltLow < n.voltHigh))
    { err = "Battery limits must go: critical < low < high"; return false; }
  if (!(n.notCharging >= n.voltLow && n.notCharging <= n.voltHigh))
    { err = "'Not charging' voltage must be between the low and high limits"; return false; }
  if (!(n.oilAlarm < n.oilWarn)) { err = "Oil: alarm pressure must be below the warning pressure"; return false; }
  if (n.oilAlarm < 0)            { err = "Oil alarm pressure can't be negative"; return false; }
  if (!(n.tempCold < n.tempWarn && n.tempWarn < n.tempAlarm))
    { err = "Coolant limits must go: cold < warning < alarm"; return false; }
  if (!(n.fuelCrit < n.fuelWarn) || n.fuelCrit < 0 || n.fuelWarn > 100)
    { err = "Fuel: critical % must be below warning %, both between 0 and 100"; return false; }
  if (!(n.stoppedVolts < n.runningVolts)) { err = "Engine detection: 'stopped' voltage must be below 'running' voltage"; return false; }
  if (n.runningPsi < 0) { err = "Engine detection: oil pressure can't be negative"; return false; }
  if (n.setpointDefault < SETPOINT_MIN || n.setpointDefault > SETPOINT_MAX)
    { err = "Default set temperature must be " + String(SETPOINT_MIN) + "-" + String(SETPOINT_MAX) + " F"; return false; }
  if (n.fanMinPct < 10 || n.fanMinPct > 60) { err = "Minimum blower speed must be 10-60 %"; return false; }
  if (n.autoWarmupF < 60 || n.autoWarmupF > 200) { err = "Auto warm-up temperature must be 60-200 F"; return false; }
  if (!cfg_validRepo(n.repo)) { err = "Update source must look like owner/repo"; return false; }
  if (!cfg_validName(n.deviceName)) { err = "Network name: 1-23 lowercase letters, digits or -"; return false; }

  out = n;
  return true;
}

// ---------------------------------------------------------------- storage
bool cfg_save(const Config& c) {
  if (!cfg_fsOk) return false;
  JsonDocument doc;
  cfg_toJson(c, doc);
  File f = FFat.open(CFG_PATH ".tmp", FILE_WRITE);
  if (!f) return false;
  size_t n = serializeJson(doc, f);
  f.close();
  if (n == 0) return false;
  FFat.remove(CFG_PATH);
  return FFat.rename(CFG_PATH ".tmp", CFG_PATH);
}

// Call once at start-up. Falls back to defaults if the file is missing or bad.
void cfg_load() {
  cfg_defaults(cfg);
  cfg_fsOk = FFat.begin(true);              // formats the partition the first time
  if (!cfg_fsOk) { Serial.println("[CFG] FAT partition not available - using defaults"); return; }
  File f = FFat.open(CFG_PATH, FILE_READ);
  if (!f) { Serial.println("[CFG] No saved settings - using defaults"); return; }
  JsonDocument doc;
  DeserializationError je = deserializeJson(doc, f);
  f.close();
  if (je) { Serial.printf("[CFG] Settings file unreadable (%s) - using defaults\n", je.c_str()); return; }
  Config loaded;
  String err;
  if (cfg_fromJson(doc.as<JsonVariantConst>(), cfg, loaded, err)) { cfg = loaded; Serial.println("[CFG] Settings loaded"); }
  else Serial.printf("[CFG] Saved settings rejected (%s) - using defaults\n", err.c_str());
}

// ---------------------------------------------------------------- web login PIN
String cfg_webPassword() {
  Preferences p;
  p.begin("autodash", false);
  String pw = p.getString("webpass", "");
  if (pw.length() == 0) {                    // first use: make a random 6-digit PIN
    pw = String(100000 + (esp_random() % 900000));
    p.putString("webpass", pw);
  }
  p.end();
  return pw;
}

bool cfg_setWebPassword(const String& pw) {
  if (pw.length() < 6 || pw.length() > 32) return false;
  Preferences p;
  p.begin("autodash", false);
  p.putString("webpass", pw);
  p.end();
  return true;
}
