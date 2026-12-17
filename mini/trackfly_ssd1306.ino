/*
 * Track Fly SSD1306 — Wemos D1 mini (ESP8266) + 0.96" 128x64 SSD1306 OLED (I2C)
 * ---------------------------------------------------------------------------
 * Shows the Track Fly now-playing JSON feed (http://<mac>:8765/now): title, artist and
 * album in Kode Mono (Turkish letters included), the Track Fly dot row as progress,
 * a clock when nothing plays. Up to four optional keys (keys.ino) for play/pause,
 * skip, volume, zone and brightness; everything else is on the device's web page.
 *
 *  Wiring:  OLED VCC 3V3, GND, SCL D1 (GPIO5), SDA D2 (GPIO4).
 *           Keys to GND: D5 previous, D6 play/pause, D7 next, D3 info (all optional).
 *
 *  - First boot: the device opens its own WiFi "TRACK-FLY-XXXX" (password trackfly)
 *    and shows a QR code. Join it, pick the home network, done.
 *  - Then open http://track-fly-xxxx.local (or the IP) for settings.
 *  - New firmware: the device checks trackfly.stream/firmware/ssd1306/latest.json once
 *    a day and installs a newer version while nothing plays (can be turned off). A .bin
 *    can also be uploaded on the web page.
 *
 * The ESP8266 is a single core with ~40 KB of free RAM: no Bluetooth, no album art,
 * no background tasks (the feed is read from loop(), a LAN request takes a few ms).
 *
 * Build: ./build_firmware.sh  (Arduino core esp8266 3.1.x, board d1_mini, 4 MB flash
 *        with a 1 MB file system for the settings)
 */

#define FW_VERSION "0.2.0"
#define DEVICE_KIND "ssd1306-128x64"

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>
#include <ESP8266mDNS.h>
#include <ESP8266HTTPClient.h>
#include <Updater.h>
#include "ArduinoJson-v7.4.3.h"   // vendored, like the other Track Fly firmwares
#include "prefs.h"
#include "app.h"
#include "gfx.h"
#include "screens.h"

Settings cfg;
Preferences prefs;
ESP8266WebServer server(80);
DNSServer dnsServer;

// Last 4 hex digits of the WiFi MAC, e.g. 10:20:ba:3d:30:68 -> "3068"
String macSuffix() {
  uint8_t m[6];
  WiFi.macAddress(m);
  char b[5];
  snprintf(b, sizeof b, "%02x%02x", m[4], m[5]);
  return b;
}

void mem(const char *where) {
  Serial.printf("mem %s: free %u, largest %u, frag %u%%\n", where, ESP.getFreeHeap(),
                ESP.getMaxFreeBlockSize(), ESP.getHeapFragmentation());
}

void settingsLoad() {
  prefs.begin("tfo", true);
  cfg.feed    = prefs.getString("feed", cfg.feed);
  cfg.primary = prefs.getString("prim", cfg.primary);
  cfg.zone    = prefs.getString("zone", cfg.zone);
  cfg.source  = prefs.getString("source", cfg.source);
  cfg.name    = prefs.getString("name", String("track-fly-") + macSuffix());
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
  cfg.miniClock = prefs.getBool("mini", cfg.miniClock);
  cfg.newsUrl = prefs.getString("newsurl", cfg.newsUrl);
  cfg.newsN   = constrain(prefs.getUChar("newsn", cfg.newsN), 1, 30);
  cfg.autoUpdate = prefs.getBool("autoupd", cfg.autoUpdate);
  cfg.panel   = min<uint8_t>(prefs.getUChar("panel", cfg.panel), 1);
  prefs.end();
  if (cfg.bright > 3) cfg.bright = 3;
}

void settingsSave() {
  prefs.begin("tfo", false);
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
  prefs.putBool("mini", cfg.miniClock);
  prefs.putString("newsurl", cfg.newsUrl);
  prefs.putUChar("newsn", cfg.newsN);
  prefs.putBool("autoupd", cfg.autoUpdate);
  prefs.putUChar("panel", cfg.panel);
  prefs.end();
}

// Debug over USB serial (115200):  "wifi <ssid> <password>"  saves a network like the setup page,
//                                  "panel 0|1"  SSD1306 / SH1106,  "update"  checks the website now
void serialCommands() {
  static String line;
  while (Serial.available()) {
    char c = Serial.read();
    if (c != '\n' && c != '\r') { if (line.length() < 160) line += c; continue; }
    if (line.startsWith("wifi ")) {
      String rest = line.substring(5);
      int sp = rest.indexOf(' ');
      netSaveWifi(sp < 0 ? rest : rest.substring(0, sp), sp < 0 ? "" : rest.substring(sp + 1));
    } else if (line == "update") {
      updateCheckNow();
    } else if (line == "mem") {
      mem("now");
    } else if (line.startsWith("panel ")) {
      cfg.panel = constrain(line.substring(6).toInt(), 0, 1);
      settingsSave();
      Serial.printf("panel %d saved, restarting\n", cfg.panel);
      delay(300);
      ESP.restart();
    }
    line = "";
  }
}

void setup() {
  Serial.begin(115200);
  Serial.printf("\nTrack Fly SSD1306 v%s, reset: %s\n", FW_VERSION, ESP.getResetReason().c_str());
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  settingsLoad();
  if (!oledBegin()) Serial.println("No display found on I2C 0x3C / 0x3D (SDA D2, SCL D1)");
  oledFlip(cfg.flip);
  oledBrightness(cfg.bright);
  uiBootLogo();
  updateBegin();
  keysBegin();
  feedBegin();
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
  }
  serialCommands();
  netLoop();
  keysLoop();
  feedLoop();
  uiLoop();
  delay(1);
}
