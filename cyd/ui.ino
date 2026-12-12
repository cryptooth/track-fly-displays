// What is on screen and what a touch does. Drawing is in screens.cpp; this file picks
// the screen, feeds it, and sends it band by band (tft.ino).
//
// Touch:
//   tap                 opens the control panel over the lower part (the cover stays):
//                         < what to follow >, previous | play/pause | next, volume dots
//   tap on the panel     the button; drag along the volume dots to set it (sent on release)
//   tap above the panel  closes it; it also closes 6 s after the last touch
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
static uint32_t infoUntil = 0;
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
static const int CAL_X[3] = {20, 220, 20}, CAL_Y[3] = {20, 20, 300};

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
    fr.a = wifiReady() ? WiFi.SSID() + " \xC2\xB7 " + String(WiFi.RSSI()) + " dBm" : String("offline");
    fr.b = cfg.name + ".local";
    fr.c = wifiReady() ? WiFi.localIP().toString() : String("-");
    fr.d = feedBase(); fr.d.replace("http://", "");
    fr.e = targetLabel();
    fr.f = "v" FW_VERSION " \xC2\xB7 TAP TO CLOSE";
    fr.rows[0] = {"WIFI", fr.a.c_str()};
    fr.rows[1] = {"ADDRESS", fr.b.c_str()};
    fr.rows[2] = {"IP", fr.c.c_str()};
    fr.rows[3] = {"TRACK FLY", fr.d.c_str()};
    fr.rows[4] = {"FOLLOWING", fr.e.c_str()};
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
    case Frame::F_INFO: screens::status("Track Fly display", fr.rows, 5, fr.f.c_str()); return;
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
      if (screens::panelHit(x, max(y, 290), &v) == 6) { volPending = v; volPendingUntil = t + 3000; }
      ctrlUntil = t + CTRL_OPEN_MS;
      return;
    }
    if (!ctrlOpen && !infoUntil && !longFired && !msgMode && t - pressAt >= HOLD_MS &&
        abs(x - px0) < HOLD_SLOP && abs(y - py0) < HOLD_SLOP) {
      longFired = true;
      infoUntil = t + 20000;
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
    if (held < TAP_MIN_MS || held > TAP_MAX_MS) return;
    if (infoUntil) { infoUntil = 0; return; }
    if (msgMode) return;
    if (!ctrlOpen) { openCtrl(); return; }
    if (pressAt - ctrlOpenedAt < CTRL_LOCK_MS) return;   // a shaky double tap
    ctrlUntil = t + CTRL_OPEN_MS;
    int v = -1;
    switch (screens::panelHit(pxl, pyl, &v)) {
      case 0: ctrlOpen = false; break;                  // above the panel: close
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
  if (feedControlFailed()) uiCard(screens::IC_WARN, "TOUCH", "Track Fly not reachable", -1, 2500);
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
