// What is on screen: messages (setup, connecting, updating), now playing, the clock.
// Drawing itself is in screens.cpp; this file picks the screen and feeds it.
#include <time.h>

extern Settings cfg;

static bool msgMode = true;
static bool progMode = false;         // firmware update progress on screen
static String progHead;
static int progPct = -1;
static String msgTitle, msgL1, msgL2, msgQr;

static NowPlaying cur;
static uint32_t curRev = 0xFFFFFFFF;
static uint32_t trackSince = 0;
static uint32_t newTrackUntil = 0;   // big title + artist after a track change, until then
static String trackKey;
static bool screenLit = true;
static bool nightDim = false;
static uint32_t idleSince = 0;
// Keys
static uint32_t infoUntil = 0;       // track details on screen until then
static bool clockView = false;       // clock instead of the track (keys 2+3)
static int volShown = -1;            // volume on the dot row ...
static uint32_t volUntil = 0;        // ... until then
static bool manualOff = false;       // screen switched off with key 4
static uint32_t peekUntil = 0;       // a key lit a dark screen until then
static uint32_t lastKeyAt = 0;
static String newsText;              // headlines for the clock screen (Settings: News)
// Full-screen card (key feedback, warnings)
static String cardHead, cardBig;
static uint8_t cardIcon = 0;
static int cardBar = -1, cardBat = -1;
static uint32_t cardUntil = 0;
// Battery
static bool lowWarned = false, wasCharging = false;
// Sleep timer (keys 3 + 4)
static uint32_t sleepAt = 0;          // millis() when it ends, 0 = off
static uint8_t sleepStep = 0;         // 0 off, 1 15 min, 2 30 min, 3 60 min
static uint32_t newsRev = 0xFFFFFFFF;

void uiMessage(const char *title, const char *line1, const char *line2, const char *qr) {
  msgMode = true;
  progMode = false;
  msgTitle = title ? title : "";
  msgL1 = line1 ? line1 : "";
  msgL2 = line2 ? line2 : "";
  msgQr = qr ? qr : "";
}

void uiShowMain() { msgMode = false; progMode = false; }

void uiToast(const String &s, uint32_t ms) { uiCard(screens::IC_NONE, "", s, -1, ms); }

void uiCard(uint8_t icon, const String &head, const String &big, int bar, uint32_t ms) {
  cardIcon = icon; cardHead = head; cardBig = big; cardBar = bar; cardBat = -1;
  cardUntil = millis() + ms;
}

bool uiPlaying() { return cur.reachable && cur.state == "playing"; }

void uiApplySettings() {
  oledFlip(cfg.flip);
  nightDim = false;              // re-evaluated on the next frame
  oledBrightness(cfg.bright);
}

void uiBootLogo() {
  uint32_t t0 = millis();
  while (millis() - t0 < 1500) { screens::logo(millis() - t0, "v" FW_VERSION); oledPush(); delay(16); }
}

static String fmtTime(int s) {
  char b[12];
  if (s >= 3600) snprintf(b, sizeof b, "%d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60);
  else snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
  return b;
}

static String sourceName(const String &s) {
  if (s == "music") return "Apple Music";
  if (s == "spotify") return "Spotify";
  if (s == "roon") return "Roon";
  if (s == "plex") return "Plex";
  return s;
}

// Local time without Arduino's getLocalTime(): with a 0 ms timeout that one returns
// "no time" whenever millis() ticks during the call, which showed --:-- now and then.
static bool localNow(struct tm &t) {
  time_t now = time(nullptr);
  if (now < 1700000000) return false;        // not set by NTP yet
  localtime_r(&now, &t);
  return true;
}

static bool nightNow() {
  if (!cfg.night) return false;
  struct tm t;
  if (!localNow(t)) return false;
  int m = t.tm_hour * 60 + t.tm_min;
  return cfg.nightFrom <= cfg.nightTo ? (m >= cfg.nightFrom && m < cfg.nightTo)
                                      : (m >= cfg.nightFrom || m < cfg.nightTo);
}

static bool playMode() {
  return cur.reachable && (cur.state == "playing" || cur.state == "paused") &&
         (cur.title.length() || cur.text.length());
}

static String metaLeft() {
  // Source, zone and place each on their own switch; what is off takes no room.
  String t;
  auto add = [&t](const String &p) { if (p.length()) t += (t.length() ? " \xC2\xB7 " : "") + p; };
  if (cfg.show & SHOW_SOURCE) add(sourceName(cur.source));
  if (cfg.show & SHOW_ZONE) add(cur.zone);
  if (cfg.show & SHOW_POS) {
    // Playlist place beats album place; Roon only knows what is left in the queue.
    String pos;
    if (cur.playlist.length() && cur.queueIndex > 0)
      pos = String(cur.queueIndex) + (cur.queueCount > 0 ? "/" + String(cur.queueCount) : "");
    else if (cur.trackNumber > 0)
      pos = cur.trackCount > 0 ? String(cur.trackNumber) + "/" + String(cur.trackCount) : "#" + String(cur.trackNumber);
    else if (cur.queueRemaining > 0)
      pos = String(cur.queueRemaining) + " left";
    add(pos);
  }
  if (cur.state == "paused") t += (t.length() ? " \xC2\xB7 " : "") + String("paused");
  t.toUpperCase();
  return t;
}

static String followLabel() {
  if (cfg.zone.length()) return "Roon \xC2\xB7 " + cfg.zone;
  if (cfg.source.length()) return sourceName(cfg.source);
  return "";
}

// Burn-in care while music plays: the picture moves by a pixel when the track changes,
// where nobody notices it (and every 20 minutes during one long track or a stream).
static uint32_t trackShifts = 0;
static void wander(int amp) {
  static const int8_t P[9][2] = {{0,0},{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1},{0,-1},{1,-1}};
  int i = (trackShifts + (millis() - trackSince) / 1200000) % 9;
  screens::setShift(P[i][0] * amp, P[i][1] * (amp > 1 ? amp / 2 : amp));
}

// The clock screen roams further: a new place every minute, up to 8 px sideways and
// 3 px up or down (1 with the news ticker along the bottom), so the big digits never
// sit on the same pixels for long. The order looks random but repeats every 16 minutes.
static void roam(bool news) {
  static const int8_t P[16][2] = {{0,0},{5,-2},{-7,2},{3,3},{-3,-3},{8,1},{-6,-1},{1,2},
                                  {-8,3},{6,-3},{-2,1},{4,-1},{-5,3},{7,2},{-2,-2},{5,0}};
  int i = (millis() / 60000) % 16;
  screens::setShift(P[i][0], news ? (P[i][1] > 0 ? 1 : P[i][1] < 0 ? -1 : 0) : P[i][1]);
}

static void drawFrame() {
  uint32_t now = millis();
  if (infoUntil && now >= infoUntil) infoUntil = 0;
  if (volUntil && now >= volUntil) { volUntil = 0; volShown = -1; }
  if (cardUntil && now >= cardUntil) cardUntil = 0;
  if (progMode) { screens::setShift(0, 0); screens::progress(progHead.c_str(), progPct); return; }
  if (cardUntil) {
    screens::setShift(0, 0);
    screens::Card k;
    k.icon = cardIcon; k.head = cardHead.c_str(); k.big = cardBig.c_str(); k.bar = cardBar; k.battery = cardBat;
    screens::card(k, now);
    return;
  }
  if (msgMode) {
    screens::setShift(0, 0);
    screens::message(msgTitle.c_str(), msgL1.c_str(), msgL2.c_str(), msgQr.c_str(), now);
  } else if (infoUntil) {
    drawInfo();
  } else if (playMode() && !clockView) {
    wander(1);
    String title = cur.title.length() ? cur.title : cur.text;
    String meta = metaLeft();
    String time;
    float pos = cur.position;
    if (cur.state == "playing") pos += (now - cur.rxMillis) / 1000.0f;
    if (cur.duration > 0 && pos > cur.duration) pos = cur.duration;
    if (cfg.show & SHOW_TIME)
      time = cur.duration > 0 ? fmtTime((int)pos) + "/" + fmtTime((int)cur.duration) : String("LIVE");
    screens::Now v;
    v.title = title.c_str();
    v.artist = cur.title.length() ? cur.artist.c_str() : "";
    v.album = (cfg.show & SHOW_ALBUM) ? cur.album.c_str() : "";
    v.metaL = meta.c_str();
    v.metaR = time.c_str();
    v.playing = cur.state == "playing";
    v.progress = cur.duration > 0 ? pos / cur.duration : -1;
    v.dots = cfg.show & SHOW_DOTS;
    v.since = trackSince;
    v.speed = cfg.speed;
    v.battery = (cfg.show & SHOW_BATTERY) ? batPct() : -1;
    v.charging = batCharging();
    if (cur.state == "paused") screens::paused(v, now);   // only title and artist, big, with a pause mark
    else if (newTrackUntil && now < newTrackUntil) screens::newTrack(v, now);
    else screens::nowPlaying(v, now);
  } else if (cfg.miniClock && idleSince && now - idleSince > 2UL * 3600000UL && now - lastKeyAt > 600000) {
    // Two hours without music: only the time, small, a new spot every 30 s.
    screens::setShift(0, 0);
    struct tm t;
    char hm[8] = "--:--";
    if (localNow(t)) strftime(hm, sizeof hm, "%H:%M", &t);
    uint32_t k = now / 30000;
    int x = (int)((k * 97) % 90) + 2, y = (int)((k * 37) % 50) + 10;
    screens::miniClock(hm, x, y);
  } else {
    roam(newsText.length() && wifiReady());
    struct tm t;
    char hm[8] = "--:--", date[24] = "";
    if (localNow(t)) {
      strftime(hm, sizeof hm, "%H:%M", &t);
      strftime(date, sizeof date, "%a %d %b", &t);
      for (char *p = date; *p; p++) *p = toupper(*p);
    }
    String note;
    if (!wifiReady()) note = "OFFLINE";
    else if (!cur.reachable && cur.rxMillis) note = "TRACK FLY NOT FOUND";
    else { note = followLabel(); note.toUpperCase(); }
    screens::Clock c;
    c.time = hm; c.date = date; c.note = note.c_str();
    c.news = wifiReady() ? newsText.c_str() : "";
    c.speed = cfg.speed;
    c.battery = (cfg.show & SHOW_BATTERY) ? batPct() : -1;
    c.charging = batCharging();
    c.corner = (now / 240000) % 4;   // a new corner every 4 minutes
    screens::clock(c, now);
  }
}

void uiDrawNow() { drawFrame(); oledPush(); }

// ---------- keys ----------
bool uiKeyWake() {
  lastKeyAt = millis();
  if (manualOff) { manualOff = false; return true; }
  if (!screenLit) { peekUntil = millis() + 15000; return true; }   // first press only lights it
  if (peekUntil) peekUntil = millis() + 15000;
  return false;
}

void uiInfo() {
  if (infoUntil && millis() < infoUntil) { infoUntil = 0; return; }   // pressed again: back
  infoUntil = millis() + 7000;
}

void uiToggleClock() { clockView = !clockView; infoUntil = 0; }

void uiVolume(int v) {
  volShown = v; volUntil = millis() + 1500;
  uiCard(screens::IC_VOLUME, "VOLUME", String(v), v, 1500);
}

void uiSleepTimer() {
  static const uint8_t MIN[4] = {0, 15, 30, 60};
  sleepStep = (sleepStep + 1) % 4;
  sleepAt = sleepStep ? (millis() + MIN[sleepStep] * 60000UL) | 1 : 0;
  uiCard(screens::IC_MOON, "SLEEP TIMER", sleepStep ? String(MIN[sleepStep]) + " min" : String("Off"), -1, 1800);
}

static void sleepLoop() {
  if (!sleepAt || (int32_t)(millis() - sleepAt) < 0) return;
  sleepAt = 0; sleepStep = 0;
  if (uiPlaying()) feedControl("playpause");    // pause, then dark until a key
  manualOff = true;
  Serial.println("sleep timer: paused, screen off");
}

// Battery: a warning at 15 %, the dimmest screen at 5 %, a card when the charger goes in.
static void batteryLoop() {
  int p = batPct();
  bool chg = batCharging();
  if (chg && !wasCharging) {     // the charger went in: say so at once, even on a dark screen
    uiCard(screens::IC_PLUG, "CHARGING", p >= 0 ? String(p) + " %" : String(""), -1, 3000);
    if (!screenLit) peekUntil = millis() + 6000;
  }
  wasCharging = chg;
  if (p < 0 || chg || p >= 20) lowWarned = false;
  else if (p <= 15 && !lowWarned && screenLit) {
    lowWarned = true;
    uiCard(screens::IC_BATTERY, "BATTERY LOW", String(p) + " %", -1, 5000);
    cardBat = p;
  }
}

void uiScreenOff() { manualOff = true; }

int uiVolumeNow() { return cur.volume; }

// The Info key: the device itself (the track is on the main screen already).
static void drawInfo() {
  screens::setShift(0, 0);
  static const char *BR[4] = {"25 %", "50 %", "75 %", "100 %"};
  String sleep = sleepAt ? String((sleepAt - millis()) / 60000 + 1) + " MIN" : String("OFF");
  String ip = wifiReady() ? WiFi.localIP().toString() : String(netInSetup() ? "SETUP" : "OFFLINE");
  String wifi = wifiReady() ? String(WiFi.RSSI()) + " dBm" : String("-");
  screens::Row r[4];
  r[0].label = "IP";     r[0].value = ip.c_str();
  r[1].label = "WIFI";   r[1].value = wifi.c_str(); r[1].right = "v" FW_VERSION;
  r[2].label = "SCREEN"; r[2].value = manualOff ? "OFF" : BR[cfg.bright > 3 ? 3 : cfg.bright];
  r[3].label = "SLEEP";  r[3].value = sleep.c_str();
  screens::status(r, 4);
}

// Firmware update: a big percentage, drawn at once (the web upload blocks the loop).
void uiProgress(const String &head, int pct) {
  if (progMode && pct == progPct && head == progHead) return;
  progMode = true; progHead = head; progPct = pct;
  uiDrawNow();
}

void uiLoop() {
  static uint32_t last = 0, lastLight = 0, lastTake = 0;
  uint32_t rev = curRev;
  // Copy the feed when it changed, and once a second for the position.
  if ((feedRevision() != curRev || millis() - lastTake > 1000) && feedTake(cur, rev)) {
    lastTake = millis();
    if (rev != curRev) {
      curRev = rev;
      String key = cur.title + "\x1F" + cur.artist + "\x1F" + cur.album + "\x1F" + cur.text;
      if (key != trackKey) {
        // A new track (not the first one after power on): big title + artist for 3 s.
        if (trackKey.length() && cur.state == "playing" && cur.title.length()) newTrackUntil = millis() + 3000;
        trackKey = key; trackSince = millis(); trackShifts++;
      }
    }
  }
  { uint32_t r = newsRev; String t; if (newsTake(t, r)) { newsRev = r; newsText = t; } }
  bool playing = !msgMode && playMode() && !clockView;
  bool ticker = !msgMode && !infoUntil && !playing && newsText.length() && wifiReady();
  if (clockView && !playMode()) clockView = false;   // nothing to hide any more
  updateLoop(!playMode());
  sleepLoop();
  if (feedControlFailed()) uiCard(screens::IC_WARN, "KEY", "Track Fly not reachable", -1, 2500);

  // Screen on/off and night dimming, checked twice a second.
  if (millis() - lastLight > 200) {
    lastLight = millis();
    batteryLoop();
    if (playing) idleSince = 0; else if (!idleSince) idleSince = millis();
    bool night = nightNow();
    bool lit = true;
    if (!msgMode && !playing && !(peekUntil && millis() < peekUntil)) {
      // Nothing plays: the clock, or a dark screen (after a short grace so a track
      // change does not blink the screen off).
      bool dark = !(cfg.show & SHOW_CLOCK) || (night && cfg.nightMode == 1);
      if (dark && millis() - idleSince > 8000) lit = false;
    }
    // Battery saver: on the cell with nothing playing for 10 minutes, the screen goes dark
    // (a key lights it for 15 s; music brings it back).
    if (cfg.saver && batOnBattery() && !msgMode && !playing && idleSince && millis() - idleSince > 600000 &&
        millis() - lastKeyAt > 600000 && !(peekUntil && millis() < peekUntil)) lit = false;
    if (peekUntil && millis() >= peekUntil) peekUntil = 0;
    if (manualOff) lit = false;
    if (lit != screenLit) { screenLit = lit; oledPower(lit); }
    // Burn-in care: 10 minutes without music or a key press, the clock goes to the
    // dimmest step; a key or a track brings the normal brightness back.
    bool idleDim = !msgMode && !playing && idleSince && millis() - idleSince > 600000 &&
                   millis() - lastKeyAt > 600000 && !(peekUntil && millis() < peekUntil);
    bool low = batOnBattery() && batPct() >= 0 && batPct() <= 5;   // make the last few % last
    bool dim = (night && cfg.nightMode == 0) || idleDim || low;
    if (dim != nightDim) { nightDim = dim; oledBrightness(dim ? 255 : cfg.bright); }
  }
  if (!screenLit) return;

  // ~30 frames/s while something moves, slower otherwise. Unchanged frames are not sent.
  uint32_t every = playing || ticker ? 33 : (cardUntil || msgMode || infoUntil || millis() - lastKeyAt < 1000) ? 60 : 250;
  if (millis() - last < every) return;
  last = millis();
  drawFrame();
  oledPush();
}
