# Track Fly displays

Firmware for three cheap, easy-to-find boards that show what is playing on your Mac: a colour TFT on an ESP32-C3, the "Cheap Yellow Display", and a Wemos D1 mini with a tiny OLED.

They read the feed of **[Track Fly](https://trackfly.stream)**, a free macOS menu bar app (or Track Fly Server on Windows, Linux and Docker) that turns what is playing in Apple Music, Spotify, Roon and Plex into one JSON feed on your local network, on port 8765. All three share the same look and habits: title, artist and album in Kode Mono, the Track Fly dot row as progress, a clock when nothing plays, Wi-Fi setup from your phone with a QR code, a settings page in the browser, and self-updates from trackfly.stream. No cloud, no account.

**Website and downloads: [trackfly.stream](https://trackfly.stream)**

## Track Fly displays

| Display | Board | Screen | Controls | Album cover | Source | Firmware |
|---|---|---|---|---|---|---|
| Touch bar | Waveshare ESP32-S3-Touch-LCD-3.49 | 640×172 colour, battery | touch | yes | [track-fly-waveshare](https://github.com/cryptooth/track-fly-waveshare) | [/firmware](https://trackfly.stream/firmware/) |
| OLED | ESP32-C3 SuperMini | 3.12" 256×64 SSD1322, 16 greys | 4 keys (optional) | no | [track-fly-oled](https://github.com/cryptooth/track-fly-oled) | [/firmware/oled](https://trackfly.stream/firmware/oled/) |
| TFT | ESP32-C3 SuperMini | 2.4" or 2.8" 240×320 ILI9341 / ST7789 | resistive touch, 2 buttons | yes | [`tft/`](tft) | [/firmware/tft](https://trackfly.stream/firmware/tft/) |
| CYD | ESP32-2432S028 ("Cheap Yellow Display") | 2.8" 240×320, on the board | resistive touch, BOOT button | yes | [`cyd/`](cyd) | [/firmware/cyd](https://trackfly.stream/firmware/cyd/) |
| Track Fly mini | Wemos D1 mini (ESP8266) | 0.96" 128×64 SSD1306 (or 1.3" SH1106) | 4 keys (optional) | no | [`mini/`](mini) | [/firmware/ssd1306](https://trackfly.stream/firmware/ssd1306/) |

The last three are in this repository. The CYD needs no wiring at all; the mini needs four wires.

| TFT and CYD: playing | Controls (one tap) | Nothing playing |
|---|---|---|
| ![Album cover, title, artist, album and the dot row](media/colour-playing.png) | ![Previous, play/pause, next and the volume dots](media/colour-controls.png) | ![Clock and date](media/colour-clock.png) |

| Track Fly mini: playing | Nothing playing | First setup |
|---|---|---|
| ![Title, artist and the dot row on a 128×64 OLED](media/mini-playing.png) | ![Clock](media/mini-clock.png) | ![Setup network and a QR code](media/mini-setup.png) |

The pictures are rendered by each firmware's own drawing code (`tools/preview.sh`).

## Install (all three)

The easiest way is the firmware page of the board (links in the table): plug the board in over USB and press **Install from the browser** (Chrome or Edge on a computer). It writes the full image; nothing else to install.

Or by hand: write `<name>-<version>-full-usb.bin` at offset `0x0` with esptool. Later versions install themselves while nothing plays (it checks a minute after connecting, then daily; SHA-256 checked; can be turned off), or upload `<name>-<version>.bin` on the device's web page (Firmware). Each firmware only accepts images for its own chip.

### First setup

1. Power on. The screen shows the network `TRACK-FLY-XXXX` (password `trackfly`; XXXX is the end of the MAC address) and a QR code for joining it.
2. Join it from your phone. The setup page opens (otherwise go to `192.168.4.1`).
3. Pick your home network, type its password, check the Track Fly address, Save.
4. Afterwards the settings page is at `http://track-fly-xxxx.local`: what to follow (a Roon zone, a player, or whatever plays), brightness, night mode, time zone, headlines, upside down, a web password, firmware.

If the Mac's address changes, the display finds Track Fly again on the network (`_trackfly._tcp`).

## TFT: ESP32-C3 SuperMini + 2.4" / 2.8" SPI TFT

Parts: an ESP32-C3 SuperMini and one of the common red 240×320 SPI modules with an XPT2046 touch chip (ILI9341, or ST7789). Used upright. A 2.8" module without the touch chip works as a display only.

TFT and touch share one SPI bus. Pin names as printed on the back of the module:

| Module pin | SuperMini | Note |
|---|---|---|
| VCC / GND | 3V3 / GND | |
| CS | GPIO7 | |
| RESET | GPIO1 | |
| DC | GPIO10 | |
| SDI (MOSI) | GPIO6 | |
| SCK | GPIO4 | |
| LED | GPIO3 | backlight, PWM |
| SDO (MISO) | not connected | some ILI9341s do not release this line and spoil the touch readings |
| T_CLK | GPIO20 | |
| T_CS | GPIO2 | |
| T_DIN | GPIO21 | |
| T_DO | GPIO5 | |
| T_IRQ | GPIO8 | |
| SD_* | not connected | |

Buttons (optional, to GND): **GPIO9**, the SuperMini's BOOT button: short play/pause, long (0.7 s) next, held 5 s Wi-Fi setup. **GPIO0**: short next, long previous. Do not hold BOOT while switching on (that starts the USB bootloader).

Also set up over Bluetooth from Track Fly on a Mac.

## CYD: ESP32-2432S028

The "Cheap Yellow Display": a classic ESP32 with a 2.8" 240×320 TFT and resistive touch on one board. Nothing to wire; power and flash it over its USB port (CH340 serial chip). Same screens, touch and web page as the TFT version.

| Part | GPIO |
|---|---|
| BOOT button | 0: short play/pause, long (0.7 s) next, held 5 s Wi-Fi setup |
| Optional second button | 27 on CN1, to GND: short next, long previous |

Panel: the usual CYD with one micro-USB has an ILI9341; the newer USB-C "CYD2" has an ST7789 and usually wants *Invert colours* on (Settings › Device › Panel). No Bluetooth setup on this board: the ESP32's Bluetooth stack does not fit next to two update slots.

### Touch (TFT and CYD)

- **Tap:** the control panel opens over the lower part: what to follow, previous / play-pause / next, and the volume as a row of dots (tap or drag). It closes 6 s after the last touch.
- **Hold 1.5 s:** device info (Wi-Fi, address, Track Fly address, what it follows).
- The first start asks for three taps to calibrate the touch; run it again from the web page (Device › Calibrate touch) or with the serial command `cal`.
- Screen white or looks like a negative? Try the panel type, *Invert colours* and *Swap red and blue* on the web page, or over USB serial (115200): `panel 0|1`, `inv 0|1`, `bgr 0|1`.

The album cover is the JPEG Track Fly serves, decoded by the chip's ROM decoder at 160×160. Progressive JPEGs are not supported (a placeholder stays).

## Track Fly mini: Wemos D1 mini + 0.96" SSD1306

Parts: a Wemos D1 mini (ESP8266; clones are fine) and a 0.96" 128×64 SSD1306 I2C OLED. 1.3" SH1106 modules work too (pick **Display controller** on the web page). The same look as the 256×64 OLED, drawn in one colour.

| | D1 mini pin | GPIO |
|---|---|---|
| OLED SDA | D2 | 4 |
| OLED SCL | D1 | 5 |
| OLED VCC / GND | 3V3 / G | |
| Key 1 (to GND, optional) | D5 | 14 |
| Key 2 | D6 | 12 |
| Key 3 | D7 | 13 |
| Key 4 | D3 | 0 (do not hold it while powering up) |

The OLED address (0x3C or 0x3D) is found by itself.

| Key | Short press | Long press (0.6 s) |
|---|---|---|
| 1 | previous track | volume down (repeats while held) |
| 2 | play / pause | follow the next Roon zone |
| 3 | next track | volume up (repeats while held) |
| 4 | track details for 7 s | brightness step; after Max the screen turns off |

Hold **1 + 4** for 3 s for Wi-Fi setup, **2 + 3** for 1 s to show the clock instead of the track, **3 + 4** for 1 s for the sleep timer (15 / 30 / 60 min / off). A single key on D6 already gives play/pause.

Limits: no album cover and no Bluetooth setup (the ESP8266 has neither the RAM nor the radio).

## Build

Each board is an Arduino sketch with its own scripts. With [arduino-cli](https://arduino.github.io/arduino-cli/):

```bash
cd tft    # or cyd, or mini
./build_firmware.sh          # firmware/<name>-<ver>.bin (web update) and -full-usb.bin
./build_firmware.sh upload   # also flashes over USB (PORT=/dev/cu.XXXX to pick one)
tools/preview.sh             # renders every screen to tools/preview/ on your computer
python3 fonts/gen_fonts.py   # regenerates fonts.h from the TTFs (needs npx lv_font_conv)
```

| Folder | Core | Board |
|---|---|---|
| `tft/` | ESP32 core 3.x | `esp32:esp32:esp32c3`, partition `min_spiffs` |
| `cyd/` | ESP32 core 3.x | `esp32:esp32:esp32`, partition `min_spiffs` |
| `mini/` | ESP8266 core 3.1.x | `esp8266:esp8266:d1_mini`, 160 MHz, 4 MB with 1 MB file system, `mmu=4816H` |

No libraries to install: ArduinoJson and the QR code generator are included. The scripts are written for macOS; on Linux, change the port names.

## How it talks to Track Fly

The display polls `http://<mac>:8765/now` and gets JSON like this:

```json
{ "state": "playing", "source": "roon", "zone": "Living Room",
  "title": "Wish You Were Here", "artist": "Pink Floyd", "album": "Wish You Were Here",
  "position": 61.2, "duration": 334.7, "track_number": 4, "track_count": 5 }
```

The full field list is on [trackfly.stream](https://trackfly.stream/#fields).

## Credits

- [ArduinoJson](https://arduinojson.org) (MIT, included as a single header).
- QR codes: [QRCode](https://github.com/ricmoo/QRCode) by Richard Moore (MIT, included as `tf_qrcode.*`).
- Fonts: [Kode Mono](https://github.com/isaozler/kode-mono) (SIL Open Font License), converted with lv_font_conv.

## License

MIT, see [LICENSE](LICENSE). ArduinoJson and QRCode keep their own MIT licenses, and the Kode Mono fonts are under the SIL Open Font License.

Not affiliated with Apple, Spotify, Roon Labs or Plex.
