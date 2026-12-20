# Hardware Connections

## Pin Mapping

| TFT Pin | ESP8266 GPIO | NodeMCU Label | Function |
|---|---|---|---|
| `CS` | GPIO5 | D1 | SPI Chip Select |
| `DC` | GPIO4 | D2 | Data / Command Select |
| `RST` | GPIO16 | D0 | Hardware Reset |
| `SCK` | GPIO14 | D5 | Hardware SPI Clock |
| `MOSI` | GPIO13 | D7 | Hardware SPI MOSI (SDA) |
| `VCC` | — | 3V3 / VIN | Power supply (check module regulator) |
| `GND` | GND | GND | Common Ground |
| `LED` | — | 3V3 | Backlight supply |

## Power Requirements

- The ESP8266 operates at **3.3V logic**.
- Check whether your ST7735 breakout board has an onboard 3.3V regulator (some boards accept 5V on `VCC`, while others require 3.3V).
- Ensure your USB port or power supply can deliver at least **500 mA** to prevent brownouts during Wi-Fi transmission.

## Common Wiring Mistakes

- **Swapping `SCK` and `MOSI`**: On ST7735 modules, `MOSI` is often labeled `SDA` and `SCK` is labeled `SCL`.
- **Connecting `RST` to a boot-strapping pin**: GPIO16 (`D0`) is used safely here; avoid GPIO0, GPIO2, or GPIO15 unless you know their boot states.
- **Unpowered Backlight (`LED` / `BLK`)**: If the display initializes but stays dark, verify the `LED` pin is connected to 3.3V (with a current-limiting resistor if your module does not include one).

## Hardware Precautions

- Do not apply 5V directly to ESP8266 GPIO pins.
- Keep SPI jumper wires short (< 15 cm) since the firmware configures SPI at **27 MHz** (`tft.setSPISpeed(27000000)`). If you see visual glitches, reduce the SPI speed to `16000000` in `setup()`.
