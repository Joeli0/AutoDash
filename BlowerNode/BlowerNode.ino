/*
  AUTO DASH - BLOWER NODE
  Board: ESP32-C3 SuperMini  ->  BTS7960 (IBT-2) motor driver  ->  heater blower

  Listens to the dash over the same wireless link as the climate knob (ESP-NOW,
  no router) and runs the blower at the speed the dash asks for (the "Blower %"
  on the dash's Climate page).

  Pairing: on the dash go to Climate > Knob > Pair knob, then power up this node.
  It remembers that dash (the LED goes from fast blinking to steady).
  Hold the BOOT button 5 s to forget the pairing.

  If the dash goes quiet, the node KEEPS THE LAST SPEED (so you don't lose heat),
  and the factory switch on HIGH still gives full blower through the changeover relay.

  Wiring (BTS7960 8-pin header):
    VCC   -> SuperMini 3V3        (3.3 V logic: no level shifter needed)
    GND   -> SuperMini GND
    R_EN  -> 3V3     L_EN -> 3V3  (always enabled)
    RPWM  -> GPIO 4  (speed)
    LPWM  -> GND
    R_IS / L_IS -> not connected
  Power: 12 V -> 5 V buck -> SuperMini 5V pin; all grounds joined.
  BTS7960 B+ / B- = factory fused blower feed / ground; M+ -> blower (via relay 87a).

  Arduino IDE settings (Tools menu):
    Board: ESP32C3 Dev Module      USB CDC On Boot: Enabled
*/
#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>
#include <Preferences.h>
#include "autodash_link.h"

#define NODE_VERSION "0.1.0"

#define PIN_PWM     4        // -> BTS7960 RPWM
#define PIN_LED     8        // SuperMini blue LED (on when LOW)
#define PIN_BOOT    9        // SuperMini BOOT button (LOW when pressed)
#define PWM_FREQ    20000    // 20 kHz: above hearing, no motor whine
#define PWM_BITS    10
#define RAMP_PCT_PER_50MS 5  // soften speed changes (easier on the motor and fuse)

Preferences prefs;
static bool     paired = false;
static uint8_t  dashMac[6];
static uint8_t  channel = LINK_CHANNEL;
static unsigned long hopAt = 0;

static volatile bool    st_new = false;
static volatile uint8_t st_fan = 0;
static unsigned long    st_at = 0;          // last STATUS from our dash
static volatile bool    pairSeen = false;   // heard a dash that is pairing
static uint8_t          candMac[6];

static int   target = 0;                     // % the dash wants
static float output = 0;                     // % we're putting out (ramped)
static bool  everLinked = false;

static void onRecv(const esp_now_recv_info_t* info, const uint8_t* d, int len) {
  if (!link_ok(d, len, LK_STATUS, sizeof(LinkStatus))) return;
  const LinkStatus* s = (const LinkStatus*)d;
  if (paired) {
    if (memcmp(info->src_addr, dashMac, 6) != 0) return;     // another dash
    st_fan = s->fanOut;
    st_new = true;
  } else if ((s->flags & LK_F_PAIRING) && !pairSeen) {
    memcpy(candMac, info->src_addr, 6);
    pairSeen = true;
  }
}

static void setOutput(float pct) {
  int duty = (int)lroundf(constrain(pct, 0.0f, 100.0f) * ((1 << PWM_BITS) - 1) / 100.0f);
  ledcWrite(PIN_PWM, duty);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  pinMode(PIN_BOOT, INPUT_PULLUP);
  ledcAttach(PIN_PWM, PWM_FREQ, PWM_BITS);
  setOutput(0);                                 // blower off until the dash says otherwise

  prefs.begin("blower", false);
  paired = prefs.getBool("paired", false);
  if (prefs.getBytes("dash", dashMac, 6) != 6) paired = false;

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) Serial.println("[BLOWER] ESP-NOW start failed");
  esp_now_register_recv_cb(onRecv);
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  Serial.printf("[BLOWER] v%s  %02X:%02X:%02X:%02X:%02X:%02X  %s\n", NODE_VERSION,
                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], paired ? "paired" : "not paired");
}

void loop() {
  unsigned long now = millis();

  // ---- pairing: remember the first dash we hear with its pairing window open
  if (!paired && pairSeen) {
    memcpy(dashMac, candMac, 6);
    prefs.putBytes("dash", dashMac, 6);
    prefs.putBool("paired", true);
    paired = true;
    pairSeen = false;
    Serial.printf("[BLOWER] paired with dash %02X:%02X:%02X:%02X:%02X:%02X\n",
                  dashMac[0], dashMac[1], dashMac[2], dashMac[3], dashMac[4], dashMac[5]);
  }

  // ---- speed from the dash
  if (st_new) {
    st_new = false;
    st_at = now;
    everLinked = true;
    target = st_fan;
  }
  bool linked = paired && st_at && now - st_at < LINK_LOST_MS;
  // link lost: keep the last speed (target unchanged). Never linked since power-up: stay off.
  if (!everLinked) target = 0;

  // ---- ramp towards the target
  static unsigned long rampAt = 0;
  if (now - rampAt >= 50) {
    rampAt = now;
    float step = RAMP_PCT_PER_50MS;
    if (output < target) output = min((float)target, output + step);
    else if (output > target) output = max((float)target, output - step);
    setOutput(output);
  }

  // ---- find the dash: step through channels while we can't hear it
  if (!linked && now - hopAt > 450) {
    hopAt = now;
    channel = channel % 13 + 1;
    esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
  }

  // ---- BOOT button held 5 s: forget pairing
  static unsigned long downAt = 0;
  static bool wasDown = false;
  bool down = digitalRead(PIN_BOOT) == LOW;
  if (down && !wasDown) downAt = now;
  if (down && paired && now - downAt > 5000) {
    prefs.putBool("paired", false);
    paired = false;
    everLinked = false;
    st_at = 0;
    Serial.println("[BLOWER] pairing forgotten");
  }
  wasDown = down;

  // ---- LED: fast blink = not paired, slow blink = looking for dash, steady = connected
  bool led = !paired ? (now / 100) % 2 : !linked ? (now / 500) % 2 : true;
  digitalWrite(PIN_LED, led ? LOW : HIGH);

  static unsigned long logAt = 0;
  if (now - logAt > 5000) {
    logAt = now;
    Serial.printf("[BLOWER] %s, channel %d, %s, blower %d%% (out %.0f%%)\n",
                  paired ? "paired" : "not paired", channel,
                  linked ? "dash connected" : (everLinked ? "dash lost - holding last speed" : "looking for dash"),
                  target, output);
  }
  delay(5);
}
