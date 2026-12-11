/*
  AUTO DASH - climate knob link (dash side). See autodash_link.h for the protocol.

  Keeps the radio in Wi-Fi station mode (not connected to anything) so ESP-NOW
  works all the time. Updates and web setup still join home Wi-Fi as before;
  the knob follows the dash to that channel and back.
*/
#pragma once
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "autodash_link.h"
#include <FFat.h>

static bool          link_up = false;             // ESP-NOW running
static wifi_mode_t   link_lastMode = WIFI_MODE_NULL;
static unsigned long link_lastTx = 0, link_lastRx = 0, link_pairUntil = 0;
static uint16_t      link_seq = 0;
static const uint8_t LINK_BCAST[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

// filled in the radio task, used in loop()
static volatile bool link_cmdNew = false;
static LinkCmd       link_cmd;
static volatile bool link_pairNew = false;
static uint8_t       link_pairMac[6];
static uint32_t      link_pairKey;
static bool          link_pairIsBlower = false;

// blower node (its own slot; it only reports in, it never sends climate commands)
static bool          bl_paired = false;
static uint8_t       bl_mac[6];
static uint32_t      bl_key = 0;
static unsigned long bl_lastRx = 0;
static char          bl_ver[12] = "";
static volatile uint8_t bl_out = 0;

// knob firmware version (from its INFO packets) and update progress
static char          link_knobVer[12] = "";
static volatile bool link_ackNew = false;
static LinkUpdAck    link_ack;

// The pairing lives in its own little store (not the web settings file), so restores,
// "reset to defaults" and firmware updates never unpair the knob.
#include <Preferences.h>
static void link_loadPairing() {
  Preferences p;
  p.begin("knoblink", true);
  cfg.knobPaired = p.getBool("paired", false);
  if (p.getBytes("mac", cfg.knobMac, 6) != 6) cfg.knobPaired = false;
  cfg.knobKey = p.getUInt("key", 0);
  bl_paired = p.getBool("bpaired", false);
  if (p.getBytes("bmac", bl_mac, 6) != 6) bl_paired = false;
  bl_key = p.getUInt("bkey", 0);
  p.end();
}
static void link_savePairing() {
  Preferences p;
  p.begin("knoblink", false);
  p.putBool("paired", cfg.knobPaired);
  p.putBytes("mac", cfg.knobMac, 6);
  p.putUInt("key", cfg.knobKey);
  p.putBool("bpaired", bl_paired);
  p.putBytes("bmac", bl_mac, 6);
  p.putUInt("bkey", bl_key);
  p.end();
}

static bool link_isPairedMac(const uint8_t* mac) {
  return cfg.knobPaired && memcmp(mac, cfg.knobMac, 6) == 0;
}

static bool link_isBlower(const uint8_t* mac, uint32_t key) {
  return bl_paired && memcmp(mac, bl_mac, 6) == 0 && key == bl_key;
}

static void link_onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int len) {
  // blower node reports (ping with its output %, and its version)
  if (len >= (int)sizeof(LinkHdr) && link_isBlower(info->src_addr, ((const LinkHdr*)d)->key)) {
    if (link_ok(d, len, LK_CMD, sizeof(LinkCmd))) { bl_out = (uint8_t)((const LinkCmd*)d)->value; bl_lastRx = millis(); }
    else if (link_ok(d, len, LK_INFO, sizeof(LinkInfo))) {
      memcpy(bl_ver, ((const LinkInfo*)d)->version, sizeof(bl_ver)); bl_ver[sizeof(bl_ver) - 1] = 0;
      bl_lastRx = millis();
    }
    return;
  }
  if (link_ok(d, len, LK_CMD, sizeof(LinkCmd))) {
    const LinkCmd* c = (const LinkCmd*)d;
    if (!link_isPairedMac(info->src_addr) || c->h.key != cfg.knobKey) return;   // not our knob
    memcpy(&link_cmd, c, sizeof(link_cmd));
    link_cmdNew = true;
    link_lastRx = millis();
  } else if (link_ok(d, len, LK_INFO, sizeof(LinkInfo))) {
    const LinkInfo* in = (const LinkInfo*)d;
    if (!link_isPairedMac(info->src_addr) || in->h.key != cfg.knobKey) return;
    memcpy(link_knobVer, in->version, sizeof(link_knobVer));
    link_knobVer[sizeof(link_knobVer) - 1] = 0;
    link_lastRx = millis();
  } else if (link_ok(d, len, LK_UPD_ACK, sizeof(LinkUpdAck))) {
    const LinkUpdAck* a = (const LinkUpdAck*)d;
    if (!link_isPairedMac(info->src_addr) || a->h.key != cfg.knobKey) return;
    memcpy(&link_ack, a, sizeof(link_ack));
    link_ackNew = true;
    link_lastRx = millis();
  } else if (link_ok(d, len, LK_PAIR_REQ, sizeof(LinkPair))) {
    if (millis() > link_pairUntil) return;                                        // not pairing now
    memcpy(link_pairMac, info->src_addr, 6);
    link_pairKey = ((const LinkPair*)d)->h.key;
    link_pairIsBlower = strncmp(((const LinkPair*)d)->name, LINK_NAME_BLOWER, sizeof(((LinkPair*)0)->name)) == 0;
    link_pairNew = true;
  }
}

static void link_addPeer(const uint8_t* mac) {
  if (esp_now_is_peer_exist(mac)) return;
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, mac, 6);
  p.channel = 0;                     // whatever channel we're on
  p.ifidx = (WiFi.getMode() & WIFI_MODE_STA) ? WIFI_IF_STA : WIFI_IF_AP;
  p.encrypt = false;
  esp_now_add_peer(&p);
}

// (Re)start ESP-NOW. Called at start-up and whenever Wi-Fi was switched off/on.
static void link_start() {
  if (link_up) { esp_now_deinit(); link_up = false; }
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
  if (WiFi.status() != WL_CONNECTED && !(WiFi.getMode() & WIFI_AP))
    esp_wifi_set_channel(LINK_CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) { Serial.println("[LINK] ESP-NOW start failed"); return; }
  esp_now_register_recv_cb(link_onRecv);
  link_addPeer(LINK_BCAST);
  if (cfg.knobPaired) link_addPeer(cfg.knobMac);
  if (bl_paired) link_addPeer(bl_mac);
  link_up = true;
  link_lastMode = WiFi.getMode();
  Serial.printf("[LINK] ready on channel %d, knob %s\n", WiFi.channel(), cfg.knobPaired ? "paired" : "not paired");
}

void dash_link_setup() { link_loadPairing(); link_start(); }

// ---------------------------------------------------------------- for the screen
bool link_knobConnected() { return cfg.knobPaired && link_lastRx && millis() - link_lastRx < 6000UL; }
bool link_knobPaired() { return cfg.knobPaired; }
bool link_blowerPaired() { return bl_paired; }
bool link_blowerConnected() { return bl_paired && bl_lastRx && millis() - bl_lastRx < 6000UL; }
const char* link_blowerVersion() { return bl_ver; }
int  link_blowerOutput() { return bl_out; }
void link_forgetBlower() {
  bl_paired = false; memset(bl_mac, 0, 6); bl_key = 0; bl_lastRx = 0; bl_ver[0] = 0;
  link_savePairing();
  Serial.println("[LINK] blower node forgotten");
}
bool link_pairing() { return millis() < link_pairUntil; }
int  link_pairSecondsLeft() { return link_pairing() ? (link_pairUntil - millis() + 999) / 1000 : 0; }
void link_startPairing() { link_pairUntil = millis() + 60000UL; Serial.println("[LINK] pairing open for 60 s"); }
void link_stopPairing() { link_pairUntil = 0; }
void link_forgetKnob() {
  cfg.knobPaired = false; memset(cfg.knobMac, 0, 6); cfg.knobKey = 0;
  link_savePairing();
  link_lastRx = 0;
  link_knobVer[0] = 0;
  Serial.println("[LINK] knob forgotten");
}

// ---------------------------------------------------------------- knob firmware update
// 1) join Wi-Fi, read knob_version.txt + download knob.bin from the latest release to /knob.bin
// 2) Wi-Fi off again (back to the knob's channel), wait for the knob to find us
// 3) send it piece by piece; the knob checks the MD5 at the end and restarts into it
enum KnobUpd : uint8_t { KU_IDLE, KU_START, KU_BEGIN, KU_SEND, KU_END, KU_DONE, KU_FAIL };
static KnobUpd       ku_state = KU_IDLE;
static char          ku_msg[96] = "";
static int           ku_pct = 0;
static File          ku_file;
static uint32_t      ku_size = 0, ku_sent = 0;
static String        ku_md5, ku_ver;
static unsigned long ku_txAt = 0, ku_since = 0;
static int           ku_tries = 0;
static bool          ku_force = false;
#define KNOB_FILE "/knob.bin"

// Breadcrumb that survives a crash/restart (not a power cut), printed at the next boot.
RTC_NOINIT_ATTR static char ku_crumb[48];
RTC_NOINIT_ATTR static uint32_t ku_crumbMagic;
static void ku_mark(const char* step) {
  strncpy(ku_crumb, step, sizeof(ku_crumb) - 1); ku_crumb[sizeof(ku_crumb) - 1] = 0;
  ku_crumbMagic = 0xC0FFEE42;
  Serial.printf("[KNOB-UPD] %s\n", step);
  Serial.flush();
}
void link_printCrumb() {
  if (ku_crumbMagic == 0xC0FFEE42 && ku_crumb[0]) Serial.printf("[BOOT] restarted during knob update, last step: %s\n", ku_crumb);
  ku_crumbMagic = 0;
}

const char* link_knobVersion() { return link_knobVer; }
bool link_knobUpdating() { return ku_state != KU_IDLE && ku_state != KU_DONE && ku_state != KU_FAIL; }
const char* link_knobUpdateMsg(int& pct) { pct = ku_pct; return ku_msg; }
void link_startKnobUpdate(bool force) {
  if (link_knobUpdating()) return;
  ku_force = force;
  ku_state = KU_START;
  ku_pct = 0;
  snprintf(ku_msg, sizeof(ku_msg), "Connecting to Wi-Fi...");
}

static void ku_fail(const char* why) {
  ku_crumbMagic = 0;
  if (ku_file) ku_file.close();
  ku_state = KU_FAIL;
  snprintf(ku_msg, sizeof(ku_msg), "Knob update failed: %s", why);
  Serial.printf("[KNOB-UPD] %s\n", ku_msg);
}

static void ku_sendHdr(LinkHdr& h, uint8_t type) { link_hdr(h, type, link_seq++, cfg.knobKey); }

static void ku_sendBegin() {
  LinkUpdBegin b = {};
  ku_sendHdr(b.h, LK_UPD_BEGIN);
  b.size = ku_size;
  strncpy(b.md5, ku_md5.c_str(), sizeof(b.md5) - 1);
  strncpy(b.version, ku_ver.c_str(), sizeof(b.version) - 1);
  esp_now_send(cfg.knobMac, (uint8_t*)&b, sizeof(b));
  ku_txAt = millis();
}

static void ku_sendChunk() {
  LinkUpdData d;
  ku_sendHdr(d.h, LK_UPD_DATA);
  d.offset = ku_sent;
  ku_file.seek(ku_sent);
  d.len = (uint8_t)min<uint32_t>(LINK_UPD_CHUNK, ku_size - ku_sent);
  if (ku_file.read(d.data, d.len) != d.len) { ku_fail("can't read the downloaded file"); return; }
  esp_now_send(cfg.knobMac, (uint8_t*)&d, sizeof(d));
  ku_txAt = millis();
}

static void ku_progress(int pct) {
  ku_pct = pct / 2;                                         // download = first half of the bar
  static int lastTen = -1;
  if (pct / 10 != lastTen) { lastTen = pct / 10; char t[40]; snprintf(t, sizeof(t), "downloading %d%%", pct); ku_mark(t); }
}

// Called from dash_link_loop. The download step blocks for a few seconds (engine is off).
static void ku_step(const DashState& s) {
  unsigned long now = millis();
  if (ku_state == KU_START) {
    if (s.running && !dash_simulation) { ku_fail("stop the engine first"); return; }
    if (!cfg.knobPaired) { ku_fail("no knob paired"); return; }
    if (dash_onUpdateStart) dash_onUpdateStart();
    ku_mark("connecting to Wi-Fi");
    bool ok = ota_wifiConnect();
    if (ok) {
      ku_mark("reading knob_version.txt");
      ok = ota_getReleaseText("knob_version.txt", ku_ver);
      if (ok && !ku_force && link_knobVer[0] && ku_ver == link_knobVer) {
        ota_wifiOff();
        ku_state = KU_DONE;
        snprintf(ku_msg, sizeof(ku_msg), "Knob is up to date (v%s).", link_knobVer);
        return;
      }
      if (ok) {
        snprintf(ku_msg, sizeof(ku_msg), "Downloading knob v%s...", ku_ver.c_str());
        long n = ota_downloadToFile("knob.bin", FFat, KNOB_FILE, ku_md5, ku_progress);
        ok = n > 0;
        ku_size = ok ? n : 0;
      }
    }
    String err = ota_lastError;
    ku_mark(ok ? "download done, Wi-Fi off" : "download failed, Wi-Fi off");
    ota_wifiOff();
    if (dash_onDisplayResync) dash_onDisplayResync();
    link_start();                                     // back on the knob's channel
    if (!ok) { ku_fail(err.length() ? err.c_str() : "no Wi-Fi"); return; }
    ku_file = FFat.open(KNOB_FILE, "r");
    if (!ku_file || ku_file.size() != ku_size) { ku_fail("downloaded file is missing"); return; }
    ku_state = KU_BEGIN;
    ku_mark("sending to knob");
    ku_sent = 0; ku_tries = 0; ku_since = now;
    link_ackNew = false;
    snprintf(ku_msg, sizeof(ku_msg), "Waiting for the knob...");
    Serial.printf("[KNOB-UPD] knob v%s, %u bytes, md5 %s\n", ku_ver.c_str(), (unsigned)ku_size, ku_md5.c_str());
    return;
  }

  // answers from the knob
  if (link_ackNew) {
    link_ackNew = false;
    LinkUpdAck a = link_ack;
    if (a.status == LU_FAIL) { a.msg[sizeof(a.msg) - 1] = 0; ku_fail(a.msg[0] ? a.msg : "knob refused it"); return; }
    if (a.status == LU_DONE) {
      ku_file.close();
      FFat.remove(KNOB_FILE);
      ku_state = KU_DONE;
      ku_pct = 100;
      snprintf(ku_msg, sizeof(ku_msg), "Knob updated to v%s. It's restarting.", ku_ver.c_str());
      link_knobVer[0] = 0;
      Serial.printf("[KNOB-UPD] done\n");
      ku_crumbMagic = 0;
      return;
    }
    if (ku_state == KU_BEGIN || ku_state == KU_SEND) {
      if (a.next <= ku_size) { ku_sent = a.next; ku_tries = 0; ku_since = now; }
      if (ku_sent >= ku_size) { ku_state = KU_END; ku_txAt = 0; }
      else { ku_state = KU_SEND; ku_sendChunk(); }
      ku_pct = 50 + (int)(50LL * ku_sent / ku_size);
      snprintf(ku_msg, sizeof(ku_msg), "Sending to the knob... %d%%", (int)(100LL * ku_sent / ku_size));
    }
  }

  // resend if the knob didn't answer
  if (ku_state == KU_BEGIN && now - ku_txAt > 500) {
    if (now - ku_since > 30000) { ku_fail("the knob didn't answer (is it on?)"); return; }
    ku_sendBegin();
  } else if (ku_state == KU_SEND && now - ku_txAt > 300) {
    if (++ku_tries > 40) { ku_fail("lost the knob part-way (it keeps its old firmware)"); return; }
    ku_sendChunk();
  } else if (ku_state == KU_END && now - ku_txAt > 700) {
    if (now - ku_since > 20000) { ku_fail("the knob didn't confirm the update"); return; }
    LinkHdr e; ku_sendHdr(e, LK_UPD_END);
    esp_now_send(cfg.knobMac, (uint8_t*)&e, sizeof(e));
    ku_txAt = now;
    snprintf(ku_msg, sizeof(ku_msg), "Knob is checking the new firmware...");
  }
}

// ---------------------------------------------------------------- loop()
void dash_link_loop(DashControls& c, const DashData& d, const DashState& s) {
  // Wi-Fi was turned off or changed mode by updates / web setup: bring ESP-NOW back
  wifi_mode_t m = WiFi.getMode();
  if (!link_up || m != link_lastMode || m == WIFI_OFF) {
    static unsigned long lastTry = 0;
    if (millis() - lastTry > 1000) { lastTry = millis(); link_start(); }
    if (!link_up) return;
  }

  // knob firmware update in progress: keep the pieces flowing (up to ~40 ms per pass)
  if (ku_state != KU_IDLE && ku_state != KU_DONE && ku_state != KU_FAIL) {
    unsigned long t0 = millis();
    do { ku_step(s); if (ku_state == KU_SEND || ku_state == KU_BEGIN) delay(1); }
    while ((ku_state == KU_SEND || ku_state == KU_BEGIN) && millis() - t0 < 40);
  }

  // a device asked to pair
  if (link_pairNew && link_pairIsBlower) {
    link_pairNew = false;
    bl_paired = true; memcpy(bl_mac, link_pairMac, 6); bl_key = link_pairKey; bl_lastRx = millis(); bl_ver[0] = 0;
    link_savePairing();
    link_addPeer(bl_mac);
    LinkHdr ack;
    link_hdr(ack, LK_PAIR_ACK, link_seq++, bl_key);
    esp_now_send(bl_mac, (uint8_t*)&ack, sizeof(ack));
    Serial.printf("[LINK] paired with blower node %02X:%02X:%02X:%02X:%02X:%02X\n",
                  bl_mac[0], bl_mac[1], bl_mac[2], bl_mac[3], bl_mac[4], bl_mac[5]);
  }
  if (link_pairNew) {
    link_pairNew = false;
    Config n = cfg;
    n.knobPaired = true; memcpy(n.knobMac, link_pairMac, 6); n.knobKey = link_pairKey;
    {
      cfg = n;
      link_savePairing();
      link_addPeer(cfg.knobMac);
      LinkHdr ack;
      link_hdr(ack, LK_PAIR_ACK, link_seq++, cfg.knobKey);
      esp_now_send(cfg.knobMac, (uint8_t*)&ack, sizeof(ack));
      link_lastRx = millis();
      Serial.printf("[LINK] paired with knob %02X:%02X:%02X:%02X:%02X:%02X\n",
                    n.knobMac[0], n.knobMac[1], n.knobMac[2], n.knobMac[3], n.knobMac[4], n.knobMac[5]);
    }
  }

  // a command from the knob (same rules as the touch buttons on the climate page)
  bool sendNow = false;
  if (link_cmdNew) {
    link_cmdNew = false;
    int v = link_cmd.value;
    switch (link_cmd.what) {
      case LC_SET_F: c.setF = constrain(v, SETPOINT_MIN, SETPOINT_MAX); break;
      case LC_MODE:  if (v >= MODE_OFF && v <= MODE_DEFROST) c.mode = v; break;
      case LC_FAN:   c.fanManual = constrain(v, cfg.fanMinPct, 100); c.mode = MODE_MANUAL; break;
    }
    sendNow = link_cmd.what != LC_PING;               // answer a real change straight away so the knob feels quick
  }

  if (!sendNow && millis() - link_lastTx < 200) return;
  link_lastTx = millis();
  LinkStatus st = {};
  link_hdr(st.h, LK_STATUS, link_seq++, 0);
  st.flags = (link_pairing() ? LK_F_PAIRING : 0) | (s.running ? LK_F_RUNNING : 0) |
             (c.mode == MODE_AUTO && c.autoState == 1 ? LK_F_WARMUP : 0) |
             (c.mode == MODE_AUTO && c.autoState == 2 ? LK_F_CAB_WARM : 0) |
             (!isnan(d.cabF) ? LK_F_CAB_OK : 0) | (!isnan(d.coolantF) ? LK_F_COOL_OK : 0);
  st.mode = c.mode;
  st.setF = c.setF;
  st.fanManual = c.fanManual;
  st.fanOut = c.fanOut;
  st.cabF10 = isnan(d.cabF) ? 0 : (int16_t)lroundf(d.cabF * 10);
  st.coolF10 = isnan(d.coolantF) ? 0 : (int16_t)lroundf(d.coolantF * 10);
  st.setMin = SETPOINT_MIN; st.setMax = SETPOINT_MAX;
  st.fanMin = cfg.fanMinPct;
  st.bannerLvl = s.bannerLvl;
  strncpy(st.banner, s.banner ? s.banner : "", sizeof(st.banner) - 1);
  if (cfg.knobPaired) memcpy(st.knobMac, cfg.knobMac, 6);
  if (bl_paired) memcpy(st.blowerMac, bl_mac, 6);
  esp_now_send(LINK_BCAST, (uint8_t*)&st, sizeof(st));
}
