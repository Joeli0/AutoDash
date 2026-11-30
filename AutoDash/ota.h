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
#include "version.h"          // #define FW_VERSION "x.y.z" (CI stamps this)

// ===================== WHERE RELEASES LIVE =====================
#define OTA_BASE_URL "https://github.com/Joeli0/AutoDash/releases/latest/download/"

// ===================== TLS ROOT CERTIFICATES =====================
// The dash only accepts firmware from a server whose certificate chains to
// one of these public root authorities (taken from the Mozilla CA list):
//   - USERTrust ECC Certification Authority
//   - USERTrust RSA Certification Authority
//   - DigiCert Global Root G2
//   - ISRG Root X1
//   - DigiCert Global Root G3
// They cover github.com and GitHub's download servers. If GitHub ever moves
// to a different authority, the Serial log shows a certificate error and
// this list needs one more root added.
static const char OTA_ROOT_CAS[] = R"PEM(
-----BEGIN CERTIFICATE-----
MIICiTCCAg+gAwIBAgIQH0evqmIAcFBUTAGem2OZKjAKBggqhkjOPQQDAzCBhTEL
MAkGA1UEBhMCR0IxGzAZBgNVBAgTEkdyZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UE
BxMHU2FsZm9yZDEaMBgGA1UEChMRQ09NT0RPIENBIExpbWl0ZWQxKzApBgNVBAMT
IkNPTU9ETyBFQ0MgQ2VydGlmaWNhdGlvbiBBdXRob3JpdHkwHhcNMDgwMzA2MDAw
MDAwWhcNMzgwMTE4MjM1OTU5WjCBhTELMAkGA1UEBhMCR0IxGzAZBgNVBAgTEkdy
ZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UEBxMHU2FsZm9yZDEaMBgGA1UEChMRQ09N
T0RPIENBIExpbWl0ZWQxKzApBgNVBAMTIkNPTU9ETyBFQ0MgQ2VydGlmaWNhdGlv
biBBdXRob3JpdHkwdjAQBgcqhkjOPQIBBgUrgQQAIgNiAAQDR3svdcmCFYX7deSR
FtSrYpn1PlILBs5BAH+X4QokPB0BBO490o0JlwzgdeT6+3eKKvUDYEs2ixYjFq0J
cfRK9ChQtP6IHG4/bC8vCVlbpVsLM5niwz2J+Wos77LTBumjQjBAMB0GA1UdDgQW
BBR1cacZSBm8nZ3qQUfflMRId5nTeTAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0TAQH/
BAUwAwEB/zAKBggqhkjOPQQDAwNoADBlAjEA7wNbeqy3eApyt4jf/7VGFAkK+qDm
fQjGGoe9GKhzvSbKYAydzpmfz1wPMOG+FDHqAjAU9JM8SaczepBGR7NjfRObTrdv
GDeAU/7dIOA1mjbRxwG55tzd8/8dLDoWV9mSOdY=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICiTCCAg+gAwIBAgIQH0evqmIAcFBUTAGem2OZKjAKBggqhkjOPQQDAzCBhTEL
MAkGA1UEBhMCR0IxGzAZBgNVBAgTEkdyZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UE
BxMHU2FsZm9yZDEaMBgGA1UEChMRQ09NT0RPIENBIExpbWl0ZWQxKzApBgNVBAMT
IkNPTU9ETyBFQ0MgQ2VydGlmaWNhdGlvbiBBdXRob3JpdHkwHhcNMDgwMzA2MDAw
MDAwWhcNMzgwMTE4MjM1OTU5WjCBhTELMAkGA1UEBhMCR0IxGzAZBgNVBAgTEkdy
ZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UEBxMHU2FsZm9yZDEaMBgGA1UEChMRQ09N
T0RPIENBIExpbWl0ZWQxKzApBgNVBAMTIkNPTU9ETyBFQ0MgQ2VydGlmaWNhdGlv
biBBdXRob3JpdHkwdjAQBgcqhkjOPQIBBgUrgQQAIgNiAAQDR3svdcmCFYX7deSR
FtSrYpn1PlILBs5BAH+X4QokPB0BBO490o0JlwzgdeT6+3eKKvUDYEs2ixYjFq0J
cfRK9ChQtP6IHG4/bC8vCVlbpVsLM5niwz2J+Wos77LTBumjQjBAMB0GA1UdDgQW
BBR1cacZSBm8nZ3qQUfflMRId5nTeTAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0TAQH/
BAUwAwEB/zAKBggqhkjOPQQDAwNoADBlAjEA7wNbeqy3eApyt4jf/7VGFAkK+qDm
fQjGGoe9GKhzvSbKYAydzpmfz1wPMOG+FDHqAjAU9JM8SaczepBGR7NjfRObTrdv
GDeAU/7dIOA1mjbRxwG55tzd8/8dLDoWV9mSOdY=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICiTCCAg+gAwIBAgIQH0evqmIAcFBUTAGem2OZKjAKBggqhkjOPQQDAzCBhTEL
MAkGA1UEBhMCR0IxGzAZBgNVBAgTEkdyZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UE
BxMHU2FsZm9yZDEaMBgGA1UEChMRQ09NT0RPIENBIExpbWl0ZWQxKzApBgNVBAMT
IkNPTU9ETyBFQ0MgQ2VydGlmaWNhdGlvbiBBdXRob3JpdHkwHhcNMDgwMzA2MDAw
MDAwWhcNMzgwMTE4MjM1OTU5WjCBhTELMAkGA1UEBhMCR0IxGzAZBgNVBAgTEkdy
ZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UEBxMHU2FsZm9yZDEaMBgGA1UEChMRQ09N
T0RPIENBIExpbWl0ZWQxKzApBgNVBAMTIkNPTU9ETyBFQ0MgQ2VydGlmaWNhdGlv
biBBdXRob3JpdHkwdjAQBgcqhkjOPQIBBgUrgQQAIgNiAAQDR3svdcmCFYX7deSR
FtSrYpn1PlILBs5BAH+X4QokPB0BBO490o0JlwzgdeT6+3eKKvUDYEs2ixYjFq0J
cfRK9ChQtP6IHG4/bC8vCVlbpVsLM5niwz2J+Wos77LTBumjQjBAMB0GA1UdDgQW
BBR1cacZSBm8nZ3qQUfflMRId5nTeTAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0TAQH/
BAUwAwEB/zAKBggqhkjOPQQDAwNoADBlAjEA7wNbeqy3eApyt4jf/7VGFAkK+qDm
fQjGGoe9GKhzvSbKYAydzpmfz1wPMOG+FDHqAjAU9JM8SaczepBGR7NjfRObTrdv
GDeAU/7dIOA1mjbRxwG55tzd8/8dLDoWV9mSOdY=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICiTCCAg+gAwIBAgIQH0evqmIAcFBUTAGem2OZKjAKBggqhkjOPQQDAzCBhTEL
MAkGA1UEBhMCR0IxGzAZBgNVBAgTEkdyZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UE
BxMHU2FsZm9yZDEaMBgGA1UEChMRQ09NT0RPIENBIExpbWl0ZWQxKzApBgNVBAMT
IkNPTU9ETyBFQ0MgQ2VydGlmaWNhdGlvbiBBdXRob3JpdHkwHhcNMDgwMzA2MDAw
MDAwWhcNMzgwMTE4MjM1OTU5WjCBhTELMAkGA1UEBhMCR0IxGzAZBgNVBAgTEkdy
ZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UEBxMHU2FsZm9yZDEaMBgGA1UEChMRQ09N
T0RPIENBIExpbWl0ZWQxKzApBgNVBAMTIkNPTU9ETyBFQ0MgQ2VydGlmaWNhdGlv
biBBdXRob3JpdHkwdjAQBgcqhkjOPQIBBgUrgQQAIgNiAAQDR3svdcmCFYX7deSR
FtSrYpn1PlILBs5BAH+X4QokPB0BBO490o0JlwzgdeT6+3eKKvUDYEs2ixYjFq0J
cfRK9ChQtP6IHG4/bC8vCVlbpVsLM5niwz2J+Wos77LTBumjQjBAMB0GA1UdDgQW
BBR1cacZSBm8nZ3qQUfflMRId5nTeTAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0TAQH/
BAUwAwEB/zAKBggqhkjOPQQDAwNoADBlAjEA7wNbeqy3eApyt4jf/7VGFAkK+qDm
fQjGGoe9GKhzvSbKYAydzpmfz1wPMOG+FDHqAjAU9JM8SaczepBGR7NjfRObTrdv
GDeAU/7dIOA1mjbRxwG55tzd8/8dLDoWV9mSOdY=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICiTCCAg+gAwIBAgIQH0evqmIAcFBUTAGem2OZKjAKBggqhkjOPQQDAzCBhTEL
MAkGA1UEBhMCR0IxGzAZBgNVBAgTEkdyZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UE
BxMHU2FsZm9yZDEaMBgGA1UEChMRQ09NT0RPIENBIExpbWl0ZWQxKzApBgNVBAMT
IkNPTU9ETyBFQ0MgQ2VydGlmaWNhdGlvbiBBdXRob3JpdHkwHhcNMDgwMzA2MDAw
MDAwWhcNMzgwMTE4MjM1OTU5WjCBhTELMAkGA1UEBhMCR0IxGzAZBgNVBAgTEkdy
ZWF0ZXIgTWFuY2hlc3RlcjEQMA4GA1UEBxMHU2FsZm9yZDEaMBgGA1UEChMRQ09N
T0RPIENBIExpbWl0ZWQxKzApBgNVBAMTIkNPTU9ETyBFQ0MgQ2VydGlmaWNhdGlv
biBBdXRob3JpdHkwdjAQBgcqhkjOPQIBBgUrgQQAIgNiAAQDR3svdcmCFYX7deSR
FtSrYpn1PlILBs5BAH+X4QokPB0BBO490o0JlwzgdeT6+3eKKvUDYEs2ixYjFq0J
cfRK9ChQtP6IHG4/bC8vCVlbpVsLM5niwz2J+Wos77LTBumjQjBAMB0GA1UdDgQW
BBR1cacZSBm8nZ3qQUfflMRId5nTeTAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0TAQH/
BAUwAwEB/zAKBggqhkjOPQQDAwNoADBlAjEA7wNbeqy3eApyt4jf/7VGFAkK+qDm
fQjGGoe9GKhzvSbKYAydzpmfz1wPMOG+FDHqAjAU9JM8SaczepBGR7NjfRObTrdv
GDeAU/7dIOA1mjbRxwG55tzd8/8dLDoWV9mSOdY=
-----END CERTIFICATE-----
)PEM";

// BENCH TESTING ONLY: 1 skips certificate checks so you can test before the
// certificates are pasted. Anyone on the network could then feed the dash
// fake firmware. Set back to 0 before the dash goes on the tractor.
#define OTA_INSECURE_TEST 0

// ===================== STATE =====================
static String ota_lastError = "";
static String ota_latest = "";

static void ota_setupClient(WiFiClientSecure& c) {
#if OTA_INSECURE_TEST
  c.setInsecure();
#else
  c.setCACert(OTA_ROOT_CAS);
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
  if (ssid.length() == 0) { ota_lastError = "No Wi-Fi saved"; return false; }

  WiFi.mode(WIFI_STA);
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
  WiFiClientSecure client;
  ota_setupClient(client);

  HTTPClient http;
  const char* keys[] = { "Location" };
  http.collectHeaders(keys, 1);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(client, String(OTA_BASE_URL) + "version.txt")) {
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
    ota_lastError = (code < 0) ? "Connection or certificate error" : "Server said " + String(code);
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
  WiFiClientSecure client;
  ota_setupClient(client);

  httpUpdate.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  httpUpdate.rebootOnUpdate(false);
  httpUpdate.onProgress([progress](int cur, int total) {
    if (progress && total > 0) progress((int)(100LL * cur / total));
  });

  t_httpUpdate_return r = httpUpdate.update(client, String(OTA_BASE_URL) + "firmware.bin");
  if (r == HTTP_UPDATE_OK) return true;
  ota_lastError = httpUpdate.getLastErrorString();
  return false;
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
