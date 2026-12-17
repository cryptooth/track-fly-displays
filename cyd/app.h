// Shared types, pins and function prototypes for the Track Fly CYD firmware
// (ESP32-2432S028, the "Cheap Yellow Display").
#pragma once
#include <Arduino.h>
#include <esp32/rom/tjpgd.h>     // JPEG decoder in ROM (art.ino)

// ---------- Pins (ESP32-2432S028 / CYD, classic ESP32-WROOM-32, no PSRAM) ----------
// Everything is wired on the board. The TFT sits on HSPI (its MISO, GPIO12, is not used:
// GPIO12 is a strapping pin). Its reset is tied to EN, so there is no reset pin.
#define PIN_SCK    14   // TFT SCK (HSPI)
#define PIN_MOSI   13   // TFT SDI (HSPI)
#define PIN_TFT_CS 15
#define PIN_DC     2
#define PIN_RST    -1   // tied to EN on the board
#define PIN_BL     21   // backlight transistor, PWM
// XPT2046 touch on its own pins, bit-banged. GPIO36/39 are input-only (no internal pull-ups).
#define PIN_T_CLK  25
#define PIN_T_DIN  32
#define PIN_T_DO   39
#define PIN_T_CS   33
#define PIN_T_IRQ  36   // low while touched
// The box's four keys, each to GND (internal pull-ups, except GPIO35: see README).
#define PIN_K_PLAY 0    // play / pause: the BOOT button, or a key wired across it
#define PIN_K_PREV 22   // CN1 connector
#define PIN_K_NEXT 27   // CN1 connector
#define PIN_K_INFO 35   // P3 connector; input-only, needs a 10k pull-up to 3V3
#define PIN_LED_R  4    // RGB LED, active low: kept off
#define PIN_LED_G  16
#define PIN_LED_B  17
#define PIN_SPK    26   // speaker amplifier input: held low (no hiss)
#define PIN_LDR    34   // light sensor (not used yet)
#define DEVICE_KIND "cyd-240x320"
#ifndef USE_BLE
#define USE_BLE 0   // Bluetooth setup: Bluedroid does not fit next to two OTA slots
#endif

// ---------- Settings (stored in NVS namespace "tft") ----------
struct Settings {
  String feed    = "http://192.168.86.251:8765";  // Track Fly address (host:port)
  String primary  = "";              // name of the primary Track Fly (_trackfly._tcp); empty = learn it
  String zone    = "";              // ?zone= (Roon zone), empty = none
  String source  = "";              // &source= filter, empty = auto
  String name    = "";              // mDNS name -> http://<name>.local (default track-fly-<mac4>)
  String webPass = "";              // web UI password (user "admin"), empty = no password
  int32_t tz     = 10800;           // UTC offset in seconds (Turkey = +3)
  String  tzp    = "";              // POSIX TZ of a region (daylight saving); empty = fixed offset tz
  uint8_t bright = 2;               // backlight step 0..3
  bool flip      = false;           // mounted upside down
  bool night     = false;           // night mode on
  uint16_t nightFrom = 23 * 60;     // minutes after midnight
  uint16_t nightTo   = 7 * 60;
  uint8_t nightMode  = 0;           // 0 dim right down, 1 screen off
  uint8_t speed  = 1;               // text scroll: 0 slow, 1 normal, 2 fast, 3 off
  uint16_t show  = 0xFFFF;          // SHOW_* bits: what the screen shows
  bool newsOn    = false;           // headlines along the bottom of the clock screen
  String newsUrl = "";              // RSS / Atom feed, read by Track Fly (/news)
  uint8_t newsN  = 10;              // how many headlines
  bool autoUpdate = true;           // install new firmware from trackfly.stream by itself
  bool art       = true;            // album cover
  uint8_t theme  = 0;               // colours: 0 Track Fly, 1 green, 2 amber, 3 white
  uint8_t panel  = 0;               // 0 ILI9341, 1 ST7789, 2 / 3 the same on 320x240 glass
  uint8_t gam    = 0;               // colour tuning: 0 sample-code tables, 1 controller defaults, 2 ILI9342C
  bool inv       = false;           // colour inversion (most ST7789 modules want it on)
  bool bgr       = false;           // swap red and blue
  bool tCal      = false;           // touch calibrated (or skipped) once
  bool tSwap     = false;           // touch: raw X runs along the screen's Y
  int16_t tx0 = 200, tx1 = 3850, ty0 = 240, ty1 = 3860;   // touch: raw at screen x 0 / 240, y 0 / 320
};

#define SHOW_ALBUM   0x01   // album under the artist
#define SHOW_SOURCE  0x02   // source name in the top line
#define SHOW_DOTS    0x04   // dot progress row
#define SHOW_TIME    0x08   // elapsed / total time
#define SHOW_CLOCK   0x20   // clock when idle; off = screen goes dark when nothing plays
#define SHOW_POS     0x40   // place on the album / in the playlist, in the top line
#define SHOW_ZONE    0x80   // Roon zone in the top line

// ---------- One reading of the /now feed ----------
struct NowPlaying {
  String state;          // playing | paused | stopped | not_running | "" (no data)
  String title, artist, album, text, source, zone, error;
  float position = 0;    // seconds, at rxMillis
  float duration = 0;    // seconds, 0 = unknown / stream
  int trackNumber = 0, trackCount = 0;   // place on the album
  String playlist;                       // playlist being played
  int queueIndex = 0, queueCount = 0;    // place in the playlist
  int queueRemaining = -1;               // tracks left in the queue (Roon), -1 unknown
  int volume = -1;                       // 0-100, -1 = no volume control
  String artwork;                        // artwork_url ("" = none / not ready)
  uint32_t rxMillis = 0;
  bool reachable = false;  // last fetch got an answer from Track Fly
};

// ---------- tft.ino ----------
void tftBegin();
void tftOrientation();           // after a flip / panel setting change
void tftInvalidate();            // send every band again on the next frame
void tftPushBand(int y);         // gfx::band -> panel rows y .. y+BAND_H (if changed)
void tftBacklight(uint8_t level);   // 0..255; 0 paints black first
void tftWake();
bool tftLit();

// ---------- touch.ino ----------
bool touchRaw(int &rx, int &ry);
bool touchRead(int &x, int &y);  // screen pixels
bool touchCalibrate(const int rx[3], const int ry[3]);
String touchDiag();              // one raw reading as JSON (web page touch test)

// ---------- art.ino ----------
void artFetch(const String &url);   // feed task: load the cover if it changed
const uint16_t *artLock();          // the 160x160 cover or null; always call artUnlock()
void artUnlock();
void artRelease();                  // give the 50 KB back (before a firmware download)

// ---------- net.ino ----------
void netBegin();
void netLoop();
bool wifiReady();
String feedBase();
void netSaveWifi(const String &ssid, const String &pass);
bool netInSetup();
void netStartSetup();            // open the setup portal now (key combo)
// ---------- ble.ino (Bluetooth setup, only while the setup portal is open) ----------
void mem(const char *where);       // serial log: free heap, largest block, minimum
bool bleActive();
void bleBoot(bool haveWifi);       // start of setup(): frees Bluetooth memory when not needed
uint8_t bleBootSetup();
bool bleNeedRestart(const char *why);
void bleSetupPortal();
void bleConnected();
void bleNoteJoinFail(const String &ssid);
void bleLoop();

// ---------- feed.ino ----------
void feedBegin();
void feedKick();
bool feedTake(NowPlaying &out, uint32_t &rev);
uint32_t feedRevision();
struct Target { String label, source, zone; };
int  feedTargets(Target *out, int max);
// Which Track Fly to read: the primary (cfg.primary at cfg.feed) or, while it is away, a backup.
struct TfFound { String name, base; };          // one Track Fly seen on the LAN
struct Pick { bool has = false, clearBackup = false; String feed, primary, backup, backupName, toast; };   // a search's verdict
String feedSaved();                             // the primary's address, "http://host:port"
String feedBackupName();                        // the Track Fly filling in; "" = on the primary
int  feedFound(TfFound *out, int max);          // what the last search found
void feedSearch();                              // search the LAN now (web page)
bool feedSearching();
void feedApplyDiscovery();                      // loop task: apply what a search decided
void feedChosen(const String &addr, const String &primary, bool hasPrimary);   // loop task
bool newsTake(String &text, uint32_t &rev);   // headlines as one line; rev changes when they do
String newsStatus();                          // for the web page
void newsRefresh();                           // read the feed again now (settings saved)
struct CtrlMsg { char action[12]; int value; };   // one queued /control request
// GET /control for what the display follows: playpause | next | prev | volume (value 0-100)
bool feedControlFailed();        // a key's command did not reach Track Fly (clears it)
void feedControl(const char *action, int value = -1);

// ---------- keys.ino (the box's four keys) ----------
void keysBegin();
void keysLoop();
void uiInfoToggle();             // i key: device info / settings on / off
bool uiSettingsKey(int dir);     // next / previous while the settings are open: turn the page
void uiVolumeStep(int dir);      // hold next / previous: volume +/- (card)
void uiVolumeDone();             // key let go: send the volume now
void uiNextTarget();             // hold i: follow the next player / zone

// ---------- update.ino ----------
void updateBegin();
void updateLoop(bool idle);      // idle = nothing playing, a good moment to install
void updateCheckNow();
String updateStatus();           // for the web page
String updateLatest();           // newest version on the website, "" if unknown
bool updateInstallNow();         // install the newest version now (web button)
bool updateBusy();

// ---------- ui.ino ----------
void uiBootLogo();
void uiLoop();
void uiMessage(const char *title, const char *line1 = nullptr, const char *line2 = nullptr,
               const char *qr = nullptr);   // shown until uiShowMain()
void uiShowMain();
void uiProgress(const String &head, int pct);
void uiToast(const String &s, uint32_t ms = 2200);
void uiCard(uint8_t icon, const String &head, const String &big, int bar = -1, uint32_t ms = 1300);
bool uiPlaying();
void uiApplySettings();
void uiDrawNow();
bool uiKeyWake();                // a key was pressed: true if it only woke the screen
void uiCalibrate(bool firstStart);   // touch calibration: three dots
int  uiVolumeNow();

// ---------- settings (trackfly_cyd.ino) ----------
void settingsLoad();
void settingsSave();
String macSuffix();
