// Shared types and function prototypes for the Track Fly SSD1306 firmware (ESP8266).
#pragma once
#include <Arduino.h>

// ---------- Settings (LittleFS /tfo.json, see prefs.h) ----------
struct Settings {
  String feed    = "http://192.168.86.251:8765";  // Track Fly address (host:port)
  String primary  = "";              // name of the primary Track Fly (_trackfly._tcp); empty = learn it
  String zone    = "";              // ?zone= (Roon zone), empty = none
  String source  = "";              // &source= filter, empty = auto
  String name    = "";              // mDNS name -> http://<name>.local (default track-fly-<mac4>)
  String webPass = "";              // web UI password (user "admin"), empty = no password
  int32_t tz     = 10800;           // UTC offset in seconds (Turkey = +3)
  String  tzp    = "";              // POSIX TZ of a region (daylight saving); empty = fixed offset tz
  uint8_t bright = 2;               // brightness step 0..3
  bool flip      = false;           // mounted upside down
  bool night     = false;           // night mode on
  uint16_t nightFrom = 23 * 60;     // minutes after midnight
  uint16_t nightTo   = 7 * 60;
  uint8_t nightMode  = 0;           // 0 dim to the lowest step, 1 screen off
  uint8_t speed  = 1;               // text scroll: 0 slow, 1 normal, 2 fast, 3 off (glide once, then …)
  uint16_t show  = 0xFFFF;          // SHOW_* bits: what the screen shows
  bool newsOn    = false;           // headlines along the bottom of the clock screen
  String newsUrl = "";              // RSS / Atom feed, read by Track Fly (/news)
  uint8_t newsN  = 10;              // how many headlines
  bool autoUpdate = true;           // install new firmware from trackfly.stream by itself
  uint8_t panel  = 0;               // controller: 0 SSD1306 (0.96"), 1 SH1106 (most 1.3" modules)
  bool saver = false;               // no battery on this board (kept for ui.ino)
  bool miniClock = false;           // after 2 h with nothing playing: a small drifting clock (burn-in)
};

#define SHOW_ALBUM   0x01   // album after the artist
#define SHOW_SOURCE  0x02   // source name in the top line
#define SHOW_DOTS    0x04   // dot progress row
#define SHOW_TIME    0x08   // elapsed / total time
#define SHOW_BATTERY 0x10   // battery level (unused on this board: no battery input)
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
  uint32_t rxMillis = 0;
  bool reachable = false;  // last fetch got an answer from Track Fly
};

// ---------- oled.ino (SSD1306 / SH1106 128x64 over I2C: SDA D2 = GPIO4, SCL D1 = GPIO5) ----------
bool oledBegin();                // false: no display answered on 0x3C / 0x3D
void oledPush();                 // gfx::fb -> panel
void oledBrightness(uint8_t step);   // 0..3, 255 = lowest night level
void oledPower(bool on);
void oledFlip(bool flip);

// ---------- net.ino ----------
void netBegin();
void netLoop();
bool wifiReady();
String feedBase();
void netSaveWifi(const String &ssid, const String &pass);
bool netInSetup();
void netStartSetup();            // open the setup portal now (key combo)
void mem(const char *where);       // serial log: free heap, largest block, fragmentation

// ---------- feed.ino ----------
void feedBegin();
void feedLoop();                 // the ESP8266 has no tasks: reads the feed from loop() when due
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

// ---------- keys.ino (up to 4 keys to GND: D5, D6, D7, D3) ----------
void keysBegin();
void keysLoop();
// No battery input on this board: the shared screen code asks anyway.
inline int batPct() { return -1; }
inline float batV() { return 0; }
inline bool batCharging() { return false; }
inline bool batOnBattery() { return false; }

// ---------- update.ino ----------
void updateBegin();
void updateLoop(bool idle);      // idle = nothing playing, a good moment to install (also runs the check)
void updateCheckNow();
String updateStatus();           // for the web page
String updateLatest();           // newest version on the website, "" if unknown
bool updateInstallNow();         // install the newest version now (web button)
bool updateBusy();

// ---------- ui.ino ----------
void uiBootLogo();               // the dot mark lifts once at power on
void uiLoop();
void uiMessage(const char *title, const char *line1 = nullptr, const char *line2 = nullptr,
               const char *qr = nullptr);   // shown until uiShowMain()
void uiShowMain();
void uiProgress(const String &head, int pct);   // firmware update: big % and a bar, drawn at once
void uiToast(const String &s, uint32_t ms = 2200);
// Full screen for a moment: icon (screens::Icon), small heading, big line, bar 0..100 or -1.
void uiCard(uint8_t icon, const String &head, const String &big, int bar = -1, uint32_t ms = 1300);
bool uiPlaying();                // the followed player is playing now
void uiSleepTimer();             // keys 3 + 4: 15, 30, 60 min, off
void uiApplySettings();
void uiDrawNow();                // draw + push right away (before a long blocking step)
bool uiKeyWake();                // a key was pressed: true if it only woke the screen
void uiInfo();                   // track details for a few seconds
void uiToggleClock();            // clock instead of the track, until pressed again
void uiVolume(int v);            // show the volume on the dot row for a moment
void uiScreenOff();              // dark until a key is pressed
int  uiVolumeNow();              // last volume Track Fly reported, -1 unknown

// ---------- settings (trackfly_ssd1306.ino) ----------
void settingsLoad();
void settingsSave();
String macSuffix();
