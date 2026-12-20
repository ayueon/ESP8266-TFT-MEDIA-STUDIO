# Supported Features

| Feature | Status | Description |
|---|---|---|
| **System Dashboard** | Fully implemented | Displays live connection status, free heap, uptime, frame counts, quick controls, and activity log. |
| **Image Studio** | Fully implemented | Browser-side image scaling (`contain`, `cover`, `stretch`), brightness/contrast, RGB565 conversion, and HTTP `/upload`. |
| **Video Studio** | Fully implemented | Browser-decoded video streaming (1–30 FPS), auto-rotation, HTTP `/frame` (<10 FPS) and WebSocket (`F565`/`F332` >=10 FPS). |
| **Display Control Centre** | Fully implemented | Rotation (0°/90°/180°/270°), clear, solid colors, color bars, checkerboard, grid, and gradient patterns. |
| **Text Studio** | Fully implemented | Renders custom text at X/Y coordinates with configurable size (1–4) and foreground/background colors. |
| **Shape Renderer & Demos** | Fully implemented | Draws `rect`, `fillrect`, `circle`, `fillcircle`, `line`, plus `loading`, `bars`, and `target` demos. |
| **Screen Calibration** | Fully implemented | Rotation and solid/color-bar test patterns. Software backlight dimming is not supported without extra hardware. |
| **Remote Control** | Fully implemented | Quick buttons for clear, color test, and rotation. |
| **Terminal** | Fully implemented | Restricted command console (`help`, `clear`, `pattern`, `rotate`, `status`). |
| **Diagnostics & Network** | Fully implemented | Live telemetry from `/api/status` (heap, RSSI, CPU MHz, IP, SSID, frame counters). |
| **Visual Effects** | Partially implemented | Static test patterns work; animated effects (plasma, rain, fire, CRT) are not implemented. |
| **Media Library** | Frontend-only | Stores recent filenames in browser `localStorage`; files are not stored on ESP8266 flash. |
| **Pixel Art Editor** | Frontend-only | Local 128 × 160 browser canvas with PNG export; TFT transfer is not wired to firmware. |
| **Live Drawing** | Frontend-only | Local 128 × 160 browser canvas with PNG export; live TFT streaming is not wired to firmware. |
| **Widgets** | Frontend-only | Displays local browser clock and polled `/api/status` metrics; does not render to the TFT. |
| **Animation Studio** | Frontend-only | UI placeholder; GIF decoding and frame transfer are not implemented. |
| **Configuration Page** | Frontend-only | Read-only display of compile-time hardware/network settings; no runtime Wi-Fi or OTA setup. |
| **Authentication / HTTPS** | Planned | Not implemented. Use only on a trusted local network. |
