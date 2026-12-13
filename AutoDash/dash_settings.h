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
#include <utility>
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
  JsonObject al = doc["alerts"].to<JsonObject>();
  for (int sn = 0; sn < ALERT_SENSORS; sn++) {
    JsonArray a = al[ALERT_KEYS[sn]].to<JsonArray>();
    for (int k = 0; k < c.alertN[sn]; k++) {
      const AlertRule& r = c.alert[sn][k];
      JsonObject o = a.add<JsonObject>();
      o["above"] = r.above; o["val"] = r.val; o["color"] = ALERT_COLOR_NAMES[r.color];
      o["banner"] = r.banner; o["run"] = r.run; o["text"] = r.text;
    }
  }
  JsonObject e = doc["engine"].to<JsonObject>();
  e["runningVolts"] = c.runningVolts; e["stoppedVolts"] = c.stoppedVolts; e["runningPsi"] = c.runningPsi;
  JsonObject cl = doc["climate"].to<JsonObject>();
  cl["setpoint"] = c.setpointDefault; cl["fanMin"] = c.fanMinPct; cl["warmup"] = c.autoWarmupF;
  cl["useCoolant"] = c.autoWarmupOn;
  cl["start"] = c.climateStart; cl["strength"] = c.autoStrength; cl["autoOff"] = c.autoOff; cl["autoOffAbove"] = c.autoOffAbove;
  JsonObject s = doc["system"].to<JsonObject>();
  s["repo"] = c.repo; s["name"] = c.deviceName;

  JsonObject io = doc["io"].to<JsonObject>();
  io["demo"] = c.demo;
  io["busSwap"] = c.busSwap;
  JsonObject cab = io["cab"].to<JsonObject>();
  cab["addr"] = c.cabAddr; cab["div"] = c.cabDiv;
  JsonObject rf = io["ref5v"].to<JsonObject>();
  rf["addr"] = c.ref5v.addr; rf["ch"] = c.ref5v.ch; rf["fix"] = c.ref5vFix;
  JsonObject ins = io["inputs"].to<JsonObject>();
  for (int i = 0; i < IN_COUNT; i++) {
    const InputCfg& x = c.in[i];
    JsonObject o = ins[GAUGE_IN_KEYS[i]].to<JsonObject>();
    o["addr"] = x.addr; o["ch"] = x.ch; o["kind"] = SENSOR_KIND_NAMES[x.kind];
    o["mv1"] = x.mv1; o["val1"] = x.val1; o["mv2"] = x.mv2; o["val2"] = x.val2;
    o["pullup"] = x.pullup; o["supply"] = x.supplyMv;
    JsonArray t = o["table"].to<JsonArray>();
    for (int k = 0; k < x.points; k++) { JsonArray r = t.add<JsonArray>(); r.add(x.ohm[k]); r.add(x.val[k]); }
    o["faultLow"] = x.faultLowMv; o["faultHigh"] = x.faultHighMv;
  }
  JsonArray ia = io["indicators"].to<JsonArray>();
  for (int i = 0; i < 6; i++) { JsonObject o = ia.add<JsonObject>(); o["addr"] = c.indIn[i].addr; o["ch"] = c.indIn[i].ch; o["invert"] = c.indIn[i].invert; }
  JsonArray sa = io["switches"].to<JsonArray>();
  for (int i = 0; i < 8; i++) { JsonObject o = sa.add<JsonObject>(); o["addr"] = c.swOut[i].addr; o["ch"] = c.swOut[i].ch; }
}

static bool cfg_pin(JsonVariantConst o, PinCfg& p, const String& what, String& err) {
  if (o.isNull()) return true;
  int a = o["addr"] | (int)p.addr, ch = o["ch"] | (int)p.ch;
  if (a < 0 || a > 247) { err = what + ": board address must be 0-247 (0 = not connected)"; return false; }
  if (ch < 1 || ch > 8) { err = what + ": channel must be 1-8"; return false; }
  p.addr = a; p.ch = ch; p.invert = o["invert"] | p.invert;
  return true;
}

static bool cfg_input(JsonVariantConst o, InputCfg& x, const char* name, String& err) {
  if (o.isNull()) return true;
  String what = String(name) + " sensor";
  int a = o["addr"] | (int)x.addr, ch = o["ch"] | (int)x.ch;
  if (a < 0 || a > 247) { err = what + ": board address must be 0-247 (0 = not connected)"; return false; }
  if (ch < 1 || ch > 8) { err = what + ": channel must be 1-8"; return false; }
  x.addr = a; x.ch = ch;
  const char* k = o["kind"] | SENSOR_KIND_NAMES[x.kind];
  if (strcmp(k, "linear") == 0) x.kind = SK_LINEAR;
  else if (strcmp(k, "resistive") == 0) x.kind = SK_RESISTIVE;
  else { err = what + ": unknown sensor type"; return false; }
  x.mv1 = o["mv1"] | x.mv1; x.val1 = o["val1"] | x.val1; x.mv2 = o["mv2"] | x.mv2; x.val2 = o["val2"] | x.val2;
  x.pullup = o["pullup"] | x.pullup; x.supplyMv = o["supply"] | x.supplyMv;
  x.faultLowMv = o["faultLow"] | x.faultLowMv; x.faultHighMv = o["faultHigh"] | x.faultHighMv;
  JsonArrayConst t = o["table"];
  if (!t.isNull()) {
    if (t.size() > IO_TABLE_MAX) { err = what + ": table can have up to " + String(IO_TABLE_MAX) + " rows"; return false; }
    x.points = 0;
    for (JsonVariantConst r : t) {
      float ohm = r[0] | NAN, val = r[1] | NAN;
      if (isnan(ohm) || isnan(val) || ohm < 0) { err = what + ": every table row needs ohms (0 or more) and a value"; return false; }
      x.ohm[x.points] = ohm; x.val[x.points] = val; x.points++;
    }
    // keep the table sorted by ohms
    for (int i = 1; i < x.points; i++)
      for (int j = i; j > 0 && x.ohm[j] < x.ohm[j - 1]; j--) { std::swap(x.ohm[j], x.ohm[j - 1]); std::swap(x.val[j], x.val[j - 1]); }
  }
  if (x.kind == SK_LINEAR) {
    if (x.mv1 == x.mv2) { err = what + ": the two calibration points need different mV readings"; return false; }
  } else {
    if (x.pullup <= 0) { err = what + ": pull-up resistor must be more than 0 ohms"; return false; }
    if (x.supplyMv < 1000 || x.supplyMv > 10000) { err = what + ": pull-up supply must be 1000-10000 mV"; return false; }
    if (x.points < 2) { err = what + ": the ohms table needs at least 2 rows"; return false; }
    for (int i = 1; i < x.points; i++)
      if (x.ohm[i] == x.ohm[i - 1]) { err = what + ": two table rows have the same ohms"; return false; }
  }
  if (x.faultLowMv < 0 || x.faultHighMv < 0) { err = what + ": fault limits can't be negative"; return false; }
  if (x.faultHighMv > 0 && x.faultLowMv >= x.faultHighMv) { err = what + ": fault low must be below fault high"; return false; }
  return true;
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
  JsonObjectConst al = doc["alerts"];
  if (!al.isNull()) {
    static const char* names[ALERT_SENSORS] = { "Oil", "Coolant", "Battery", "Fuel", "Cab temp" };
    for (int sn = 0; sn < ALERT_SENSORS; sn++) {
      JsonArrayConst a = al[ALERT_KEYS[sn]];
      if (a.isNull()) continue;
      if (a.size() > ALERT_MAX) { err = String(names[sn]) + ": at most " + ALERT_MAX + " warnings"; return false; }
      n.alertN[sn] = 0;
      for (JsonObjectConst o : a) {
        AlertRule& r = n.alert[sn][n.alertN[sn]++];
        memset(&r, 0, sizeof(r));
        r.above = o["above"] | false;
        if (o["val"].isNull() || isnan(o["val"].as<float>())) { err = String(names[sn]) + ": a warning has no value"; return false; }
        r.val = o["val"].as<float>();
        const char* col = o["color"] | "amber";
        int found = -1;
        for (int k = 0; k < ALERT_COLORS; k++) if (strcmp(col, ALERT_COLOR_NAMES[k]) == 0) found = k;
        if (found < 0) { err = String(names[sn]) + ": unknown colour " + col; return false; }
        r.color = found;
        int b = o["banner"] | 0;
        if (b < 0 || b > 2) { err = String(names[sn]) + ": banner must be 0-2"; return false; }
        r.banner = b;
        r.run = o["run"] | false;
        cfg_copyStr(r.text, sizeof(r.text), o["text"] | "");
      }
    }
  } else if (!l.isNull()) cfg_alertsFromLimits(n);     // settings saved before warnings existed
  JsonObjectConst e = doc["engine"];
  if (!e.isNull()) {
    CFG_NUM(e, "runningVolts", runningVolts); CFG_NUM(e, "stoppedVolts", stoppedVolts); CFG_NUM(e, "runningPsi", runningPsi);
  }
  JsonObjectConst cl = doc["climate"];
  if (!cl.isNull()) {
    if (!cl["setpoint"].isNull()) n.setpointDefault = cl["setpoint"].as<int>();
    if (!cl["fanMin"].isNull())   n.fanMinPct = cl["fanMin"].as<int>();
    CFG_NUM(cl, "warmup", autoWarmupF);
    n.autoWarmupOn = cl["useCoolant"] | n.autoWarmupOn;
    n.autoOff = cl["autoOff"] | n.autoOff;
    int cs = cl["start"] | (int)n.climateStart;
    if (cs < 0 || cs > 2) { err = "Climate at power-on must be 0-2"; return false; }
    n.climateStart = cs;
    int st = cl["strength"] | (int)n.autoStrength;
    if (st < 1 || st > 10) { err = "Auto strength must be 1-10"; return false; }
    n.autoStrength = st;
    CFG_NUM(cl, "autoOffAbove", autoOffAbove);
  }
  JsonObjectConst s = doc["system"];
  if (!s.isNull()) {
    if (!s["repo"].isNull()) cfg_copyStr(n.repo, sizeof(n.repo), s["repo"] | "");
    if (!s["name"].isNull()) cfg_copyStr(n.deviceName, sizeof(n.deviceName), s["name"] | "");
  }

  JsonObjectConst io = doc["io"];
  if (!io.isNull()) {
    n.demo = io["demo"] | n.demo;
    n.busSwap = io["busSwap"] | n.busSwap;
    JsonObjectConst cab = io["cab"];
    if (!cab.isNull()) {
      int a = cab["addr"] | (int)n.cabAddr, dv = cab["div"] | (int)n.cabDiv;
      if (a < 0 || a > 247) { err = "Cab sensor: address must be 0-247 (0 = none)"; return false; }
      if (dv != 0 && dv != 10 && dv != 100) { err = "Cab sensor: scale must be auto, 10 or 100"; return false; }
      n.cabAddr = a; n.cabDiv = dv;
    }
    if (!cfg_pin(io["ref5v"], n.ref5v, "5V supply monitor", err)) return false;
    n.ref5vFix = io["ref5v"]["fix"] | n.ref5vFix;
    const char* names[IN_COUNT] = { "Oil", "Coolant", "Battery", "Fuel" };
    for (int i = 0; i < IN_COUNT; i++)
      if (!cfg_input(io["inputs"][GAUGE_IN_KEYS[i]], n.in[i], names[i], err)) return false;
    JsonArrayConst ia = io["indicators"], sa = io["switches"];
    if (!ia.isNull() && ia.size() != 6) { err = "Expected 6 indicator inputs"; return false; }
    if (!sa.isNull() && sa.size() != 8) { err = "Expected 8 switch outputs"; return false; }
    for (int i = 0; i < 6 && !ia.isNull(); i++) if (!cfg_pin(ia[i], n.indIn[i], "Indicator " + String(i + 1), err)) return false;
    for (int i = 0; i < 8 && !sa.isNull(); i++) if (!cfg_pin(sa[i], n.swOut[i], "Switch " + String(i + 1), err)) return false;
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
  if (!(n.autoOffAbove >= 0.5f && n.autoOffAbove <= 10)) { err = "Auto blower off: degrees above set must be 0.5-10 F"; return false; }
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
