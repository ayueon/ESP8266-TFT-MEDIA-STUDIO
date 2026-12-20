# Firmware Architecture

## Overview

The firmware runs on an ESP8266 clocked at **160 MHz** (`system_update_cpu_freq(160)`) with Wi-Fi sleep disabled (`WIFI_NONE_SLEEP`) to minimize latency and maximize frame throughput.

## Core Components

### 1. HTTP Server (Port 80)
- Built on `ESP8266WebServer`.
- Serves the single-page V4 Web UI directly from flash memory (`PROGMEM`) via `server.send_P()`.
- Handles REST-like control endpoints (`/cmd`, `/text`, `/shape`, `/clear`, `/api/status`) and multipart binary frame uploads (`/upload`, `/frame`).

### 2. WebSocket Server (Port 81)
- Built on `WebSocketsServer` (Links2004).
- Dedicated to high-FPS video streaming (10–30 FPS).
- Uses a lightweight state machine (`wsFrameMode`: `0 = idle`, `1 = RGB565`, `2 = RGB332`).

### 3. Frame Rendering & Buffering
- The ST7735 (`128 × 160` = `20,480` pixels) is driven via hardware SPI at `27 MHz`.
- Incoming bytes are converted into 16-bit RGB565 values and buffered in a `128`-pixel (`256`-byte) `pixelBuffer`.
- Whenever `pixelBuffer` fills, `flushPixels()` pushes it directly to the display via `tft.writePixels()` inside an active `tft.startWrite()` / `tft.setAddrWindow()` transaction.
- For **RGB332** streaming, a precomputed 256-entry `rgb332Table[256]` (512 bytes in RAM) maps each 8-bit pixel to RGB565 in O(1) time.

### 4. Browser-Side Image & Video Conversion
- All decoding, scaling, brightness/contrast adjustments, and color-space conversion (RGBA → RGB565 or RGB332) happen in the browser using an offscreen HTML5 `<canvas>`.
- This keeps the ESP8266 free from heavy decoding overhead.

### 5. Memory Considerations
- The ESP8266 has limited RAM (~40–50 KB free heap after Wi-Fi initialization).
- Because frames are streamed in chunks directly to the TFT via a 256-byte line buffer, the firmware never allocates a full 40 KB framebuffer in RAM.
