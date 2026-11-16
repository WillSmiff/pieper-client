# Pager client (LilyGo T-Display S3)

Firmware for pager devices that work with a central server (`pieper_server`). Each device
stays connected to the server over a WebSocket. When a page arrives it shows the message, flashes
the screen (and optionally drives a buzzer or vibration motor), and sends an acknowledgement back
to the server.

## Features

- Connects to one of several configured WiFi networks and reconnects automatically.
- `ws://` or `wss://` connection to `/ws/device`, authenticated with a per-device bearer token.
- After every (re)connect it asks the server for missed pages (`sync`), so pages sent while the
  device was offline still arrive.
- Keeps the last 10 pages in flash, so they survive a reboot. You can browse them with the buttons.
- Chooses the largest font that fits the message and wraps on word boundaries. UTF-8 is converted
  to ASCII (é becomes e, € becomes EUR, and so on), because the display fonts only have ASCII.
- Status bar with the clock (NTP, local time zone), connection state, WiFi signal and battery.
- The backlight turns off after 30 s of inactivity and comes back on for a new page or a button
  press.

## Buttons

| Button | Action |
|---|---|
| any button, while a page is new | mark it as read and stop the alert |
| any button, while the screen is off | wake the screen |
| **KEY** (GPIO14) | show the next older page |
| **BOOT** (GPIO0) | show the next newer page |
| hold **BOOT** | info screen: device name, server, WiFi/IP, battery, firmware |

## Build and flash

Install [PlatformIO](https://platformio.org/) (the VS Code extension or `pip install platformio`).

1. Register the device on the server. The token is printed only once:
   ```bash
   python manage.py add-device pager-01
   ```
2. Copy `include/secrets.example.h` to `include/secrets.h`. Fill in your WiFi networks, the
   server host, port and TLS setting, and the device token. `secrets.h` is gitignored.
3. Plug in the board over USB-C and run:
   ```bash
   pio run -t upload
   pio device monitor
   ```
   If the upload fails, hold **BOOT**, tap **RST**, release **BOOT**, and try again.

Each device needs its own token, so every pager gets its own `secrets.h` build.

### Testing against a local server

Start the server with `--host 0.0.0.0`. In `secrets.h` use your PC's LAN IP, port `8000` and
`SERVER_TLS 0`. Make sure the Windows firewall allows inbound connections to port 8000.

### TLS

With `SERVER_TLS 1` and no `SERVER_CA_CERT`, the connection is encrypted but the server's identity
is **not** checked. For a server behind Caddy or Let's Encrypt, paste the *ISRG Root X1*
certificate (PEM) into `SERVER_CA_CERT` so the device verifies the server.

## Configuration

`include/config.h` holds the non-secret settings: screen timeout, alert duration, brightness,
history size, time zone (default Europe/Amsterdam) and the optional alert output pin.

To add a buzzer or vibration motor, connect an active buzzer, or a motor through a transistor, to
a free GPIO (for example 16 or 21) and set `PIN_ALERT` to that pin. It pulses during the alert.

## Code layout

| File | Purpose |
|---|---|
| `src/main.cpp` | setup/loop, buttons, alert and screen-timeout logic |
| `src/conn.cpp` | WiFi and WebSocket connection, protocol handling (sync, page, ack) |
| `src/store.cpp` | page history and last-seen id, persisted in NVS |
| `src/ui.cpp` | rendering with TFT_eSPI into a full-screen sprite |
| `src/text.cpp` | UTF-8 to ASCII conversion, timestamp parsing and formatting |
| `platformio.ini` | board, libraries and the TFT_eSPI pin configuration for the T-Display S3 |

## Notes

- The project is pinned to the `espressif32@6.9.0` platform (Arduino core 2.0.x). TFT_eSPI's
  8-bit parallel driver does not yet work reliably on Arduino core 3.x with the ESP32-S3.
- On first boot the device syncs from page id 0, so it shows up to the last 20 pages already on
  the server, all marked as new. One button press clears them.
