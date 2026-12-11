/*
  AUTO DASH - web setup page.

  Started from Settings > Web setup on the dash. While it runs, a phone or
  laptop on the same Wi-Fi can open http://autodash.local (or the IP shown on
  the dash) to change labels, limits, ranges and the update source.
  If no home Wi-Fi is saved or reachable, the dash makes its own network
  "AutoDash-Setup" instead (address http://192.168.4.1).

  Safety:
   - login required (user "admin" + the PIN/password shown on the dash)
   - saving is refused while the engine is running
   - web setup turns itself off when the engine starts, or after 30 minutes
     without any page activity
*/
#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include "dash_settings.h"
#include "web_page.h"

#define WEB_USER        "admin"
#define WEB_AP_SSID     "AutoDash-Setup"
#define WEB_IDLE_MS     (30UL * 60UL * 1000UL)

static WebServer*          web_srv = nullptr;
static const DashData*     web_data = nullptr;
static const DashState*    web_state = nullptr;
static const DashControls* web_ctl = nullptr;
static unsigned long       web_lastActive = 0;
static bool                web_ap = false;
static String              web_mdnsName;

void dash_webStopNow();

// ---------------------------------------------------------------- helpers
static bool web_locked() { return web_state && web_state->running && !dash_simulation; }

static bool web_auth() {
  web_lastActive = millis();
  Serial.printf("[WEB] %s %s\n", web_srv->method() == HTTP_POST ? "POST" : "GET", web_srv->uri().c_str());
  if (web_srv->authenticate(WEB_USER, cfg_webPassword().c_str())) return true;
  web_srv->requestAuthentication(BASIC_AUTH, "Auto Dash");
  return false;
}

static void web_sendText(int code, const String& msg) { web_srv->send(code, "text/plain", msg); }

static void web_sendConfig() {
  JsonDocument doc;
  cfg_toJson(cfg, doc);
  String out;
  serializeJson(doc, out);
  web_srv->send(200, "application/json", out);
}

static void web_startMdns() {
  MDNS.end();
  web_mdnsName = cfg.deviceName;
  if (MDNS.begin(web_mdnsName.c_str())) MDNS.addService("http", "tcp", 80);
}

// Store + use a new config. The screen labels/ranges change right away.
static bool web_apply(const Config& n) {
  if (!cfg_save(n)) return false;
  bool renamed = strcmp(n.deviceName, cfg.deviceName) != 0;
  cfg = n;
  io_rebuild();                       // new channel assignments / demo setting
  dash_ui_applyConfig();
  if (dash_onDisplayResync) dash_onDisplayResync();
  if (renamed && !web_ap) web_startMdns();
  return true;
}

// ---------------------------------------------------------------- handlers
static void web_hPage() {
  if (!web_auth()) return;
  web_srv->sendHeader("Cache-Control", "no-store");
  web_srv->send_P(200, "text/html", WEB_PAGE);
}

static void web_hGetConfig() { if (web_auth()) web_sendConfig(); }

static void web_hPostConfig() {
  if (!web_auth()) return;
  if (web_locked()) { web_sendText(409, "The engine is running. Stop it to change settings."); return; }
  JsonDocument doc;
  DeserializationError je = deserializeJson(doc, web_srv->arg("plain"));
  if (je) { web_sendText(400, String("That isn't a settings file (") + je.c_str() + ")"); return; }
  Config n;
  String err;
  if (!cfg_fromJson(doc.as<JsonVariantConst>(), cfg, n, err)) { web_sendText(400, err); return; }
  if (!web_apply(n)) { web_sendText(500, "Couldn't save to the dash's memory"); return; }
  Serial.println("[WEB] Settings saved");
  web_sendConfig();
}

static void web_hDefaults() {
  if (!web_auth()) return;
  if (web_locked()) { web_sendText(409, "The engine is running. Stop it to change settings."); return; }
  Config n;
  cfg_defaults(n);
  n.knobPaired = cfg.knobPaired; memcpy(n.knobMac, cfg.knobMac, 6); n.knobKey = cfg.knobKey;   // keep the knob paired
  if (!web_apply(n)) { web_sendText(500, "Couldn't save to the dash's memory"); return; }
  web_sendConfig();
}

static void web_hBackup() {
  if (!web_auth()) return;
  JsonDocument doc;
  cfg_toJson(cfg, doc);
  doc["fw"] = FW_VERSION;
  String out;
  serializeJsonPretty(doc, out);
  web_srv->sendHeader("Content-Disposition", String("attachment; filename=\"") + cfg.deviceName + "-settings.json\"");
  web_srv->send(200, "application/json", out);
}

static void web_hPassword() {
  if (!web_auth()) return;
  if (web_locked()) { web_sendText(409, "The engine is running. Stop it to change settings."); return; }
  JsonDocument doc;
  if (deserializeJson(doc, web_srv->arg("plain"))) { web_sendText(400, "Bad request"); return; }
  String pw = doc["password"] | "";
  for (size_t i = 0; i < pw.length(); i++)
    if (pw[i] < 33 || pw[i] > 126) { web_sendText(400, "Use letters, numbers and symbols only (no spaces)"); return; }
  if (!cfg_setWebPassword(pw)) { web_sendText(400, "Password must be 6 to 32 characters"); return; }
  Serial.println("[WEB] Password changed");
  web_sendText(200, "{}");
}

static void web_hStatus() {
  if (!web_auth()) return;
  JsonDocument doc;
  doc["version"] = FW_VERSION;
  doc["sim"] = dash_simulation;
  if (web_state) { doc["running"] = web_state->running; doc["banner"] = web_state->banner; }
  if (web_data) {
    auto put = [&](const char* k, float v) { if (isnan(v)) doc[k] = nullptr; else doc[k] = v; };
    put("oil", web_data->oilPsi); put("coolant", web_data->coolantF); put("volts", web_data->volts);
    put("fuel", web_data->fuelPct); put("cab", web_data->cabF);
  }
  if (web_ctl) doc["fan"] = web_ctl->fanOut;
  JsonObject io = doc["io"].to<JsonObject>();
  io["demo"] = cfg.demo;
  io["ok"] = io_live.allOk;
  io["busTest"] = bus_open;
  JsonArray ins = io["inputs"].to<JsonArray>();
  for (int i = 0; i < IN_COUNT; i++) {
    JsonObject o = ins.add<JsonObject>();
    auto put = [&](const char* k, float v, int dec) { if (isnan(v)) o[k] = nullptr; else o[k] = roundf(v * powf(10, dec)) / powf(10, dec); };
    put("mv", io_live.mv[i], 0); put("ohm", io_live.ohm[i], 1); put("val", io_live.val[i], 2);
    o["ok"] = io_live.ok[i];
  }
  JsonArray ind = io["ind"].to<JsonArray>();
  for (int i = 0; i < 6; i++) { if (io_live.indOk[i]) ind.add(io_live.ind[i]); else ind.add(nullptr); }
  if (isnan(io_live.refMv)) io["refMv"] = nullptr; else io["refMv"] = roundf(io_live.refMv);
  JsonObject cab = io["cab"].to<JsonObject>();
  if (io_live.cabOk) { cab["f"] = roundf(io_live.cabF * 10) / 10; cab["rh"] = roundf(io_live.cabRh); }
  else { cab["f"] = nullptr; cab["rh"] = nullptr; }
  if (cfg.cabAddr) { JsonArray r = cab["raw"].to<JsonArray>(); r.add(io_live.cabRaw[0]); r.add(io_live.cabRaw[1]); }
  String out;
  serializeJson(doc, out);
  web_srv->send(200, "application/json", out);
}

// ---------------------------------------------------------------- start / stop / loop
void dash_web_attach(const DashData* d, const DashState* s, const DashControls* c) {
  web_data = d; web_state = s; web_ctl = c;
}

// Hooked to dash_webStart. `info` is shown on the dash (Settings > System).
bool dash_webStartNow(String& info) {
  if (web_srv) { info = "Web setup already on"; return true; }
  if (dash_onUpdateStart) dash_onUpdateStart();     // same rule as updates: outputs safe while Wi-Fi starts

  String pw = cfg_webPassword();
  web_ap = false;
  if (!ota_wifiConnect()) {                          // no home Wi-Fi: make our own network
    String apPass = pw.length() >= 8 ? pw : ("dash" + pw);
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(WEB_AP_SSID, apPass.c_str())) { info = "Couldn't start Wi-Fi"; ota_wifiOff(); return false; }
    web_ap = true;
    info = "Join Wi-Fi \"" WEB_AP_SSID "\"  password " + apPass +
           "\nthen open http://" + WiFi.softAPIP().toString() +
           "\nLogin: " WEB_USER " / " + pw;
  } else {
    WiFi.setSleep(false);
    web_startMdns();
    info = "Open http://" + web_mdnsName + ".local\nor http://" + WiFi.localIP().toString() +
           "\nLogin: " WEB_USER " / " + pw;
  }

  web_srv = new WebServer(80);
  web_srv->on("/", HTTP_GET, web_hPage);
  web_srv->on("/api/config", HTTP_GET, web_hGetConfig);
  web_srv->on("/api/config", HTTP_POST, web_hPostConfig);
  web_srv->on("/api/restore", HTTP_POST, web_hPostConfig);
  web_srv->on("/api/defaults", HTTP_POST, web_hDefaults);
  web_srv->on("/api/backup", HTTP_GET, web_hBackup);
  web_srv->on("/api/password", HTTP_POST, web_hPassword);
  web_srv->on("/api/status", HTTP_GET, web_hStatus);
  web_srv->onNotFound([]() { web_sendText(404, "Not found"); });
  web_srv->begin();
  web_lastActive = millis();
  Serial.printf("[WEB] Setup page on (%s)\n", web_ap ? "own network" : "home Wi-Fi");
  return true;
}

// Hooked to dash_webStop.
void dash_webStopNow() {
  if (!web_srv) return;
  web_srv->stop();
  delete web_srv;
  web_srv = nullptr;
  MDNS.end();
  if (web_ap) WiFi.softAPdisconnect(true);
  web_ap = false;
  ota_wifiOff();
  Serial.println("[WEB] Setup page off");
}

// Call from loop().
void dash_web_loop() {
  if (!web_srv) return;
  if (web_locked()) { dash_webStopNow(); dash_ui_webStopped("Web setup turned off: engine started."); return; }
  if (millis() - web_lastActive > WEB_IDLE_MS) { dash_webStopNow(); dash_ui_webStopped("Web setup turned off after 30 min idle."); return; }
  web_srv->handleClient();
}
