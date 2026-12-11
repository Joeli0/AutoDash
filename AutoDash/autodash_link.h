/*
  AUTO DASH - wireless link between the dash and the climate knob (ESP-NOW).
  THIS FILE IS SHARED: keep AutoDash/autodash_link.h and ClimateKnob/autodash_link.h identical.

  The dash broadcasts a STATUS packet 5 times a second. A paired knob shows it
  and sends CMD packets back when you turn or press it. The dash stays in charge:
  it applies the command and the next STATUS shows the result.

  Pairing: on the dash, Climate > Knob > Pair opens a 60 s window (STATUS has
  LK_F_PAIRING set). An unpaired knob that hears it sends PAIR_REQ with a random
  key; the dash stores the knob's address + key and answers PAIR_ACK. From then
  on the dash only accepts commands from that knob with that key.

  Radio channel: the dash sits on LINK_CHANNEL unless it's joined home Wi-Fi
  (updates / web setup), where it follows the router's channel. A knob that
  stops hearing the dash steps through channels 1-13 until it finds it again.
*/
#pragma once
#include <stdint.h>

#define LINK_MAGIC    0x4B444141UL   // "AADK"
#define LINK_VERSION  1
#define LINK_CHANNEL  1
#define LINK_LOST_MS  2500            // no STATUS for this long = link lost

enum LinkType : uint8_t { LK_STATUS = 1, LK_CMD = 2, LK_PAIR_REQ = 3, LK_PAIR_ACK = 4,
                          LK_INFO = 5,                                   // knob -> dash: its version
                          LK_UPD_BEGIN = 6, LK_UPD_DATA = 7, LK_UPD_END = 8,   // dash -> knob: new firmware
                          LK_UPD_ACK = 9 };                              // knob -> dash: how far it got

// STATUS flags
#define LK_F_PAIRING   0x01           // dash is accepting a new knob right now
#define LK_F_RUNNING   0x02           // engine running
#define LK_F_CAB_OK    0x04           // cabF10 is valid
#define LK_F_COOL_OK   0x08           // coolF10 is valid
#define LK_F_WARMUP    0x10           // Auto is holding the blower low until the engine warms up
#define LK_F_CAB_WARM  0x20           // Auto has turned the blower off: cab is above the set temperature

// CMD what
enum LinkCmdWhat : uint8_t { LC_PING = 0, LC_SET_F = 1, LC_MODE = 2, LC_FAN = 3 };   // the knob pings every 2 s

struct __attribute__((packed)) LinkHdr {
  uint32_t magic;
  uint8_t  type;
  uint8_t  version;
  uint16_t seq;
  uint32_t key;                       // pairing key (0 in STATUS / PAIR_REQ broadcast)
};

struct __attribute__((packed)) LinkStatus {
  LinkHdr  h;
  uint8_t  flags;
  uint8_t  mode;                      // 0 Off, 1 Manual, 2 Auto, 3 Defrost
  int16_t  setF;                      // set temperature, F
  uint8_t  fanManual;                 // % used in Manual
  uint8_t  fanOut;                    // % the blower is running at
  int16_t  cabF10;                    // cab temp x10
  int16_t  coolF10;                   // coolant temp x10
  uint8_t  setMin, setMax;            // allowed set temperature range
  uint8_t  fanMin;                    // lowest blower %
  uint8_t  bannerLvl;                 // 0 none, 1 warning, 2 alarm
  char     banner[24];                // e.g. "LOW OIL PRESSURE"
  uint8_t  knobMac[6];                // the knob this dash is paired with (all 0 = none)
  uint8_t  blowerMac[6];              // the blower node this dash is paired with (all 0 = none)
};

struct __attribute__((packed)) LinkCmd {
  LinkHdr  h;
  uint8_t  what;                      // LinkCmdWhat
  int16_t  value;
};

struct __attribute__((packed)) LinkPair {
  LinkHdr  h;                         // key = the device's new random key
  char     name[16];                  // LINK_NAME_KNOB or LINK_NAME_BLOWER: decides which slot it pairs into
};
#define LINK_NAME_KNOB   "Climate knob"
#define LINK_NAME_BLOWER "Blower node"
// The blower node also sends LK_CMD / LC_PING every 2 s with value = its output %, plus LK_INFO.

// ---- knob firmware update (dash sends, knob acknowledges every piece)
//  BEGIN (size, md5) -> ACK next=0 ; DATA pieces, each ACKed with the next offset wanted ;
//  END -> ACK status DONE (knob restarts into the new firmware) or FAIL (keeps the old one)
#define LINK_UPD_CHUNK 200
enum LinkUpdStatus : uint8_t { LU_OK = 0, LU_DONE = 1, LU_FAIL = 2 };

struct __attribute__((packed)) LinkInfo {
  LinkHdr  h;
  char     version[12];               // knob firmware version, e.g. "0.2.0"
};

struct __attribute__((packed)) LinkUpdBegin {
  LinkHdr  h;
  uint32_t size;
  char     md5[33];                   // hex MD5 of the whole file
  char     version[12];
};

struct __attribute__((packed)) LinkUpdData {
  LinkHdr  h;
  uint32_t offset;
  uint8_t  len;
  uint8_t  data[LINK_UPD_CHUNK];
};

struct __attribute__((packed)) LinkUpdAck {
  LinkHdr  h;
  uint32_t next;                      // next byte the knob wants
  uint8_t  status;                    // LinkUpdStatus
  char     msg[32];
};

static inline void link_hdr(LinkHdr& h, uint8_t type, uint16_t seq, uint32_t key) {
  h.magic = LINK_MAGIC; h.type = type; h.version = LINK_VERSION; h.seq = seq; h.key = key;
}
static inline bool link_ok(const uint8_t* d, int len, uint8_t type, int size) {
  if (len < size) return false;
  const LinkHdr* h = (const LinkHdr*)d;
  return h->magic == LINK_MAGIC && h->version == LINK_VERSION && h->type == type;
}
