/*
  AUTO DASH - Wi-Fi + firmware updates from GitHub Releases
  ----------------------------------------------------------
  The dash joins your Wi-Fi only when you tap "Check for updates", reads
  version.txt from the latest GitHub Release, and if it is newer downloads
  firmware.bin into the spare app slot and reboots.

  SETUP
  1. Set OTA_BASE_URL to your repo.
  2. Paste the root certificates (see below).
  3. Tools > Partition Scheme: a 16MB scheme with OTA (two app slots),
     e.g. "16M Flash (3MB APP/9.9MB FATFS)".
*/
#pragma once
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <Preferences.h>
#include "esp_ota_ops.h"
#include <FS.h>
#include <MD5Builder.h>
#include "version.h"          // #define FW_VERSION "x.y.z" (CI stamps this)

// ===================== WHERE RELEASES LIVE =====================
#ifndef OTA_REPO
  #define OTA_REPO   "Joeli0/AutoDash"     // default; can be changed from the web setup page
#endif
static String ota_repo = OTA_REPO;
static String ota_base() { return "https://github.com/" + ota_repo + "/releases/latest/download/"; }

// ===================== TLS ROOT CERTIFICATES =====================
// The dash only accepts firmware from a server whose certificate chains to a
// trusted root authority. ca_bundle.h holds the standard Mozilla root list
// (the same set browsers trust), so a change of certificate provider at
// GitHub doesn't break updates.
#include "ca_bundle.h"

// BENCH TESTING ONLY: 1 skips certificate checks so you can test before the
// certificates are pasted. Anyone on the network could then feed the dash
// fake firmware. Set back to 0 before the dash goes on the tractor.
#define OTA_INSECURE_TEST 0

// ===================== SECURE CLIENT =====================
// Work-around for arduino-esp32 3.0.x: HTTPClient calls stop() before every
// connect, and stop() wipes the "use the certificate bundle" hook, so the
// next TLS handshake fails with "No CA Chain is set". Re-attach the bundle
// right before each connection.
class OtaClient : public NetworkClientSecure {
public:
  int connect(const char* host, uint16_t port, int32_t timeout) override {
    attach_ssl_certificate_bundle(sslclient.get(), true);
    return NetworkClientSecure::connect(host, port, timeout);
  }
  int connect(IPAddress ip, uint16_t port, int32_t timeout) override {
    attach_ssl_certificate_bundle(sslclient.get(), true);
    return NetworkClientSecure::connect(ip, port, timeout);
  }
};

// ===================== STATE =====================
static String ota_lastError = "";
static String ota_latest = "";

static void ota_setupClient(OtaClient& c) {
#if OTA_INSECURE_TEST
  c.setInsecure();
#else
  c.setCACertBundle(ota_ca_bundle, sizeof(ota_ca_bundle));
#endif
  c.setTimeout(15);
}

// "v1.2.3" or "1.2.3" -> comparable number
static long ota_verNum(String v) {
  v.trim();
  if (v.startsWith("v") || v.startsWith("V")) v = v.substring(1);
  int a = 0, b = 0, c = 0;
  sscanf(v.c_str(), "%d.%d.%d", &a, &b, &c);
  return a * 1000000L + b * 1000L + c;
}

// ===================== WI-FI =====================
void ota_saveWifi(const String& ssid, const String& pass) {
  Preferences p;
  p.begin("autodash", false);
  p.putString("ssid", ssid);
  p.putString("pass", pass);
  p.end();
}

String ota_savedSsid() {
  Preferences p;
  p.begin("autodash", true);
  String s = p.getString("ssid", "");
  p.end();
  return s;
}

bool ota_wifiConnect(uint32_t timeoutMs = 15000) {
  Preferences p;
  p.begin("autodash", true);
  String ssid = p.getString("ssid", "");
  String pass = p.getString("pass", "");
  p.end();
  if (WiFi.status() == WL_CONNECTED) return true;        // already on (web setup running)
  if (ssid.length() == 0) { ota_lastError = "No Wi-Fi saved"; return false; }

  WiFi.mode((WiFi.getMode() & WIFI_AP) ? WIFI_AP_STA : WIFI_STA);   // keep the setup network up if it's on
  WiFi.begin(ssid.c_str(), pass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs) delay(200);
  if (WiFi.status() != WL_CONNECTED) { ota_lastError = "Can't join " + ssid; return false; }
  Serial.printf("[OTA] Wi-Fi up, IP %s\n", WiFi.localIP().toString().c_str());
  return true;
}

// Scan for networks: fills up to `max` unique names, strongest first.
// Returns how many were found, or -1 on error.
int ota_scan(String names[], int rssi[], int max) {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  int n = WiFi.scanNetworks();
  if (n < 0) { ota_lastError = "Scan failed"; return -1; }
  int count = 0;
  for (int i = 0; i < n; i++) {
    String s = WiFi.SSID(i);
    if (s.length() == 0) continue;                 // hidden network
    int r = WiFi.RSSI(i);
    int found = -1;
    for (int j = 0; j < count; j++) if (names[j] == s) { found = j; break; }
    if (found >= 0) { if (r > rssi[found]) rssi[found] = r; continue; }
    if (count < max) { names[count] = s; rssi[count] = r; count++; }
  }
  for (int a = 0; a < count; a++)                   // strongest first
    for (int b = a + 1; b < count; b++)
      if (rssi[b] > rssi[a]) { String t = names[a]; names[a] = names[b]; names[b] = t;
                               int x = rssi[a]; rssi[a] = rssi[b]; rssi[b] = x; }
  WiFi.scanDelete();
  return count;
}

void ota_wifiOff() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

// ===================== CHECK =====================
// Returns 1 = newer version available (in ota_latest), 0 = up to date, -1 = error
int ota_check() {
  OtaClient client;
  ota_setupClient(client);

  HTTPClient http;
  const char* keys[] = { "Location" };
  http.collectHeaders(keys, 1);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(client, ota_base() + "version.txt")) {
    ota_lastError = "Bad update URL"; return -1;
  }
  int code = http.GET();
  String url = "";
  if (code == 301 || code == 302 || code == 307 || code == 308) {
    url = http.header("Location");
    Serial.printf("[OTA] Download host: %s\n", url.substring(0, url.indexOf('/', 8)).c_str());
  }
  String body = (code == 200) ? http.getString() : "";
  http.end();

  if (url.length()) {                              // follow the one redirect
    HTTPClient h2;
    h2.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    h2.begin(client, url);
    code = h2.GET();
    body = (code == 200) ? h2.getString() : "";
    h2.end();
  }
  if (code != 200) {
    if (code < 0) {
      char err[96] = "";
      client.lastError(err, sizeof(err));
      ota_lastError = String("Can't reach GitHub: ") + (err[0] ? err : HTTPClient::errorToString(code).c_str());
    } else {
      ota_lastError = "GitHub said " + String(code);
    }
    Serial.printf("[OTA] Check failed: %s\n", ota_lastError.c_str());
    return -1;
  }
  body.trim();
  ota_latest = body;
  Serial.printf("[OTA] Installed %s, latest %s\n", FW_VERSION, ota_latest.c_str());
  return ota_verNum(ota_latest) > ota_verNum(FW_VERSION) ? 1 : 0;
}

// ===================== INSTALL =====================
// progress(pct) is called while downloading. Returns false on failure;
// on success the caller should restart.
bool ota_install(void (*progress)(int pct)) {
  OtaClient client;
  ota_setupClient(client);

  httpUpdate.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  httpUpdate.rebootOnUpdate(false);
  httpUpdate.onProgress([progress](int cur, int total) {
    if (progress && total > 0) progress((int)(100LL * cur / total));
  });

  t_httpUpdate_return r = httpUpdate.update(client, ota_base() + "firmware.bin");
  if (r == HTTP_UPDATE_OK) return true;
  ota_lastError = httpUpdate.getLastErrorString();
  return false;
}

// ===================== OTHER RELEASE FILES (climate knob) =====================
// GitHub answers ".../releases/latest/download/<name>" with a redirect to its file
// server; follow it once, then hand the open connection to `use`.
static int ota_openReleaseFile(const char* name, OtaClient& client, HTTPClient& http) {
  HTTPClient first;
  const char* keys[] = { "Location" };
  first.collectHeaders(keys, 1);
  first.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!first.begin(client, ota_base() + name)) { ota_lastError = "Bad update URL"; return -1; }
  int code = first.GET();
  String url = (code >= 301 && code <= 308) ? first.header("Location") : "";
  first.end();
  if (!url.length()) {
    if (code < 0) { char err[96] = ""; client.lastError(err, sizeof(err)); ota_lastError = String("Can't reach GitHub: ") + (err[0] ? err : HTTPClient::errorToString(code).c_str()); }
    else ota_lastError = code == 404 ? String(name) + " isn't in the latest release" : "GitHub said " + String(code);
    return -1;
  }
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.begin(client, url);
  code = http.GET();
  if (code != 200) { ota_lastError = "Download failed (" + String(code) + ")"; http.end(); return -1; }
  return http.getSize();
}

// Small text file from the latest release (e.g. knob_version.txt).
bool ota_getReleaseText(const char* name, String& out) {
  OtaClient client; ota_setupClient(client);
  HTTPClient http;
  if (ota_openReleaseFile(name, client, http) < 0) return false;
  out = http.getString();
  out.trim();
  http.end();
  return true;
}

// Download a release file into the FAT partition, working out its MD5 on the way.
// Returns the size, or -1 (ota_lastError says why).
long ota_downloadToFile(const char* name, fs::FS& fs, const char* path, String& md5, void (*progress)(int pct)) {
  ota_lastError = "";
  OtaClient client; ota_setupClient(client);
  HTTPClient http;
  long total = ota_openReleaseFile(name, client, http);
  if (total <= 0) { if (total == 0) ota_lastError = "Empty file"; http.end(); return -1; }
  File f = fs.open(path, "w");
  if (!f) { ota_lastError = "Can't write to the dash's storage"; http.end(); return -1; }
  MD5Builder m; m.begin();
  NetworkClient* s = http.getStreamPtr();
  static uint8_t buf[1024];                         // static: keep it off the (small) loop stack
  long got = 0;
  unsigned long last = millis();
  while (got < total && millis() - last < 15000) {
    size_t avail = s->available();
    if (!avail) { if (!http.connected()) break; delay(2); continue; }
    int n = s->readBytes(buf, min(avail, sizeof(buf)));
    if (n <= 0) continue;
    if (f.write(buf, n) != (size_t)n) { ota_lastError = "Storage full"; break; }
    m.add(buf, n);
    got += n;
    last = millis();
    if (progress) progress((int)(100LL * got / total));
  }
  f.close();
  http.end();
  if (got != total) { if (!ota_lastError.length() || ota_lastError.startsWith("Download")) ota_lastError = "Download cut off"; return -1; }
  m.calculate();
  md5 = m.toString();
  return total;
}

// ===================== ROLLBACK =====================
// Tell the Arduino core we will confirm a new firmware ourselves, once it
// has proved it can read the sensors. If the bootloader has rollback
// enabled and we never confirm, the next reset goes back to the old version.
bool verifyRollbackLater() { return true; }

void ota_markGood() {
  esp_ota_mark_app_valid_cancel_rollback();
  Serial.println("[OTA] Firmware marked good");
}
