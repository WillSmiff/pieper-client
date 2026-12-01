# Pager client (LilyGo T-Display S3)

Firmware for pager devices that work with a central server (`pieper_server`). Each device
stays connected to the server over a WebSocket. When a page arrives it shows the message, flashes
the screen, plays a chime and vibrates (with an external buzzer and motor), and sends an
acknowledgement back to the server. It runs on the T-Display S3 with or without touchscreen.

## Features

- Built for **iotroam**: every pager gets its own device password, so no personal login is
  stored on the device. A second network (home, phone hotspot) can be added as a fallback.
- **Setup mode** on the device itself: WiFi, server and token are entered from a phone, so every
  pager runs the same firmware build. The MAC address needed for iotroam registration is shown on
  screen.
- Clear on-screen message when the WiFi password is rejected (which on iotroam usually means the
  device registration expired).
- `ws://` or `wss://` connection to `/ws/device`, authenticated with a per-device bearer token.
- After every (re)connect it asks the server for missed pages (`sync`), so pages sent while the
  device was offline still arrive.
- Keeps the last 10 pages in flash, so they survive a reboot. You can browse them with the buttons.
- **Drawings** from the web UI are shown full screen at native resolution (320×170, black on
  white). While a drawing is new, the sender and time appear as a small label in whichever corner
  of the drawing has the least ink, and the caption goes in the emptiest remaining corner, so nearly
  all of the drawing stays visible. A flashing red frame signals that it's new. Acknowledging it
  removes the labels and leaves the drawing completely unobstructed. Tap, or hold **KEY**, to see
  the full details (status bar, sender, time, position, caption) for 5 s.
- **Text size adapts to the page length:** the largest size that fits without splitting words is
  used: 44 px bold (2 lines, about 20 characters), 33 px bold (3 lines), 23 px (4), 18 px (5),
  then 14 px (6 lines). Short pages of one or two lines are centred; longer ones are
  left-aligned. All sizes are **anti-aliased** (DejaVu Sans), so they stay smooth instead of
  jagged. The steps are in `BODY_FONTS` in `src/ui.cpp`.
- **Accented characters** are shown as they are: all of Latin-1 (é, ë, ü, ñ, ç, ß, ø, …) plus
  € ‘ ’ “ ” – — … • Œ œ Š š Ž ž Ÿ. Anything else is transliterated (ĳ becomes ij, → becomes ->)
  or shown as `?`; emoji are not supported. Sender names and the header stay ASCII.
- Status bar with the clock (NTP, local time zone), connection state, WiFi signal and battery.
- The backlight turns off after 30 s of inactivity and comes back on for a new page or a button
  press.
- **New-page alert:** a three-note chime on a passive buzzer and a long-short-long vibration. Each
  can be switched on or off on the device (info screen) or in setup mode. A burst of pages, such as
  after a reconnect, alerts only once.
- **Touchscreen** (T-Display S3 Touch) is detected automatically. Everything the buttons do can
  also be done by touch.

## Controls

| Action | Buttons | Touch |
|---|---|---|
| mark new pages as read, stop the alert | any button | tap |
| wake the screen | any button | tap |
| older page | **KEY** (GPIO14) | swipe left |
| newer page | **BOOT** (GPIO0) | swipe right |
| info screen on/off | hold **BOOT** | hold the screen (closes with any tap) |
| full details of a drawing (status bar, sender, time, caption) | hold **KEY** | tap (tap again to hide) |
| *info screen:* sound on/off | **KEY** | tap **Sound** |
| *info screen:* vibration on/off | **BOOT** | tap **Vibrate** |
| *info screen:* clear stored pages | hold **KEY** + **BOOT** together | tap **Clear** |
| *clear confirmation:* clear | hold **KEY** | tap **Clear** |
| *clear confirmation:* cancel | any other button | tap **Cancel** or anywhere else |
| *info screen:* setup mode | hold **KEY** | tap **Setup** |
| setup mode at power-up | hold **KEY** while powering on or resetting | |
| leave setup mode without saving | **BOOT** | hold the screen |

The info screen shows the device name, server, WiFi/IP, MAC, battery and firmware, with four
on-screen buttons along the bottom (Sound, Vibrate, Clear, Setup). Each is labelled with its
physical-button shortcut. Turning sound or vibration on plays a short sample.

**Clear** deletes all pages and drawings stored on the pager, after a confirmation. WiFi, server
and alert settings are kept, and the server's history is not touched. The pager still remembers
the last page id it received, so cleared pages don't come back when it reconnects. Only new pages
appear.

## Build and flash

Install [PlatformIO](https://platformio.org/) (the VS Code extension or `pip install platformio`).

1. Optionally, copy `include/defaults.example.h` to `include/defaults.h` (gitignored) to pre-fill
   the server address for every pager you flash. Leave device tokens and WiFi passwords out:
   those are per device.
2. Plug in the board over USB-C and run:
   ```bash
   pio run -t upload
   pio device monitor
   ```
   If the upload fails, hold **BOOT**, tap **RST**, release **BOOT**, and try again.

All pagers can be flashed with the same build. Everything device-specific is entered in setup mode.

## Setting up a pager

A pager that isn't configured yet starts in **setup mode** on its own. It shows:

- a QR code and the name and password of its setup network (`Pager-XXXX`)
- its **MAC address**

**Admin (once per pager):**
1. Register the device on the server. The token is printed only once:
   ```bash
   python manage.py add-device pager-01
   ```
2. Join the setup network by scanning the QR code with a phone. The setup page usually opens by
   itself; otherwise go to `http://192.168.4.1`.
3. Enter the server address (for example `wss://pager.example.com/ws/device`) and the device
   token.

**User (their own iotroam password):**
1. Register the MAC address shown on the pager in the iotroam portal, with your own institutional
   account. You get a WiFi password for this device.
2. On the same setup page, enter `iotroam` as the network (pre-filled) and that password, and
   optionally a second network.
3. Tap **Save and restart**. The pager connects and shows *online* in the status bar.

The setup page never shows saved passwords or the token. Leave a password field empty to keep
the saved value. **Erase everything** on the setup page performs a factory reset. Setup mode ends
by itself after 10 minutes.

If the status bar shows **WiFi password rejected**, the iotroam registration has probably expired.
Renew it in the iotroam portal, or enter a new password in setup mode.

Before rolling out, test one pager in the building: check that iotroam allows outgoing
connections to your server on port 443.

### Testing against a local server

Start the server with `--host 0.0.0.0` and enter `ws://<your PC's LAN IP>:8000/ws/device` as the
server address in setup mode. The pager and PC must be on the same network, and the Windows
firewall must allow inbound connections to port 8000.

### TLS

For a `wss://` server without `SERVER_CA_CERT`, the connection is encrypted but the server's
identity is **not** checked. For a server behind Caddy or Let's Encrypt, paste the *ISRG Root X1*
certificate (PEM) into `SERVER_CA_CERT` in `include/defaults.h` so the device verifies the server.

## Configuration

`include/config.h` holds the non-secret settings: screen timeout, alert duration, brightness,
history size, time zone (default Europe/Amsterdam) and the optional alert output pin.

### Wiring the buzzer and vibration motor

| Part | Pin | Notes |
|---|---|---|
| Passive buzzer (2 kHz) | **GPIO 10** (`PIN_BUZZER`) | driven with PWM tones |
| Vibration motor module | **GPIO 11** (`PIN_VIBRATION`) to the module's IN | HIGH = vibrate |

Don't use GPIO 16, 17, 18 or 21: the touch version uses them for the touch controller. If a part
isn't fitted, set its pin to `-1`. Its toggle then shows "no buzzer" or "no motor". Leaving the
pins set without hardware attached does no harm.

- **Buzzer:** a piezo buzzer can be connected directly between GPIO 10 and GND, but it will be
  quiet at 3.3 V. For more volume, drive it through an NPN transistor (e.g. BC547 or 2N2222, 1 kΩ
  base resistor) from the battery voltage, with a ~1 kΩ resistor across the buzzer. If yours turns
  out to be an *electromagnetic* buzzer (coil inside), the transistor is required, plus a flyback
  diode across the buzzer. The chime's notes (1.6, 2.1 and 2.6 kHz) sit around the 2 kHz resonance
  for maximum loudness. Change them in `src/alert.cpp`.
- **Vibration motor module:** connect IN to GPIO 11, GND to GND, and VCC to the **battery voltage**
  (3.7–4.2 V). Don't use the 3V3 pin: it's below the module's 3.7 V minimum, and motor current on
  the 3.3 V regulator can reset the ESP32. On most board revisions the 5V pin is only live while USB
  is connected, so check it with a multimeter before relying on it. Expect weaker vibration as the
  battery runs down.

### Touch calibration

The touch controller reports portrait coordinates, which are turned into landscape screen
coordinates by `TOUCH_SWAP_XY`, `TOUCH_MIRROR_X` and `TOUCH_MIRROR_Y` in `include/config.h`. If
swipes go the wrong way, or taps on the info-screen buttons hit the wrong one, add
`-DTOUCH_DEBUG` to `build_flags`. Then watch the serial monitor while touching the corners and
flip the mirror settings until the reported screen coordinates match: (0,0) top-left,
(319,169) bottom-right.

## Code layout

| File | Purpose |
|---|---|
| `src/main.cpp` | setup/loop, button and touch input, alert and screen-timeout logic |
| `src/alert.cpp` | non-blocking chime (buzzer PWM) and vibration patterns |
| `src/touch.cpp` | CST816 touch driver: detection, coordinate mapping, tap/hold/swipe recognition |
| `src/conn.cpp` | WiFi and WebSocket connection, protocol handling (sync, page, ack) |
| `src/settings.cpp` | per-device settings (WiFi, server, token) in NVS, with build-time defaults |
| `src/setupmode.cpp` | setup access point, captive portal and configuration web page |
| `src/store.cpp` | page history and last-seen id in NVS; drawings as files in LittleFS |
| `src/ui.cpp` | rendering with TFT_eSPI into a full-screen sprite |
| `src/badges.h` | placement of the corner labels on drawings (least-ink corner), plain C++ |
| `src/fonts/` | generated anti-aliased fonts (DejaVu Sans, see `LICENSE_DEJAVU.txt`) |
| `src/text.cpp` | UTF-8 clean-up (keeps the characters the fonts have), timestamps |
| `tools/make_vlw.py` | generates those fonts from a `.ttf` file |
| `platformio.ini` | board, libraries and the TFT_eSPI pin configuration for the T-Display S3 |

### Regenerating the fonts

The message fonts are anti-aliased TFT_eSPI fonts, generated from TrueType fonts with Pillow
(`pip install pillow`; Anaconda's Pillow lacks FreeType, so use a plain venv):

```bash
python tools/make_vlw.py path/to/DejaVuSans-Bold.ttf 44 dejavu_bold_44 --preview p44.png
python tools/make_vlw.py path/to/DejaVuSans-Bold.ttf 33 dejavu_bold_33
python tools/make_vlw.py path/to/DejaVuSans.ttf 23 dejavu_23
python tools/make_vlw.py path/to/DejaVuSans.ttf 18 dejavu_18
python tools/make_vlw.py path/to/DejaVuSans.ttf 14 dejavu_14
```

`DejaVuSans.ttf` and `DejaVuSans-Bold.ttf` ship with matplotlib (`mpl-data/fonts/ttf/`) and are
freely licensed. The default character set (`--chars latin`) is ASCII, Latin-1 and the extras
listed above. It must match `isSupported()` in `src/text.cpp`: characters missing from the font
would otherwise show as blanks. `--preview` renders an accented sample line by decoding the
output the way TFT_eSPI does, so you can check the result without flashing.

A different size or font needs a matching entry in `BODY_FONTS`: the script prints the ascent
and descent, which go in as `ascent` and (summed, plus a little) the line height. The ascent is
measured over ASCII only; accents on capitals stick out a few pixels above it, which is why text
is drawn on the baseline.

## Notes

- The project is pinned to the `espressif32@6.9.0` platform (Arduino core 2.0.x). TFT_eSPI's
  8-bit parallel driver does not yet work reliably on Arduino core 3.x with the ESP32-S3.
- WiFi passwords and the device token are stored unencrypted in the pager's flash. Someone with
  physical access and a USB cable could read them out. If a pager is lost, delete it in the iotroam
  portal and run `manage.py rotate-device` or `del-device` on the server.
- On first boot the device syncs from page id 0, so it shows up to the last 20 pages already on
  the server, all marked as new. One button press clears them.
