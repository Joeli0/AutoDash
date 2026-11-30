# Auto Dash

Tractor engine monitor and control panel on a Waveshare ESP32-S3-Touch-LCD-5 (800x480).

## Layout

| Path | What it is |
|---|---|
| `AutoDash/AutoDash.ino` | Main sketch: display start-up and the 10x/second loop |
| `AutoDash/dash_config.h` | Labels, gauge ranges, warning limits, colors |
| `AutoDash/dash_model.h` | Alarm logic, engine-running detection, blower Auto logic |
| `AutoDash/dash_ui.h` | LVGL GUI: Engine, Climate, Switches, Settings |
| `AutoDash/dash_io_sim.h` | Simulated sensor data (until the Modbus layer is added) |
| `AutoDash/ota.h` | Wi-Fi scan/connect and firmware updates from GitHub Releases |
| `AutoDash/esp_lv_adapter_arduino.*`, `esp_panel_board_custom_conf.h` | Waveshare display/touch port (800x480, touch on) |
| `config/lv_conf.h` | LVGL settings (copy to `Documents/Arduino/libraries/lv_conf.h`) |
| `.github/workflows/release.yml` | Builds `firmware.bin` and publishes a release on each `v*` tag |

## Build locally (Arduino IDE)

- esp32 by Espressif Systems **3.0.7**
- Libraries: lvgl **8.4.0**, ESP32_Display_Panel **1.0.0**, ESP32_IO_Expander **1.0.1**, esp-lib-utils **0.1.2**
- Tools: ESP32S3 Dev Module, USB CDC On Boot: Enabled, Flash Size: 16MB,
  Partition Scheme: 16M Flash (3MB APP/9.9MB FATFS), PSRAM: OPI PSRAM

## Release an update

Change `FW_VERSION` in `AutoDash/version.h` (for example to `"0.3.2"`) and push to `main`.
GitHub Actions builds `firmware.bin` and publishes release `v0.3.2`. On the dash (engine off):
Settings > Check for updates > Install update.
