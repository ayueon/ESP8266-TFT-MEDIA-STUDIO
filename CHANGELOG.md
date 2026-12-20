# Changelog

All notable changes to this project will be documented in this file.

## [4.0.0] - 2026-12-20

### Added
- Structured open-source repository layout (`firmware/`, `documentation/`, `assets/`, `examples/`).
- Externalized Wi-Fi and Access Point credentials into `firmware/secrets.h` (excluded via `.gitignore`) with `firmware/secrets.example.h` template.
- Comprehensive technical documentation covering hardware wiring, firmware architecture, supported features, and troubleshooting.
- JSON string escaping (`escapeJSON`) in `/api/status` to prevent malformed responses when commands contain special characters.

### Fixed
- Prevented shared-state collision between HTTP uploads (`/upload`, `/frame`) and active WebSocket frames by calling `abortWSFrame()` on HTTP upload start.
- Added `yield()` in `handleWSData()` to improve watchdog stability during sustained high-FPS WebSocket streaming.
- Updated `handleText()` and `handleShape()` coordinate bounds to use rotation-aware `tft.width()` and `tft.height()`.

### Existing Core (V3.1 Firmware Core / V4 Web UI)
- Browser-based V4 Web UI served from `PROGMEM` on HTTP port 80.
- High-speed WebSocket video streaming on port 81 supporting RGB565 (`F565`) and Turbo RGB332 (`F332`) modes.
- Image Studio, Video Studio, Display Control Centre, Text & Shape Studio, Terminal, and System Diagnostics.
