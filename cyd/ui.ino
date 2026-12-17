// What is on screen and what a touch does. Drawing is in screens.cpp; this file picks
// the screen, feeds it, and sends it band by band (tft.ino).
//
// Landscape 320x240 (the CYD lying in its box, four keys around it: keys.ino).
// Touch:
//   tap                 opens the control panel over the right column (the cover stays):
//                         < what to follow >, previous | play/pause | next, volume dots
//   tap on the panel     the button; drag along the volume dots to set it (sent on release)
//   tap beside the panel closes it; it also closes 6 s after the last touch
//   hold 1.5 s           device info (WiFi, address, Track Fly); a tap closes it
// A touch on a dark screen only lights it.
#include <time.h>
#include "gfx.h"
#include "screens.h"

extern Settings cfg;

static bool msgMode = true;
static bool progMode = false;
static String progHead;
static int progPct = -1;
static String msgTitle, msgL1, msgL2, msgQr;

static NowPlaying cur;
static uint32_t curRev = 0xFFFFFFFF;
static uint32_t trackSince = 0;
static String trackKey;
static bool screenLit = false;
static bool nightDim = false;
static uint32_t idleSince = 0;
static uint32_t infoUntil = 0;       // on-screen settings open until then
static int setPage = 0, setLit = -1, setArmed = -1;
static uint32_t setLitUntil = 0, setArmedUntil = 0;
#define SET_PAGES 5
#define SET_OPEN_MS 30000
static uint32_t peekUntil = 0;       // a touch / key lit a dark screen until then
static uint32_t lastTouchAt = 0;
static String newsText;
static uint32_t newsRev = 0xFFFFFFFF;
// card (key / touch feedback) over the lower part
static String cardHead, cardBig;
static uint8_t cardIcon = 0;
static int cardBar = -1;
static uint32_t cardUntil = 0;
// control panel
static bool ctrlOpen = false;
static uint32_t ctrlOpenedAt = 0, ctrlUntil = 0;
static uint8_t ctrlLit = 0;
static uint32_t ctrlLitUntil = 0;
static int volPending = -1;
static uint32_t volPendingUntil = 0;
// calibration
static int calStep = -1;             // -1 off, 0..2 the target being shown
static bool calAuto = false;         // first start: give up quietly after a while
static uint32_t calSince = 0;
static int calRx[3], calRy[3];
static const int CAL_X[3] = {20, GFX_W - 20, 20}, CAL_Y[3] = {20, 20, GFX_H - 20};

#define CTRL_LOCK_MS 400
#define CTRL_OPEN_MS 6000
#define TAP_MIN_MS   60
#define TAP_MAX_MS   500
#define HOLD_MS      1500
#define HOLD_SLOP    30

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
  cardIcon = icon; cardHead = head; cardBig = big; cardBar = bar;
  cardUntil = millis() + ms;
  ctrlOpen = false;
}

bool uiPlaying() { return cur.reachable && cur.state == "playing"; }
int uiVolumeNow() { return cur.volume; }

static uint8_t brightLevel() {
  static const uint8_t L[4] = {40, 90, 160, 255};
  return L[cfg.bright > 3 ? 3 : cfg.bright];
}

void uiApplySettings() {
  screens::setPalette(cfg.theme);
  tftOrientation();
  nightDim = false;
  if (screenLit) tftBacklight(brightLevel());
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

static bool localNow(struct tm &t) {
  time_t now = time(nullptr);
  if (now < 1700000000) return false;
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
  String t;
  auto add = [&t](const String &p) { if (p.length()) t += (t.length() ? " \xC2\xB7 " : "") + p; };
  if (cfg.show & SHOW_SOURCE) add(sourceName(cur.source));
  if (cfg.show & SHOW_ZONE) add(cur.zone);
  if (cfg.show & SHOW_POS) {
    String pos;
    if (cur.playlist.length() && cur.queueIndex > 0)
      pos = String(cur.queueIndex) + (cur.queueCount > 0 ? "/" + String(cur.queueCount) : "");
    else if (cur.trackNumber > 0)
      pos = cur.trackCount > 0 ? String(cur.trackNumber) + "/" + String(cur.trackCount) : "#" + String(cur.trackNumber);
    else if (cur.queueRemaining > 0)
      pos = String(cur.queueRemaining) + " left";
    add(pos);
  }
  if (cur.state == "paused") add("paused");
  t.toUpperCase();
  return t;
}

static String targetLabel() {
  if (cfg.zone.length()) return "Roon \xC2\xB7 " + cfg.zone;
  if (cfg.source.length()) return sourceName(cfg.source);
  return "Auto";
}

static void stepTarget(int dir) {
  Target list[13]; int n = 0;
  list[n++] = Target{"Auto", "", ""};
  Target got[12]; int g = feedTargets(got, 12);
  for (int i = 0; i < g; i++) if (got[i].source.length() || got[i].zone.length()) list[n++] = got[i];
  int at = 0;
  for (int i = 0; i < n; i++)
    if (list[i].zone == cfg.zone && (list[i].zone.length() || list[i].source == cfg.source)) at = i;
  at = (at + dir + n) % n;
  cfg.zone = list[at].zone;
  cfg.source = list[at].zone.length() ? String("") : list[at].source;
  settingsSave();
  feedKick();
}

// ---------- drawing ----------
// Strings for one frame, made once and drawn in every band.
struct Frame {
  String a, b, c, d, e, f, g;
  screens::Now now;
  screens::Clock clk;
  screens::Panel panel;
  screens::Card card;
  screens::Row rows[5];
  String sv[screens::SET_ROWS];
  screens::SetRow srows[screens::SET_ROWS];
  screens::SetPage spage;
  enum { F_PROG, F_CAL, F_MSG, F_INFO, F_NOW, F_CLOCK } kind;
  bool ctrl = false, showCard = false;
};
static Frame fr;

static void prepare(uint32_t now) {
  if (infoUntil && now >= infoUntil) infoUntil = 0;
  if (cardUntil && now >= cardUntil) cardUntil = 0;
  if (ctrlLitUntil && now >= ctrlLitUntil) { ctrlLitUntil = 0; ctrlLit = 0; }
  fr.ctrl = false; fr.showCard = false;
  if (progMode) { fr.kind = Frame::F_PROG; return; }
  if (calStep >= 0) { fr.kind = Frame::F_CAL; return; }
  if (msgMode) { fr.kind = Frame::F_MSG; return; }
  if (infoUntil) {
    fr.kind = Frame::F_INFO;
    if (setLitUntil && now >= setLitUntil) { setLitUntil = 0; setLit = -1; }
    if (setArmedUntil && now >= setArmedUntil) { setArmedUntil = 0; setArmed = -1; }
    buildPage(now);
    return;
  }
  bool lower = !ctrlOpen && !cardUntil;
  if (playMode()) {
    fr.kind = Frame::F_NOW;
    fr.a = cur.title.length() ? cur.title : cur.text;
    fr.b = metaLeft();
    float pos = cur.position;
    if (cur.state == "playing") pos += (now - cur.rxMillis) / 1000.0f;
    if (cur.duration > 0 && pos > cur.duration) pos = cur.duration;
    fr.c = ""; fr.d = "";
    if (cfg.show & SHOW_TIME) {
      if (cur.duration > 0) { fr.c = fmtTime((int)pos); fr.d = fmtTime((int)cur.duration); }
      else fr.d = "LIVE";
    }
    screens::Now &v = fr.now;
    v = screens::Now();
    v.title = fr.a.c_str();
    v.artist = cur.title.length() ? cur.artist.c_str() : "";
    v.album = (cfg.show & SHOW_ALBUM) ? cur.album.c_str() : "";
    v.metaL = fr.b.c_str();
    v.elapsed = fr.c.c_str(); v.total = fr.d.c_str();
    struct tm lt;
    fr.g = "";
    if ((cfg.show & SHOW_CLOCK) && localNow(lt)) { char hm[8]; strftime(hm, sizeof hm, "%H:%M", &lt); fr.g = hm; }
    v.clock = fr.g.c_str();
    v.playing = cur.state == "playing";
    v.progress = cur.duration > 0 ? pos / cur.duration : -1;
    v.dots = cfg.show & SHOW_DOTS;
    v.since = trackSince;
    v.speed = cfg.speed;
    v.art = cfg.art;
    v.lower = lower;
  } else {
    fr.kind = Frame::F_CLOCK;
    struct tm t;
    char hm[8] = "--:--", date[24] = "";
    if (localNow(t)) {
      strftime(hm, sizeof hm, "%H:%M", &t);
      strftime(date, sizeof date, "%a %d %b", &t);
      for (char *p = date; *p; p++) *p = toupper(*p);
    }
    fr.a = hm; fr.b = date;
    if (!wifiReady()) fr.c = "OFFLINE";
    else if (!cur.reachable && cur.rxMillis) fr.c = "TRACK FLY NOT FOUND";
    else { fr.c = cfg.zone.length() || cfg.source.length() ? targetLabel() : String(""); fr.c.toUpperCase(); }
    fr.clk = screens::Clock();
    fr.clk.time = fr.a.c_str(); fr.clk.date = fr.b.c_str(); fr.clk.note = fr.c.c_str();
    fr.clk.news = wifiReady() ? newsText.c_str() : "";
    fr.clk.speed = cfg.speed;
    fr.clk.lower = lower;
  }
  if (ctrlOpen) {
    fr.ctrl = true;
    fr.e = targetLabel(); fr.e.toUpperCase();
    fr.panel.target = fr.e.c_str();
    fr.panel.playing = uiPlaying();
    fr.panel.volume = (volPending >= 0 && now < volPendingUntil) ? volPending : cur.volume;
    fr.panel.lit = ctrlLit;
  } else if (cardUntil) {
    fr.showCard = true;
    fr.card.icon = cardIcon; fr.card.head = cardHead.c_str(); fr.card.big = cardBig.c_str(); fr.card.bar = cardBar;
  }
}

static void paint(uint32_t now, const uint16_t *art) {
  switch (fr.kind) {
    case Frame::F_PROG: screens::progress(progHead.c_str(), progPct); return;
    case Frame::F_CAL: {
      const char *hint = calStep == 0 && calAuto ? "Tap the dot (touch setup)" : "Tap the dot";
      screens::calibrate(calStep, CAL_X[calStep], CAL_Y[calStep], hint);
      return;
    }
    case Frame::F_MSG: screens::message(msgTitle.c_str(), msgL1.c_str(), msgL2.c_str(), msgQr.c_str(), now); return;
    case Frame::F_INFO: screens::settings(fr.spage); return;
    case Frame::F_NOW: fr.now.artPx = art; screens::nowPlaying(fr.now, now); break;
    case Frame::F_CLOCK: screens::clock(fr.clk, now); break;
  }
  if (fr.ctrl) screens::controls(fr.panel, now);
  else if (fr.showCard) screens::card(fr.card, now);
}

static void render() {
  uint32_t now = millis();
  prepare(now);
  const uint16_t *art = fr.kind == Frame::F_NOW && cfg.art ? artLock() : nullptr;
  for (int y = 0; y < GFX_H; y += BAND_H) {
    gfx::begin(y);
    paint(now, art);
    tftPushBand(y);
  }
  if (fr.kind == Frame::F_NOW && cfg.art) artUnlock();
}

void uiDrawNow() { render(); }

void uiBootLogo() {
  uint32_t t0 = millis();
  bool lit = false;
  while (millis() - t0 < 1500) {
    uint32_t ms = millis() - t0;
    for (int y = 0; y < GFX_H; y += BAND_H) { gfx::begin(y); screens::logo(ms, "v" FW_VERSION); tftPushBand(y); }
    if (!lit) { tftBacklight(brightLevel()); lit = true; screenLit = true; }
    delay(16);
  }
}

void uiProgress(const String &head, int pct) {
  if (progMode && pct == progPct && head == progHead) return;
  progMode = true; progHead = head; progPct = pct;
  if (!screenLit) { screenLit = true; tftBacklight(brightLevel()); }
  uiDrawNow();
}

// ---------- calibration ----------
void uiCalibrate(bool firstStart) {
  calStep = 0; calAuto = firstStart; calSince = millis();
  ctrlOpen = false; infoUntil = 0;
  peekUntil = millis() + 60000;
}

static void calibrationTouch(int rx, int ry) {
  calRx[calStep] = rx; calRy[calStep] = ry;
  calSince = millis();
  if (++calStep < 3) return;
  calStep = -1;
  if (touchCalibrate(calRx, calRy)) {
    cfg.tCal = true;
    settingsSave();
    uiToast("Touch calibrated", 2000);
  } else {
    uiCalibrate(calAuto);                 // the taps made no sense: again
  }
}

// ---------- keys (keys.ino) ----------
bool uiKeyWake() {
  lastTouchAt = millis();
  if (!screenLit) { peekUntil = millis() + 15000; return true; }
  if (peekUntil) peekUntil = millis() + 15000;
  return false;
}

// ---------- the box's keys (keys.ino) ----------
static uint32_t volSendAt = 0;

void uiInfoToggle() {
  if (msgMode || progMode || calStep >= 0) return;
  ctrlOpen = false;
  if (infoUntil) { infoUntil = 0; return; }
  setPage = 0; setArmed = -1; infoUntil = millis() + SET_OPEN_MS;
}

// next / previous while the settings are open: turn the page (true = the key is used up)
bool uiSettingsKey(int dir) {
  if (!infoUntil) return false;
  setPage = (setPage + dir + SET_PAGES) % SET_PAGES;
  setArmed = -1; infoUntil = millis() + SET_OPEN_MS;
  return true;
}

// Hold next / previous: volume up / down a step at a time, shown on a card, sent to
// Track Fly at most every 300 ms (and once more when the key is let go).
void uiVolumeStep(int dir) {
  uint32_t t = millis();
  int base = (volPending >= 0 && t < volPendingUntil) ? volPending : cur.volume;
  if (base < 0) { uiCard(screens::IC_VOLUME, "VOLUME", "No volume control", -1, 1500); return; }
  int v = constrain(base + dir * 2, 0, 100);
  volPending = v; volPendingUntil = t + 3000;
  if (!volSendAt) volSendAt = t + 300;
  uiCard(screens::IC_VOLUME, "VOLUME", String(v), v, 1500);
}
void uiVolumeDone() { if (volPending >= 0 && volSendAt) volSendAt = millis(); }

// Hold i: follow the next player / Roon zone (Auto first).
void uiNextTarget() {
  stepTarget(1);
  String l = targetLabel();
  uiCard(screens::IC_ZONE, "FOLLOWING", l, -1, 2200);
}

// ---------- on-screen settings (hold the screen 1.5 s, or the i key) ----------
// Page 0 is the device info; the others hold the web page's everyday settings. A row is
// changed by a tap; restart / WiFi setup want a second tap within 3 s.
static const char *const THEMES[4] = {"Track Fly", "Green", "Amber", "White"};
static const char *const BRIGHT[4] = {"25%", "50%", "75%", "100%"};
static const char *const SPEEDS[4] = {"Slow", "Normal", "Fast", "Off"};

static void buildPage(uint32_t now) {
  (void)now;
  screens::SetRow *r = fr.srows;
  String *v = fr.sv;
  for (int i = 0; i < screens::SET_ROWS; i++) { r[i] = screens::SetRow(); v[i] = ""; }
  auto sw = [&](int i, const char *label, bool on) { r[i].label = label; r[i].kind = 1; r[i].on = on; };
  auto ch = [&](int i, const char *label, const String &val) { v[i] = val; r[i].label = label; r[i].kind = 2; r[i].value = v[i].c_str(); };
  auto act = [&](int i, const char *label, const String &val) {
    v[i] = setArmed == i ? String("Tap again") : val; r[i].label = label; r[i].kind = 3; r[i].value = v[i].c_str();
  };
  auto inf = [&](int i, const char *label, const String &val) { v[i] = val; r[i].label = label; r[i].kind = 0; r[i].value = v[i].c_str(); };
  int n = 0;
  const char *title = "";
  switch (setPage) {
    case 0: {
      title = "Track Fly display";
      inf(0, "WIFI", wifiReady() ? WiFi.SSID() + " \xC2\xB7 " + String(WiFi.RSSI()) + " dBm" : String("offline"));
      inf(1, "ADDRESS", cfg.name + ".local");
      inf(2, "IP", wifiReady() ? WiFi.localIP().toString() : String("-"));
      String fb = feedBase(); fb.replace("http://", "");
      inf(3, "TRACK FLY", fb);
      ch(4, "Follow", targetLabel());
      n = 5; break;
    }
    case 1:
      title = "Screen";
      ch(0, "Brightness", BRIGHT[cfg.bright > 3 ? 3 : cfg.bright]);
      ch(1, "Colours", THEMES[cfg.theme > 3 ? 0 : cfg.theme]);
      sw(2, "Album cover", cfg.art);
      sw(3, "Upside down", cfg.flip);
      act(4, "Calibrate touch", "");
      n = 5; break;
    case 2:
      title = "Show while playing";
      sw(0, "Source", cfg.show & SHOW_SOURCE);
      sw(1, "Roon zone", cfg.show & SHOW_ZONE);
      sw(2, "Place in album", cfg.show & SHOW_POS);
      sw(3, "Times", cfg.show & SHOW_TIME);
      sw(4, "Dot row", cfg.show & SHOW_DOTS);
      n = 5; break;
    case 3: {
      title = "When idle";
      sw(0, "Clock", cfg.show & SHOW_CLOCK);
      if (cfg.newsUrl.length()) sw(1, "Headlines", cfg.newsOn);
      else inf(1, "HEADLINES", "set a feed on the web page");
      ch(2, "Scroll speed", SPEEDS[cfg.speed > 3 ? 1 : cfg.speed]);
      char nt[24];
      snprintf(nt, sizeof nt, "Night %02d-%02d", cfg.nightFrom / 60, cfg.nightTo / 60);
      fr.e = nt;                                  // kept for the frame
      sw(3, fr.e.c_str(), cfg.night);
      ch(4, "At night", cfg.nightMode ? "Screen off" : "Dim");
      n = 5; break;
    }
    default: {
      title = "Device";
      String latest = updateLatest();
      inf(0, "FIRMWARE", "v" FW_VERSION + (latest.length() && latest != FW_VERSION ? " \xC2\xB7 " + latest + " out" : String("")));
      sw(1, "Auto update", cfg.autoUpdate);
      act(2, "Check for update", "");
      act(3, "WiFi setup", "");
      act(4, "Restart", "");
      n = 5; break;
    }
  }
  fr.spage.title = title;
  fr.spage.rows = r;
  fr.spage.n = n;
  fr.spage.page = setPage;
  fr.spage.pages = SET_PAGES;
  fr.spage.lit = setLit;
}

static bool armed(int row) {
  if (setArmed == row && millis() < setArmedUntil) { setArmed = -1; return true; }
  setArmed = row; setArmedUntil = millis() + 3000;
  return false;
}

static void settingsTap(int hit) {
  if (hit == screens::SET_DONE) { infoUntil = 0; return; }
  if (hit == screens::SET_PREV || hit == screens::SET_NEXT) {
    setPage = (setPage + (hit == screens::SET_NEXT ? 1 : -1) + SET_PAGES) % SET_PAGES; setArmed = -1;
    return;
  }
  if (hit < 0) return;
  setLit = hit; setLitUntil = millis() + 200;
  bool save = true;
  switch (setPage * 10 + hit) {
    case 4: stepTarget(1); save = false; break;                           // saves itself
    case 10: cfg.bright = (cfg.bright + 1) % 4; uiApplySettings(); break;
    case 11: cfg.theme = (cfg.theme + 1) % 4; uiApplySettings(); break;
    case 12: cfg.art = !cfg.art; break;
    case 13: cfg.flip = !cfg.flip; uiApplySettings(); break;
    case 14: save = false; infoUntil = 0; uiCalibrate(false); break;
    case 20: cfg.show ^= SHOW_SOURCE; break;
    case 21: cfg.show ^= SHOW_ZONE; break;
    case 22: cfg.show ^= SHOW_POS; break;
    case 23: cfg.show ^= SHOW_TIME; break;
    case 24: cfg.show ^= SHOW_DOTS; break;
    case 30: cfg.show ^= SHOW_CLOCK; break;
    case 31: if (cfg.newsUrl.length()) { cfg.newsOn = !cfg.newsOn; newsRefresh(); } else save = false; break;
    case 32: cfg.speed = (cfg.speed + 1) % 4; break;
    case 33: cfg.night = !cfg.night; break;
    case 34: cfg.nightMode ^= 1; break;
    case 41: cfg.autoUpdate = !cfg.autoUpdate; break;
    case 42: save = false; updateCheckNow(); uiToast("Checking for updates", 2000); break;
    case 43: save = false; if (armed(3)) { infoUntil = 0; netStartSetup(); } break;
    case 44: save = false; if (armed(4)) { uiMessage("Restarting"); uiDrawNow(); delay(300); ESP.restart(); } break;
    default: save = false; break;
  }
  if (save) settingsSave();
}

// ---------- touch ----------
static void openCtrl() {
  ctrlOpen = true; cardUntil = 0;
  ctrlOpenedAt = millis(); ctrlUntil = ctrlOpenedAt + CTRL_OPEN_MS;
  feedKick();                             // fresh volume / state
}

static void litButton(uint8_t b) { ctrlLit = b; ctrlLitUntil = millis() + 250; }

static void touchLoop() {
  static bool down = false, swallow = false, longFired = false, volDrag = false;
  static uint32_t pressAt = 0, lastPoll = 0;
  static int px0, py0, pxl, pyl, rawX, rawY;
  if (millis() - lastPoll < 15) return;
  lastPoll = millis();
  int x, y, rx = 0, ry = 0;
  bool now = calStep >= 0 ? touchRaw(rx, ry) : touchRead(x, y);
  uint32_t t = millis();
  if (now && !down) {                     // press
    down = true; pressAt = t; longFired = false; volDrag = false;
    if (calStep >= 0) { rawX = rx; rawY = ry; return; }
    px0 = pxl = x; py0 = pyl = y;
    lastTouchAt = t;
    swallow = !screenLit;
    if (swallow) { peekUntil = t + 15000; return; }
    if (peekUntil) peekUntil = t + 15000;
    volDrag = ctrlOpen && t - ctrlOpenedAt >= CTRL_LOCK_MS && screens::panelHit(x, y, nullptr) == 6 && cur.volume >= 0;
    return;
  }
  if (now && down) {                      // held
    if (calStep >= 0) { rawX = (rawX * 3 + rx) / 4; rawY = (rawY * 3 + ry) / 4; return; }
    pxl = x; pyl = y;
    lastTouchAt = t;
    if (swallow) return;
    if (volDrag) {
      int v;
      if (screens::panelHit(x, screens::VOL_Y, &v) == 6) { volPending = v; volPendingUntil = t + 3000; }
      ctrlUntil = t + CTRL_OPEN_MS;
      return;
    }
    if (!ctrlOpen && !infoUntil && !longFired && !msgMode && t - pressAt >= HOLD_MS &&
        abs(x - px0) < HOLD_SLOP && abs(y - py0) < HOLD_SLOP) {
      longFired = true;
      setPage = 0; setArmed = -1; infoUntil = t + SET_OPEN_MS;
    }
    return;
  }
  if (!now && down) {                     // release
    down = false;
    uint32_t held = t - pressAt;
    if (calStep >= 0) { if (held >= 80) calibrationTouch(rawX, rawY); return; }
    if (swallow || longFired) return;
    if (volDrag) {
      if (volPending >= 0) { feedControl("volume", volPending); volPendingUntil = t + 2500; }
      return;
    }
    if (infoUntil) {
      infoUntil = t + SET_OPEN_MS;
      int dx = pxl - px0, dy = pyl - py0;
      if (held < 900 && abs(dx) > 50 && abs(dy) < 45) {          // swipe: turn the page
        setPage = (setPage + (dx < 0 ? 1 : -1) + SET_PAGES) % SET_PAGES; setArmed = -1;
        return;
      }
      if (held < TAP_MIN_MS || held > TAP_MAX_MS) return;
      settingsTap(screens::settingsHit(pxl, pyl, fr.spage.n));
      return;
    }
    if (held < TAP_MIN_MS || held > TAP_MAX_MS) return;
    if (msgMode) return;
    if (!ctrlOpen) { openCtrl(); return; }
    if (pressAt - ctrlOpenedAt < CTRL_LOCK_MS) return;   // a shaky double tap
    ctrlUntil = t + CTRL_OPEN_MS;
    int v = -1;
    switch (screens::panelHit(pxl, pyl, &v)) {
      case 0: ctrlOpen = false; break;                  // beside the panel: close
      case 1: feedControl("prev"); litButton(1); break;
      case 2: feedControl("playpause"); litButton(2); break;
      case 3: feedControl("next"); litButton(3); break;
      case 4: stepTarget(-1); litButton(4); break;
      case 5: stepTarget(1); litButton(5); break;
      case 6:
        if (cur.volume >= 0 && v >= 0) { volPending = v; volPendingUntil = t + 2500; feedControl("volume", v); }
        break;
    }
  }
}

// ---------- loop ----------
void uiLoop() {
  static uint32_t last = 0, lastLight = 0, lastTake = 0;
  uint32_t rev = curRev;
  if ((feedRevision() != curRev || millis() - lastTake > 1000) && feedTake(cur, rev)) {
    lastTake = millis();
    if (rev != curRev) {
      curRev = rev;
      String key = cur.title + "\x1F" + cur.artist + "\x1F" + cur.album + "\x1F" + cur.text;
      if (key != trackKey) { trackKey = key; trackSince = millis(); }
    }
  }
  { String s; uint32_t r; if (newsTake(s, r) && r != newsRev) { newsRev = r; newsText = s; } }
  bool playing = !msgMode && playMode();
  updateLoop(!playMode());
  if (feedControlFailed()) uiCard(screens::IC_WARN, "", "Track Fly not reachable", -1, 2500);
  if (volPending >= 0 && volSendAt && millis() >= volSendAt) { volSendAt = 0; feedControl("volume", volPending); }
  touchLoop();
  if (ctrlOpen && millis() > ctrlUntil) ctrlOpen = false;
  if (calStep >= 0 && calAuto && millis() - calSince > 20000) {
    // first start and nobody tapped: maybe no touch chip. Keep the defaults, don't ask again.
    calStep = -1; cfg.tCal = true; settingsSave();
  }

  if (millis() - lastLight > 200) {
    lastLight = millis();
    if (playing) idleSince = 0; else if (!idleSince) idleSince = millis();
    bool night = nightNow();
    bool lit = true;
    bool busy = msgMode || progMode || calStep >= 0 || infoUntil || ctrlOpen;
    if (!busy && !playing && !(peekUntil && millis() < peekUntil)) {
      bool dark = !(cfg.show & SHOW_CLOCK) || (night && cfg.nightMode == 1);
      if (dark && millis() - idleSince > 8000) lit = false;
    }
    if (peekUntil && millis() >= peekUntil) peekUntil = 0;
    bool dim = night && cfg.nightMode == 0 && !busy;
    uint8_t level = lit ? (dim ? 12 : brightLevel()) : 0;
    if (lit != screenLit || dim != nightDim) {
      screenLit = lit; nightDim = dim;
      if (lit) { tftWake(); render(); }   // the picture first, then the light
      tftBacklight(level);
    }
  }
  if (!screenLit) return;
  bool moving = (playing && !ctrlOpen) || (!playing && newsText.length()) || msgMode || calStep >= 0 ||
                ctrlOpen || cardUntil || millis() - lastTouchAt < 1000;
  uint32_t every = moving ? 40 : 250;
  if (millis() - last < every) return;
  last = millis();
  render();
}
