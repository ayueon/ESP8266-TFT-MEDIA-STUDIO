# Troubleshooting

## TFT Not Initializing or Blank Display
- Verify wiring against [hardware-connections.md](hardware-connections.md), especially `CS` (GPIO5), `DC` (GPIO4), `RST` (GPIO16), `SCK` (GPIO14), and `MOSI` (GPIO13).
- Check that the `LED` (backlight) pin is powered.
- If your ST7735 panel has a different tab color (red or green tab), try changing `tft.initR(INITR_BLACKTAB);` in `setup()` to `INITR_GREENTAB` or `INITR_REDTAB`.

## Visual Glitches or Corrupted Frames
- The firmware sets SPI speed to `27000000` (27 MHz). Long jumper wires can cause signal integrity issues. Lower `tft.setSPISpeed(27000000);` to `16000000` in `setup()`.
- Ensure a solid common `GND` connection between the ESP8266 and the TFT.

## Wi-Fi Connection Failures & Access Point Fallback
- Verify `WIFI_SSID` and `WIFI_PASSWORD` in `firmware/secrets.h`.
- Remember that the ESP8266 only supports **2.4 GHz Wi-Fi** (not 5 GHz).
- If connection fails after 15 seconds, the board automatically starts an Access Point (`AP_SSID` from `secrets.h`) accessible at `http://192.168.4.1`.

## Upload Errors (Arduino IDE)
- Hold the `FLASH` button if your NodeMCU does not auto-reset.
- Lower the upload baud rate to `115200`.
- Verify that `firmware/secrets.h` exists before compiling.

## WebSocket Disconnections
- Ensure port `81` is not blocked by a local firewall or browser extension.
- Avoid opening multiple browser tabs streaming video simultaneously.

## Slow Video Playback
- Switch **Colour mode** to **Turbo RGB332** (halves bandwidth from 40 KB to 20 KB per frame).
- Move the ESP8266 closer to your Wi-Fi router (check RSSI in Diagnostics; aim for better than `-65 dBm`).

## Memory Limitations
- The ESP8266 has limited heap. If free heap drops critically low, reboot the device and avoid sending malformed requests.
