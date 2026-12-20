# Contributing to ESP8266 TFT Media Studio

Thank you for your interest in contributing to **ESP8266 TFT Media Studio**.

## How to Contribute

1. Fork the repository.
2. Create a feature or bugfix branch (`git checkout -b feature/your-feature`).
3. Make your changes and test them on real ESP8266 + ST7735 hardware where possible.
4. Keep documentation in `README.md` and `documentation/` accurate and in sync with the firmware.
5. Never commit `firmware/secrets.h` or any personal Wi-Fi credentials.
6. Open a Pull Request describing the change, hardware tested, and any limitations.

## Coding Guidelines

- Keep ESP8266 RAM (heap) usage minimal; store static web assets in `PROGMEM`.
- Avoid blocking loops without calling `yield()`.
- Clearly distinguish between fully implemented firmware features and frontend-only UI placeholders.
