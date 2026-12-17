/*
 * Track Fly CYD — ESP32-2432S028 "Cheap Yellow Display": classic ESP32 + 2.8" 240x320
 * SPI TFT (ILI9341, or ST7789 on some boards) with XPT2046 resistive touch, used upright.
 * Derived from Track Fly TFT (firmware/trackfly_tft).
 * ---------------------------------------------------------------------------
 * Shows the Track Fly now-playing JSON feed (http://<mac>:8765/now) in colour: the album
 * cover, title, artist and album in Kode Mono, the Track Fly dot row as progress, a clock
 * when nothing plays. A tap opens a control panel (previous / play-pause / next, volume,
 * what to follow); everything else is on the device's web page. Wiring: README.md.
 *
 *  - First boot: three dots to tap (touch calibration), then the device opens its own WiFi
 *    "TRACK-FLY-XXXX" (password trackfly) and shows a QR code. Or let Track Fly on a Mac
 *    set it up over Bluetooth (ble.ino, only while the setup portal is open).
 *  - Then open http://track-fly-xxxx.local (or the IP) for settings.
 *  - New firmware: the device checks trackfly.stream/firmware/cyd/latest.json once a day
 *    and installs a newer version while nothing plays (can be turned off).
 *
 * Build: ./build_firmware.sh  (Arduino core esp32 3.x, partition min_spiffs = two
 *        1.9 MB app slots for OTA)
 */

#define FW_VERSION "0.3.0"

#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Update.h>
#include "ArduinoJson-v7.4.3.h"   // vendored: the shared library copy is split by iCloud
#include "app.h"
#include "gfx.h"
#include "screens.h"

Settings cfg;
Preferences prefs;
WebServer server(80);
DNSServer dnsServer;

// Last 4 hex digits of the WiFi MAC, e.g. 10:20:ba:3d:30:68 -> "3068"
String macSuffix() {
  uint8_t m[6];
  // From eFuse: WiFi.macAddress() gives 00:00:.. until the WiFi driver is up.
  esp_read_mac(m, ESP_MAC_WIFI_STA);
  char b[5];
  snprintf(b, sizeof b, "%02x%02x", m[4], m[5]);
  return b;
}

void settingsLoad() {
  prefs.begin("tft", true);
  cfg.feed    = prefs.getString("feed", cfg.feed);
  cfg.primary = prefs.getString("prim", cfg.primary);
  cfg.zone    = prefs.getString("zone", cfg.zone);
  cfg.source  = prefs.getString("source", cfg.source);
  cfg.name    = prefs.getString("name", String("track-fly-") + macSuffix());
  if (cfg.name == "track-fly-0000") cfg.name = String("track-fly-") + macSuffix();   // saved by the MAC bug
  cfg.webPass = prefs.getString("wpass", cfg.webPass);
  cfg.tz      = prefs.getInt("tz", cfg.tz);
  cfg.tzp     = prefs.getString("tzp", cfg.tzp);
  cfg.bright  = prefs.getUChar("bright", cfg.bright);
  cfg.flip    = prefs.getBool("flip", cfg.flip);
  cfg.night     = prefs.getBool("night", cfg.night);
  cfg.nightFrom = prefs.getUShort("nfrom", cfg.nightFrom);
  cfg.nightTo   = prefs.getUShort("nto", cfg.nightTo);
  cfg.nightMode = prefs.getUChar("nmode", cfg.nightMode);
  cfg.speed   = prefs.getUChar("speed", cfg.speed);
  cfg.show    = prefs.getUShort("show", cfg.show);
  cfg.newsOn  = prefs.getBool("newson", cfg.newsOn);
  cfg.newsUrl = prefs.getString("newsurl", cfg.newsUrl);
  cfg.newsN   = constrain(prefs.getUChar("newsn", cfg.newsN), 1, 30);
  cfg.autoUpdate = prefs.getBool("autoupd", cfg.autoUpdate);
  cfg.art     = prefs.getBool("art", cfg.art);
  cfg.theme   = min<uint8_t>(prefs.getUChar("theme", cfg.theme), 3);
  cfg.panel   = min<uint8_t>(prefs.getUChar("panel", cfg.panel), 3);
  cfg.gam     = min<uint8_t>(prefs.getUChar("gam", cfg.gam), 2);
  cfg.inv     = prefs.getBool("inv", cfg.inv);
  cfg.bgr     = prefs.getBool("bgr", cfg.bgr);
  cfg.tCal    = prefs.getBool("tcalL", cfg.tCal);   // landscape (0.2.0+): calibrate again
  cfg.tSwap   = prefs.getBool("tswap", cfg.tSwap);
  cfg.tx0 = prefs.getShort("tx0", cfg.tx0); cfg.tx1 = prefs.getShort("tx1", cfg.tx1);
  cfg.ty0 = prefs.getShort("ty0", cfg.ty0); cfg.ty1 = prefs.getShort("ty1", cfg.ty1);
  prefs.end();
  if (cfg.bright > 3) cfg.bright = 3;
}

void settingsSave() {
  prefs.begin("tft", false);
  prefs.putString("feed", cfg.feed);
  prefs.putString("prim", cfg.primary);
  prefs.putString("zone", cfg.zone);
  prefs.putString("source", cfg.source);
  prefs.putString("name", cfg.name);
  prefs.putString("wpass", cfg.webPass);
  prefs.putInt("tz", cfg.tz);
  prefs.putString("tzp", cfg.tzp);
  prefs.putUChar("bright", cfg.bright);
  prefs.putBool("flip", cfg.flip);
  prefs.putBool("night", cfg.night);
  prefs.putUShort("nfrom", cfg.nightFrom);
  prefs.putUShort("nto", cfg.nightTo);
  prefs.putUChar("nmode", cfg.nightMode);
  prefs.putUChar("speed", cfg.speed);
  prefs.putUShort("show", cfg.show);
  prefs.putBool("newson", cfg.newsOn);
  prefs.putString("newsurl", cfg.newsUrl);
  prefs.putUChar("newsn", cfg.newsN);
  prefs.putBool("autoupd", cfg.autoUpdate);
  prefs.putBool("art", cfg.art);
  prefs.putUChar("theme", cfg.theme);
  prefs.putUChar("panel", cfg.panel);
  prefs.putUChar("gam", cfg.gam);
  prefs.putBool("inv", cfg.inv);
  prefs.putBool("bgr", cfg.bgr);
  prefs.putBool("tcalL", cfg.tCal);
  prefs.putBool("tswap", cfg.tSwap);
  prefs.putShort("tx0", cfg.tx0); prefs.putShort("tx1", cfg.tx1);
  prefs.putShort("ty0", cfg.ty0); prefs.putShort("ty1", cfg.ty1);
  prefs.end();
}

// Debug over USB serial (115200):
//   wifi <ssid> <password>   save a network like the setup page does
//   panel 0|1|2|3            ILI9341 / ST7789 / the same on 320x240 glass (restarts)
//   gam 0|1|2                colour tuning: sample-code tables / controller defaults / ILI9342C
//   flip 0|1                 upside down
//   inv 0|1, bgr 0|1         colour inversion, red/blue swap (restarts)
//   cal                      touch calibration
//   touch                    print raw touch readings for 5 s
//   update                   check for new firmware now
void serialCommands() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') { line += c; continue; }
    line.trim();
    auto restartWith = [](const char *what) { settingsSave(); Serial.printf("%s saved, restarting\n", what); delay(300); ESP.restart(); };
    if (line.startsWith("wifi ")) {
      String rest = line.substring(5);
      int sp = rest.indexOf(' ');
      netSaveWifi(sp < 0 ? rest : rest.substring(0, sp), sp < 0 ? "" : rest.substring(sp + 1));
    } else if (line == "update") {
      updateCheckNow();
    } else if (line.startsWith("panel ")) { cfg.panel = constrain(line.substring(6).toInt(), 0, 3); restartWith("panel");
    } else if (line.startsWith("gam ")) { cfg.gam = constrain(line.substring(4).toInt(), 0, 2); settingsSave(); uiApplySettings(); Serial.println("gam saved");
    } else if (line.startsWith("flip ")) { cfg.flip = line.substring(5).toInt() != 0; settingsSave(); tftOrientation(); Serial.println("flip saved");
    } else if (line.startsWith("inv ")) { cfg.inv = line.substring(4).toInt() != 0; restartWith("inv");
    } else if (line.startsWith("bgr ")) { cfg.bgr = line.substring(4).toInt() != 0; restartWith("bgr");
    } else if (line == "cal") { uiCalibrate(false);
    } else if (line == "touch") {
      uint32_t t0 = millis();
      while (millis() - t0 < 5000) {
        int rx, ry, x, y;
        if (touchRaw(rx, ry)) { touchRead(x, y); Serial.printf("raw %4d %4d -> %3d %3d\n", rx, ry, x, y); }
        delay(100);
      }
    }
    line = "";
  }
}

void setup() {
  Serial.begin(115200);
  // CYD extras: RGB LED off (active low), speaker amp input low.
  pinMode(PIN_LED_R, OUTPUT); digitalWrite(PIN_LED_R, HIGH);
  pinMode(PIN_LED_G, OUTPUT); digitalWrite(PIN_LED_G, HIGH);
  pinMode(PIN_LED_B, OUTPUT); digitalWrite(PIN_LED_B, HIGH);
  pinMode(PIN_SPK, OUTPUT);   digitalWrite(PIN_SPK, LOW);
  Serial.printf("\nTrack Fly CYD v%s, reset reason %d\n", FW_VERSION, (int)esp_reset_reason());
  prefs.begin("wifi", true);
  bleBoot(prefs.getString("ssid", "").length() > 0);
  prefs.end();
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);      // network stack first: the web server needs it
  settingsLoad();
  screens::setPalette(cfg.theme);
  tftBegin();
  uiBootLogo();
  if (!cfg.tCal) uiCalibrate(true);   // first start: three dots to tap
  updateBegin();
  keysBegin();
  feedBegin();               // background task, waits for WiFi
  mem("boot");
  netBegin();                // connects or opens the setup portal
}

void loop() {
  static uint32_t beat = 0;
  if (millis() - beat > 10000) {   // heartbeat on the serial port, for debugging
    beat = millis();
    NowPlaying n; uint32_t rev;
    feedTake(n, rev);
    Serial.printf("[%lus] wifi=%d ip=%s heap=%u feed=%s state=%s title=%s\n",
                  millis() / 1000, WiFi.status(), WiFi.localIP().toString().c_str(),
                  ESP.getFreeHeap(), n.reachable ? "ok" : "-", n.state.c_str(), n.title.c_str());
    Serial.println("touch " + touchDiag());
  }
  serialCommands();
  netLoop();
  keysLoop();
  uiLoop();
  delay(2);
}
