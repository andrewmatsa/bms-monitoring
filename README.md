# JK-BMS WiFi Bridge for ESP32

ESP32-based project that reads data from a JK-BMS and makes it available over WiFi.

The repository includes two firmware roles:
- **Transmitter**: reads JK-BMS over UART and exposes data via HTTP API + web UI.
- **Receiver**: fetches data from the transmitter, shows it on an ST7789 TFT display, and provides its own setup web UI.

## Features

- JK-BMS data acquisition (voltage, current, SOC, temperatures, cell min/max, delta, charge/discharge states)
- WiFi setup via browser (credentials stored in ESP32 `Preferences`)
- Built-in AP mode for first-time configuration
- Mobile-friendly web interface
- JSON API endpoints for integrations
- LittleFS support for frontend assets with firmware fallback templates
- Support for both ESP32 WROOM-32 and ESP32-S3 transmitter hardware

## Hardware

### 1) Transmitter (ESP32 + JK-BMS)

Supported boards:
- ESP32 WROOM-32 (`env:bms_transmitter`)
- ESP32-S3 DevKitC-1 (`env:bms_transmitter_s3`)

JK-BMS UART wiring:
- **ESP32 WROOM-32**: `RX=GPIO16`, `TX=GPIO17`
- **ESP32-S3**: `RX=GPIO18`, `TX=GPIO17`
- Common ground: `GND -> GND`

### 2) Receiver (ESP32-S3 + ST7789 display)

Board:
- ESP32-S3 DevKitC-1 (`env:display_receiver`)

ST7789 wiring (as implemented in code):
- `CS=5`
- `DC=12`
- `RST=13`
- `MOSI=4`
- `SCLK=2`
- `BL=14`
- Display size: `240x280`

## Project Structure

- `src/main_transmitter.cpp` - transmitter firmware
- `src/main_receiver.cpp` - receiver firmware
- `src/frontend_handler.cpp` / `src/frontend_handler.h` - shared web frontend handling
- `include/config.h` - shared network/web constants
- `platformio.ini` - PlatformIO environments and build options

## Default Network Settings

From source code defaults:
- AP password: `12345678`
- AP channel: `1`
- Web server port: `80`
- Transmitter AP SSID: `ESP32-Transmitter`
- Receiver AP SSID: `ESP32-Receiver`
- mDNS hostnames:
  - Transmitter: `esp_trans.local`
  - Receiver: `esp_rec.local`

## Build and Flash (PlatformIO)

### Requirements

- [PlatformIO Core](https://platformio.org/install)
- USB drivers for your ESP32 boards

### Build

```bash
pio run -e bms_transmitter
pio run -e bms_transmitter_s3
pio run -e display_receiver
```

### Flash

```bash
pio run -e bms_transmitter -t upload
pio run -e bms_transmitter_s3 -t upload
pio run -e display_receiver -t upload
```

### Serial Monitor

```bash
pio device monitor -b 115200
```

## First-Time Setup

1. Flash the firmware to your transmitter and/or receiver board.
2. Connect to the device AP:
   - `ESP32-Transmitter` or `ESP32-Receiver`
3. Open the configuration page in a browser (typically `http://192.168.4.1`).
4. Enter your WiFi credentials.
5. On receiver, also set transmitter IP/host.
6. Save settings and wait for automatic restart.

## HTTP API

### Transmitter

Available endpoints:
- `/`
- `/settings` (`GET`, `POST`)
- `/data`
- `/api/data`
- `/status`
- `/api/status`
- `/api/clients`
- `/clients`
- `/debug`
- `/frontend/mobile.css`
- `/frontend/mobile.js`

### Receiver

Available endpoints:
- `/`
- `/settings` (`GET`, `POST`)
- `/api/data`
- `/api/status`
- `/api/clients`
- `/frontend/mobile.css`
- `/frontend/mobile.js`

## Notes

- This project is intended for local-network telemetry and display.
- Receiver is configured to poll data periodically from the transmitter.
- If LittleFS frontend files are missing, firmware fallback HTML/CSS/JS is used automatically.

## License

Add your preferred license (for example, MIT) in a `LICENSE` file.
