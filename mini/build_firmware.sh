#!/bin/bash
# Builds the firmware.
#   firmware/trackfly_ssd1306-<ver>.bin           -> web update (device page > Firmware)
#   firmware/trackfly_ssd1306-<ver>-full-usb.bin  -> first flash over USB at 0x0
# (On the ESP8266 both are the same image: Arduino's .bin carries its own boot loader.)
#
#   ./build_firmware.sh            build only
#   ./build_firmware.sh upload     build and flash over USB (auto-detects the port)
#   PORT=/dev/cu.usbserial-XXXX ./build_firmware.sh upload
#
# Needs the esp8266 core 3.1.x:  arduino-cli core install esp8266:esp8266
#   (board manager URL https://arduino.esp8266.com/stable/package_esp8266com_index.json)
set -e
cd "$(dirname "$0")"
# 160 MHz (faster HTTPS for self-updates), 4 MB flash with 1 MB for the settings file system,
# 16 KB cache + 48 KB IRAM with the spare IRAM as a 2nd heap: BearSSL's 16 KB buffer goes there (update.ino).
FQBN="esp8266:esp8266:d1_mini:xtal=160,eesz=4M1M,mmu=4816H,baud=921600"
VER=$(grep -m1 '#define FW_VERSION' trackfly_ssd1306.ino | sed -E 's/.*"(.*)".*/\1/')
OUT=build
arduino-cli compile --fqbn "$FQBN" --output-dir "$OUT" --warnings default $EXTRA_ARGS .
mkdir -p firmware
cp "$OUT/trackfly_ssd1306.ino.bin" "firmware/trackfly_ssd1306-$VER.bin"
cp "$OUT/trackfly_ssd1306.ino.bin" "firmware/trackfly_ssd1306-$VER-full-usb.bin"
echo "v$VER"
echo "web update : firmware/trackfly_ssd1306-$VER.bin"
echo "USB (0x0)  : firmware/trackfly_ssd1306-$VER-full-usb.bin"
if [[ "$1" == "upload" ]]; then
  # D1 mini clones: CH340 (usbserial / wchusbserial) or CP2102 (SLAB_USBtoUART)
  PORT=${PORT:-$(ls /dev/cu.usbserial* /dev/cu.wchusbserial* /dev/cu.SLAB_USBtoUART* /dev/ttyUSB* 2>/dev/null | head -1)}
  [[ -z "$PORT" ]] && { echo "No USB device found (/dev/cu.usbserial*)"; exit 1; }
  echo "Flashing $PORT"
  arduino-cli upload --fqbn "$FQBN" --input-dir "$OUT" -p "$PORT" .
fi
