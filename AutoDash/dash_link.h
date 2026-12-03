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

static bool link_isPairedMac(const uint8_t* mac) {
  return cfg.knobPaired && memcmp(mac, cfg.knobMac, 6) == 0;
}

static void link_onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int len) {
  if (link_ok(d, len, LK_CMD, sizeof(LinkCmd))) {
    const LinkCmd* c = (const LinkCmd*)d;
    if (!link_isPairedMac(info->src_addr) || c->h.key != cfg.knobKey) return;   // not our knob
    memcpy(&link_cmd, c, sizeof(link_cmd));
    link_cmdNew = true;
    link_lastRx = millis();
  } else if (link_ok(d, len, LK_PAIR_REQ, sizeof(LinkPair))) {
    if (millis() > link_pairUntil) return;                                        // not pairing now
    memcpy(link_pairMac, info->src_addr, 6);
    link_pairKey = ((const LinkPair*)d)->h.key;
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
  link_up = true;
  link_lastMode = WiFi.getMode();
  Serial.printf("[LINK] ready on channel %d, knob %s\n", WiFi.channel(), cfg.knobPaired ? "paired" : "not paired");
}

void dash_link_setup() { link_start(); }

// ---------------------------------------------------------------- for the screen
bool link_knobConnected() { return cfg.knobPaired && link_lastRx && millis() - link_lastRx < 6000UL; }
bool link_pairing() { return millis() < link_pairUntil; }
int  link_pairSecondsLeft() { return link_pairing() ? (link_pairUntil - millis() + 999) / 1000 : 0; }
void link_startPairing() { link_pairUntil = millis() + 60000UL; Serial.println("[LINK] pairing open for 60 s"); }
void link_forgetKnob() {
  Config n = cfg;
  n.knobPaired = false; memset(n.knobMac, 0, 6); n.knobKey = 0;
  if (cfg_save(n)) cfg = n;
  link_lastRx = 0;
  Serial.println("[LINK] knob forgotten");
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

  // a knob asked to pair
  if (link_pairNew) {
    link_pairNew = false;
    Config n = cfg;
    n.knobPaired = true; memcpy(n.knobMac, link_pairMac, 6); n.knobKey = link_pairKey;
    if (cfg_save(n)) {
      cfg = n;
      link_addPeer(cfg.knobMac);
      LinkHdr ack;
      link_hdr(ack, LK_PAIR_ACK, link_seq++, cfg.knobKey);
      esp_now_send(cfg.knobMac, (uint8_t*)&ack, sizeof(ack));
      link_pairUntil = 0;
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
  esp_now_send(LINK_BCAST, (uint8_t*)&st, sizeof(st));
}
