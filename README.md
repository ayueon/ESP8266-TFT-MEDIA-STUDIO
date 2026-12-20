# ESP8266 TFT Media Studio

A browser-based media and display control studio for **ESP8266** and **ST7735 TFT** displays, featuring image rendering, real-time WebSocket video streaming, text and shape rendering, display controls, and live system diagnostics.

---

## Architecture Overview

```mermaid
flowchart TD
    A[Browser Web UI] -->|Wi-Fi Local Network| B[ESP8266 HTTP Server :80]
    A -->|Wi-Fi WebSocket >=10 FPS| C[ESP8266 WebSocket Server :81]
    B --> D[Command / Upload / Frame Processing]
    C --> D
    D -->|SPI @ 27 MHz| E[ST7735 128x160 TFT Display]
```

---

## Feature Overview

- **Image Studio**: Browser-side resizing, fitting (`contain`, `cover`, `stretch`), brightness/contrast adjustment, and RGB565 upload via HTTP.
- **Video Studio**: Browser-decoded video playback streamed to the TFT at 1–30 FPS (HTTP `/frame` below 10 FPS; WebSocket port 81 at 10 FPS and above), with automatic portrait/landscape rotation and Turbo RGB332 mode.
- **Display Control Centre**: Screen rotation (0°/90°/180°/270°), solid color fills, and built-in test patterns (color bars, checkerboard, grid, gradient).
- **Text & Graphics Studio**: Direct rendering of text strings, geometric primitives (`rect`, `fillrect`, `circle`, `fillcircle`, `line`), and built-in demo graphics.
- **System Diagnostics & Terminal**: Real-time heap, Wi-Fi RSSI, uptime, frame counters, and a restricted command terminal.

---

## Hardware Requirements

- **Microcontroller**: NodeMCU ESP8266 (or compatible ESP8266 board)
- **Display**: ST7735 128 × 160 SPI TFT LCD (`INITR_BLACKTAB`)
- **Power**: Stable 5V USB / 3.3V regulated supply suitable for both ESP8266 and TFT module

---

## Wiring Table

| TFT Pin | ESP8266 GPIO | NodeMCU Pin |
|---|---|---|
| CS | GPIO5 | D1 |
| DC | GPIO4 | D2 |
| RST | GPIO16 | D0 |
| SCK | GPIO14 | D5 |
| MOSI | GPIO13 | D7 |
| VCC | Appropriate module supply | 3V3 / VIN (check module specs) |
| GND | GND | GND |
| LED | Backlight supply | 3V3 (or current-limited supply) |

See [documentation/hardware-connections.md](documentation/hardware-connections.md) for power details and precautions.

---

## Software Requirements & Dependencies

- **Arduino IDE** (1.8.x or 2.x) or PlatformIO
- **ESP8266 Arduino Core**: [esp8266/Arduino](https://github.com/esp8266/Arduino)
- **Adafruit GFX Library**: [adafruit/Adafruit-GFX-Library](https://github.com/adafruit/Adafruit-GFX-Library)
- **Adafruit ST7735 and ST7789 Library**: [adafruit/Adafruit-ST7735-Library](https://github.com/adafruit/Adafruit-ST7735-Library)
- **WebSockets** by Markus Sattler (Links2004): [Links2004/arduinoWebSockets](https://github.com/Links2004/arduinoWebSockets)

---

## Installation & Configuration

1. Clone this repository:
   ```bash
   git clone https://github.com/<your-username>/ESP8266-TFT-MEDIA-STUDIO.git
   cd ESP8266-TFT-MEDIA-STUDIO
   ```
2. Install the required libraries via Arduino IDE **Library Manager** and install the **ESP8266 Board Package** via **Boards Manager**.
3. Create your local credentials file from the template:
   ```bash
   cp firmware/secrets.example.h firmware/secrets.h
   ```
4. Edit `firmware/secrets.h` with your Wi-Fi credentials and fallback Access Point password:
   ```cpp
   #define WIFI_SSID "YOUR_WIFI_SSID"
   #define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
   #define AP_SSID "ESP8266-TFT"
   #define AP_PASSWORD "CHANGE_THIS_PASSWORD"
   ```
   > `firmware/secrets.h` is listed in `.gitignore` and must never be committed.

---

## Upload Instructions

1. Open `firmware/TFT_Media_Studio.ino` in the Arduino IDE.
2. Select **Board**: `NodeMCU 1.0 (ESP-12E Module)` (or your specific ESP8266 board).
3. Select the appropriate **Port** and set **Upload Speed** (e.g., `115200` or `921600`).
4. Click **Upload**.
5. Open **Serial Monitor** at `115200` baud to view the assigned IP address.

---

## Accessing the Web Interface

- **Station Mode (Wi-Fi connected)**: Open `http://<ESP8266_IP>` printed in the Serial Monitor.
- **Access Point Fallback**: If Wi-Fi connection fails after 15 seconds, the ESP8266 starts an Access Point (`AP_SSID`) and serves the UI at `http://192.168.4.1`.

---

## Available HTTP Endpoints (Port 80)

| Method | Endpoint | Description |
|---|---|---|
| `GET` | `/` | Serves the V4 Web UI dashboard |
| `POST` | `/upload` | Multipart upload of a raw 40,960-byte RGB565 frame |
| `POST` | `/frame` | Video frame upload (same handler as `/upload`, used below 10 FPS) |
| `GET` | `/clear` | Clears the TFT screen to black |
| `GET` | `/cmd` | Executes display commands (`op=clear`, `pattern`, `rotation`, `demo`) |
| `GET` | `/text` | Renders text (`text`, `x`, `y`, `size`, `fg`, `bg`) |
| `GET` | `/shape` | Renders shapes (`type`, `x`, `y`, `w`, `h`, `color`) |
| `GET` | `/api/status` | Returns JSON telemetry (`heap`, `rssi`, `uptime`, `frames`, `failed`, `commands`, `cpu`, `rotation`, `ssid`, `ip`, `last`, `error`) |

---

## WebSocket Streaming Protocol (Port 81)

Used by Video Studio when playback is set to **10 FPS or higher**:

1. **Frame Header (Text Message, 4 bytes)**:
   - `F565` — Initializes an **RGB565** frame (`40,960` bytes total, 2 bytes/pixel, little-endian).
   - `F332` — Initializes a **Turbo RGB332** frame (`20,480` bytes total, 1 byte/pixel `RRRGGGBB`, expanded on the ESP8266 via a 256-entry RGB565 lookup table).
2. **Frame Payload (Binary Messages)**:
   - The browser splits the frame buffer into **4,096-byte chunks** (`data.subarray(offset, offset + 4096)`) and sends them sequentially.
   - In RGB565 mode, each binary chunk must have an even byte length.
   - The firmware accumulates pixels into a 128-pixel (`256`-byte) buffer and writes directly to the ST7735 via `tft.writePixels()`.
   - Backpressure: the browser skips capturing new frames if `ws.bufferedAmount > 8192`.

---

## Supported Formats & Limitations

- **Supported Pixel Formats**: Little-endian **RGB565** (16-bit, 40,960 bytes/frame) and **RGB332** (8-bit, 20,480 bytes/frame).
- **Resolution**: Fixed to `128 × 160` (20,480 pixels; swaps to `160 × 128` in landscape rotation).
- **Frontend-Only Modules**: *Animation Studio*, *Pixel Art*, *Live Drawing*, *Widgets*, *Media Library* (localStorage), and *Configuration* (read-only) are currently frontend-only or local browser previews. See [documentation/supported-features.md](documentation/supported-features.md) for the full matrix.

---

## Security Notes

- **No Authentication**: The HTTP server (port 80) and WebSocket server (port 81) have **no authentication, access control, or TLS encryption**.
- **Trusted Local Network Only**: Do **not** expose this device to the public internet or untrusted networks.
- **Credentials**: Always keep `firmware/secrets.h` out of version control and change the default `AP_PASSWORD`.

---

## Troubleshooting

See [documentation/troubleshooting.md](documentation/troubleshooting.md) for solutions to blank screens, Wi-Fi failures, WebSocket disconnects, and slow video playback.

---

## Future Development Roadmap

- Wire *Pixel Art* and *Live Drawing* canvases to the WebSocket binary frame endpoint.
- Add client-side GIF decoding for *Animation Studio*.
- Add optional HTTP Basic Authentication and runtime Wi-Fi configuration (WiFiManager).
- Add PWM backlight brightness control for boards with a wired backlight GPIO.

---

## License

This project is licensed under the **MIT License** — see the [LICENSE](LICENSE) file for details.
