# Firmware

This directory contains the ESP8266 Arduino firmware for **ESP8266 TFT Media Studio**.

## Files

- `TFT_Media_Studio.ino` — Main Arduino sketch (V3.1 Firmware Core + V4 Web UI).
- `secrets.example.h` — Template for Wi-Fi and Access Point credentials.
- `secrets.h` — *(You must create this locally)* Your actual credentials. Ignored by Git.

## Quick Setup

1. Copy `secrets.example.h` to `secrets.h`.
2. Fill in your `WIFI_SSID`, `WIFI_PASSWORD`, `AP_SSID`, and `AP_PASSWORD`.
3. Open `TFT_Media_Studio.ino` in the Arduino IDE and upload to your NodeMCU ESP8266.
