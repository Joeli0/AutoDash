/*
  AUTO DASH - simulated IO for bench testing the GUI with no sensors attached.
  Swap this include for the Modbus IO layer once the RS485 boards are wired.
*/
#pragma once
#include "dash_model.h"

extern bool dash_simulation;
void io_setup() { dash_simulation = true; }   // fake data: don't block updates on "engine running"

void io_read(DashData& d) {
  float t = millis() / 1000.0f;
  d.ioOk     = true;
  d.oilPsi   = 42 + 6 * sinf(t * 0.7f);
  d.coolantF = min(186.0f, 90.0f + t * 2.0f);          // warms up over ~50 s
  d.volts    = 14.2f + 0.1f * sinf(t * 1.3f);
  d.fuelPct  = 62 - fmodf(t * 0.5f, 60);               // slowly drains, triggers LOW FUEL
  d.cabF     = min(70.0f, 45.0f + t * 0.4f);
  d.cabRh    = 41;
  bool blink = ((int)(t * 2)) % 2;
  d.ind[0]   = blink;                                  // left turn flashing
  d.ind[2]   = true;                                   // high beam on
  for (int i = 3; i < 6; i++) d.ind[i] = false;
  d.ind[1]   = false;
}

void io_write(const DashControls& c) {
  static unsigned long last = 0;
  if (millis() - last < 2000) return;
  last = millis();
  Serial.printf("[IO] blower %d%%  relays:", c.fanOut);
  for (int i = 0; i < 8; i++) Serial.print(c.sw[i] ? " 1" : " 0");
  Serial.println();
}
