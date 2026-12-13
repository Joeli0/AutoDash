/*
  AUTO DASH - Waveshare ESP32-S3-Touch-LCD-5B

  Display + touch start-up is taken from Waveshare's 09_lvgl_v8_demo.
  Screen size and touch are set in esp_panel_board_custom_conf.h
  (ESP_PANEL_USE_1024_600_LCD = 0 for the 800x480 board, ESP_OPEN_TOUCH = 1).

  Arduino IDE > Tools:
    Board: ESP32S3 Dev Module        USB CDC On Boot: Enabled
    Flash Size: 16MB (128Mb)         PSRAM: OPI PSRAM
    Partition Scheme: 16M Flash (3MB APP/9.9MB FATFS)
  Libraries: lvgl 8.4.0, ESP32_Display_Panel 1.0.0, ArduinoJson 7.x
*/
#include <Arduino.h>
#include <esp_display_panel.hpp>
#include <esp_err.h>
#include <lvgl.h>
#include "esp_lv_adapter_arduino.h"
#include <esp_lcd_panel_rgb.h>

// LVGL runs in its own task (started by Waveshare's adapter); our code must
// hold its lock whenever it touches the screen from loop().
#define DASH_LOCK()   esp_lv_adapter_lock(-1)
#define DASH_UNLOCK() esp_lv_adapter_unlock()

#include <Preferences.h>
#include "version.h"
#include "dash_config.h"     // factory defaults
#include "dash_model.h"
#include "dash_ui.h"
#include "dash_settings.h"   // saved settings (FFat /config.json)
#include "dash_bus.h"        // Modbus RTU + RS485 bus test (Settings > RS485 bus test)
#include "dash_io_modbus.h"  // real inputs/outputs (or demo data) - set up in web setup
#include "dash_web.h"        // web setup page
#include "dash_link.h"       // wireless climate knob (ESP-NOW)

using namespace esp_panel::drivers;
using namespace esp_panel::board;

DashData     data;
DashState    state;
DashControls ctl;
static LCD*  g_lcd = nullptr;

// The ESP32-S3 streams the picture from PSRAM. If PSRAM is busy for a moment
// (Wi-Fi, flash writes) the image can slip and stay shifted. Asking the RGB
// driver to restart at the next frame start puts it back in place.
void displayResync() {
  if (g_lcd && g_lcd->getRefreshPanelHandle()) esp_lcd_rgb_panel_restart(g_lcd->getRefreshPanelHandle());
}

// Called before Wi-Fi / firmware flashing: put every output in a safe state.
static bool climate_frozen = false;     // set while updating: the forced Off isn't a setting to remember
void outputsOff() {
  climate_frozen = true;
  for (int i = 0; i < 8; i++) ctl.sw[i] = false;
  ctl.mode = MODE_OFF;
  ctl.fanOut = 0;
  io_allOff();
}

// ---------- display + touch start-up (from Waveshare's demo) ----------
static void startDisplay() {
  Board *board = new Board();
  if ((board == nullptr) || !board->init()) {
    Serial.println("Board init failed");
    while (true) delay(1000);
  }

  const esp_lv_adapter_rotation_t rotation = ESP_LV_ADAPTER_ROTATE_0;
  const esp_lv_adapter_tear_avoid_mode_t tear_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_DEFAULT_RGB;
  const uint8_t frame_buffer_count = esp_lv_adapter_get_required_frame_buffer_count(tear_mode, rotation);

  LCD *lcd = board->getLCD();
  if (lcd == nullptr) {
    Serial.println("LCD device is not available");
    while (true) delay(1000);
  }
  g_lcd = lcd;
  auto *lcd_bus = lcd->getBus();
  if (lcd_bus->getBasicAttributes().type == ESP_PANEL_BUS_TYPE_RGB) {
    lcd->configFrameBufferNumber(frame_buffer_count);
    static_cast<BusRGB *>(lcd_bus)->configRGB_BounceBufferSize(lcd->getFrameWidth() * 20);   // bigger buffer = steadier image
  }

  assert(board->begin());

  esp_lv_adapter_config_t adapter_config = ESP_LV_ADAPTER_DEFAULT_CONFIG();
  adapter_config.task_stack_size = 12 * 1024;
  adapter_config.task_priority = 2;
  adapter_config.task_core_id = ARDUINO_RUNNING_CORE;
  ESP_ERROR_CHECK(esp_lv_adapter_init(&adapter_config));

  esp_lv_adapter_display_config_t disp_config = ESP_LV_ADAPTER_DISPLAY_RGB_DEFAULT_CONFIG(
    lcd, lcd->getFrameWidth(), lcd->getFrameHeight(), rotation
  );
  disp_config.profile.use_psram = true;

  lv_display_t *disp = esp_lv_adapter_register_display(&disp_config);
  assert(disp != nullptr);

  if (board->getTouch() != nullptr) {
    esp_lv_adapter_touch_config_t touch_config = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, board->getTouch());
    lv_indev_t *touch = esp_lv_adapter_register_touch(&touch_config);
    assert(touch != nullptr);
  }

  ESP_ERROR_CHECK(esp_lv_adapter_start());
}

// Room for TLS downloads (updates, knob firmware) on the main task - the default 8 KB is tight.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

// ---- climate at power-on: Auto at the default set temp, Off, or the last settings (kept in NVS)
static void climate_restore() {
  if (cfg.climateStart == 1) { ctl.mode = MODE_OFF; return; }
  if (cfg.climateStart != 2) return;
  Preferences p;
  if (!p.begin("climate", true)) return;
  ctl.mode      = constrain(p.getUChar("mode", MODE_AUTO), MODE_OFF, MODE_DEFROST);
  ctl.setF      = constrain(p.getInt("setF", cfg.setpointDefault), SETPOINT_MIN, SETPOINT_MAX);
  ctl.fanManual = constrain(p.getInt("fan", 60), cfg.fanMinPct, 100);
  p.end();
  Serial.printf("[CLIMATE] restored mode %d, %dF, manual %d%%\n", ctl.mode, ctl.setF, ctl.fanManual);
}
// Save the climate settings 5 s after they stop changing (only when "last settings" is chosen).
static void climate_save(int m, int s, int f) {
  Preferences p;
  if (p.begin("climate", false)) { p.putUChar("mode", m); p.putInt("setF", s); p.putInt("fan", f); p.end(); }
  Serial.printf("[CLIMATE] saved mode %d, %dF, manual %d%%\n", m, s, f);
  if (dash_onDisplayResync) dash_onDisplayResync();
}
static void climate_saveService() {
  static int lastMode = -1, lastSet = -1, lastFan = -1;
  static unsigned long changedAt = 0;
  if (cfg.climateStart != 2) { lastMode = -1; changedAt = 0; climate_frozen = false; return; }
  int m = ctl.mode, s = ctl.setF, f = ctl.fanManual;
  if (climate_frozen) {                  // outputs were just forced off (web setup / update): don't remember that,
    climate_frozen = false;              // but keep any change still waiting to be saved, then carry on as normal
    if (changedAt && lastMode >= 0) climate_save(lastMode, lastSet, lastFan);
    changedAt = 0; lastMode = m; lastSet = s; lastFan = f;
    return;
  }
  if (lastMode < 0) { lastMode = m; lastSet = s; lastFan = f; return; }   // starting point: nothing to save
  if (m != lastMode || s != lastSet || f != lastFan) { lastMode = m; lastSet = s; lastFan = f; changedAt = millis() | 1; return; }
  if (changedAt && millis() - changedAt >= 5000) { changedAt = 0; climate_save(m, s, f); }
}

void setup() {
  Serial.begin(115200);
  Serial.println("Auto Dash starting");

  cfg_load();                            // saved settings, or factory defaults
  ctl.setF = cfg.setpointDefault;
  climate_restore();

  startDisplay();

  dash_onUpdateStart = outputsOff;
  dash_onDisplayResync = displayResync;
  dash_webStart = dash_webStartNow;
  dash_webStop  = dash_webStopNow;
  dash_busOpen  = dash_busOpenNow;
  dash_onBusClosed = io_rebuild;
  dash_knobConnected = link_knobConnected;
  dash_knobPairing   = link_pairing;
  dash_knobPairSecs  = link_pairSecondsLeft;
  dash_knobPair      = link_startPairing;
  dash_knobForget    = link_forgetKnob;
  dash_knobVersion   = link_knobVersion;
  dash_knobUpdate    = link_startKnobUpdate;
  dash_knobUpdating  = link_knobUpdating;
  dash_knobUpdateMsg = link_knobUpdateMsg;
  dash_blowerPaired    = link_blowerPaired;
  dash_blowerConnected = link_blowerConnected;
  dash_blowerVersion   = link_blowerVersion;
  dash_blowerOutput    = link_blowerOutput;
  dash_blowerForget    = link_forgetBlower;
  dash_pairStop        = link_stopPairing;
  dash_web_attach(&data, &state, &ctl);
  dash_ui_setup(&ctl);
  io_setup();
  dash_link_setup();
  link_printCrumb();
  {
    const char* why[] = { "unknown", "power on", "external pin", "software restart", "crash (panic)", "interrupt watchdog",
                          "task watchdog", "other watchdog", "deep sleep", "brownout (power dip)", "SDIO" };
    int r = (int)esp_reset_reason();
    Serial.printf("[BOOT] reset reason: %s\n", r >= 0 && r <= 10 ? why[r] : "?");
  }

  Serial.println("Auto Dash ready");
}

void loop() {
  static unsigned long last = 0;
  if (millis() - last >= 100) {            // 10 updates per second
    last = millis();
    io_read(data);
    dash_evaluate(data, state);
    dash_climate(data, state, ctl);
    io_write(ctl);
    dash_ui_update(data, state, ctl);
  }
  static unsigned long lastResync = 0;
  if (millis() - lastResync >= 2000) {    // keep the picture locked in place
    lastResync = millis();
    displayResync();
  }
  dash_ui_service(state);                 // Wi-Fi + updates (only when asked from Settings)
  climate_saveService();
  if (ui_strengthSaveAt && (long)(millis() - ui_strengthSaveAt) >= 0) {   // Auto strength changed on the dash
    ui_strengthSaveAt = 0;
    cfg_save(cfg);
    if (dash_onDisplayResync) dash_onDisplayResync();
  }
  dash_web_loop();                        // web setup page, when it's on
  dash_bus_loop();                        // RS485 bus test, when it's open
  io_service(ctl);                        // one Modbus exchange at a time, between screen updates
  dash_link_loop(ctl, data, state);       // climate knob: status out, commands in
  delay(5);
}
