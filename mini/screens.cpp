// Screen layouts for the 128x64 SSD1306 OLED (monochrome).
//
//   y  1-9    meta line   ROON · 3/12                  1:23/4:56
//   y 12-25   title       Kode Mono Bold 14, scrolls with dithered edges
//   y 27-37   artist      Kode Mono 11
//   y 40-48   album       Kode Mono 9
//   y 54-61   32 dots: played ones lit, the playhead lifted out of the row
//
// The dot row is the Track Fly mark: playing = the dot is lifted, paused = it sits back
// in the row as a ring, nothing playing = a flat row (or the clock).
#include "screens.h"
#include "gfx.h"
#include "fonts.h"
#include "tf_qrcode.h"
#include <string.h>
#include <stdio.h>

namespace screens {

static const int DOTS = 32, PITCH = 4, DOT_X0 = 2, ROW_Y = 61, LIFT_Y = 56;
static const int GAP = 36;                      // space between the end and the start of a scrolling line

void setShift(int dx, int dy) { gfx::shiftX = dx; gfx::shiftY = dy; }

// Smooth filled circle (4x4 supersampling), for the larger logo dots.
static void disc(float cx, float cy, float r, uint8_t level) {
  for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++)
    for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
      int in = 0;
      for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
          float dx = x + (i + 0.5f) / 4 - cx, dy = y + (j + 0.5f) / 4 - cy;
          if (dx * dx + dy * dy <= r * r) in++;
        }
      if (in >= 7) gfx::pixel(x, y, level);   // mono: lit when about half covered
    }
}

// Marquee: hold at the start, glide left, wrap round to the start again.
static const uint32_t HOLD = 2600;
static uint32_t scrollTravel(int w, uint8_t speed) {
  static const int pxs[] = {12, 20, 32};
  return (uint32_t)(w + GAP) * 1000 / pxs[speed >= 3 ? 1 : speed];   // 3 = off: one pass at normal pace
}
static int scrollOffset(int w, int avail, uint32_t t, uint8_t speed) {
  if (w <= avail) return 0;
  const uint32_t hold = HOLD;
  uint32_t travel = scrollTravel(w, speed);
  uint32_t ph = t % (hold + travel);
  return ph < hold ? 0 : (int)((uint64_t)(ph - hold) * (w + GAP) / travel);
}

// One line of segments (text, level), scrolled as a whole.
struct Seg { const char *s; uint8_t level; };

static void line(const Font &f, int baseline, int y0, int y1, const Seg *seg, int n,
                 uint32_t t, uint8_t speed, int x0 = 0) {
  int w = 0, avail = GFX_W - x0;
  for (int i = 0; i < n; i++) w += gfx::textWidth(f, seg[i].s);
  // Scroll off: one glide, then the start of the line stays, cut off with an ellipsis.
  if (speed >= 3 && w > avail && t >= HOLD + scrollTravel(w, speed)) {
    const char *ell = "\xE2\x80\xA6";
    int ew = gfx::textWidth(f, ell);
    if (!ew) { ell = "..."; ew = gfx::textWidth(f, ell); }
    int x = x0, clip = GFX_W - ew - 2;
    for (int i = 0; i < n; i++) x += gfx::text(f, x, baseline, seg[i].s, seg[i].level, x0, clip);
    gfx::text(f, clip + 1, baseline, ell, seg[0].level);
    return;
  }
  int off = scrollOffset(w, avail, t, speed);
  for (int copy = 0; copy < (w > avail ? 2 : 1); copy++) {
    int x = x0 - off + copy * (w + GAP);
    for (int i = 0; i < n; i++) x += gfx::text(f, x, baseline, seg[i].s, seg[i].level, x0, GFX_W);
  }
  if (w > avail) gfx::fadeEdges(x0, GFX_W, y0, y1, off ? 6 : 0, 8);
}

static void dotRow(const Now &n, uint32_t ms) {
  if (n.volume >= 0) {           // volume: lit dots up to the level, nothing lifted
    int lit = (n.volume * DOTS + 50) / 100;
    for (int i = 0; i < DOTS; i++) gfx::dot(DOT_X0 + i * PITCH, ROW_Y, i < lit ? 13 : 2);
    return;
  }
  int head;
  if (n.progress >= 0) {
    float p = n.progress > 1 ? 1 : n.progress;
    head = (int)(p * (DOTS - 1) + 0.5f);
  } else {
    head = n.playing ? (int)((ms / 900) % DOTS) : 0;   // stream: the dot drifts along
  }
  for (int i = 0; i < DOTS; i++) {
    int cx = DOT_X0 + i * PITCH;
    if (i == head) {
      if (n.playing) gfx::dot(cx, LIFT_Y, 15);
      else gfx::ring(cx, ROW_Y, 11);
    } else {
      bool played = n.progress >= 0 && i < head;
      gfx::dot(cx, ROW_Y, played ? 8 : 2);
    }
  }
}

// Battery: a small cell 13x6 px with its nub, filled to the level; below 10 % it blinks.
// Charging: a small bolt left of it. Drawn with its left edge at x; returns the width.
static void bolt(int x, int top, uint8_t level) {
  static const char *B[7] = {"...#.", "..##.", ".##..", "#####", "..##.", ".##..", ".#..."};
  for (int j = 0; j < 7; j++) for (int i = 0; i < 5; i++) if (B[j][i] == '#') gfx::pixel(x + i, top + j, level);
}
static int batteryWidth(int pct, bool charging) { return pct < 0 ? 0 : charging ? 20 : 13; }
static void batteryAt(int x, int top, int pct, bool charging, uint32_t ms, uint8_t level) {
  if (pct < 0) return;
  if (charging) { bolt(x, top - 1, level); x += 7; }
  if (pct < 10 && !charging && (ms / 600) % 2) return;
  for (int i = 0; i < 11; i++) { gfx::pixel(x + i, top, level); gfx::pixel(x + i, top + 5, level); }
  for (int j = 1; j < 5; j++) { gfx::pixel(x, top + j, level); gfx::pixel(x + 10, top + j, level); }
  gfx::fill(x + 11, top + 2, 2, 2, level);
  int w = (pct * 9 + 50) / 100;
  if (w > 0) gfx::fill(x + 1, top + 1, w, 4, level);
}
// Right-aligned at `right`; returns the room it takes (with a gap), 0 without a battery.
static int battery(int right, int top, int pct, bool charging, uint32_t ms, uint8_t level) {
  int w = batteryWidth(pct, charging);
  if (!w) return 0;
  batteryAt(right - w, top, pct, charging, ms, level);
  return w + 3;
}

void nowPlaying(const Now &n, uint32_t ms) {
  gfx::clear();
  // meta line
  int bw = battery(GFX_W - 1, 1, n.battery, n.charging, ms, 15);
  int wR = gfx::textWidth(F_META, n.metaR);
  gfx::text(F_META, GFX_W - bw - wR, 7, n.metaR, 15);
  gfx::text(F_META, 0, 7, n.metaL, 15, 0, GFX_W - bw - wR - (wR ? 6 : 0));

  uint32_t t = ms - n.since;
  Seg title[] = {{n.title, 15}};
  line(F_TITLE, 22, 10, 26, title, 1, t, n.speed);
  bool album = *n.album && *n.artist;
  Seg sub[] = {{*n.artist ? n.artist : n.album, 15}};
  line(F_SUB, album ? 35 : 39, album ? 26 : 30, album ? 38 : 42, sub, 1, t, n.speed);
  if (album) {
    Seg alb[] = {{n.album, 15}};
    line(F_META, 47, 39, 50, alb, 1, t, n.speed);
  }

  if (n.dots || n.volume >= 0) dotRow(n, ms);
}

// With headlines the clock moves up and they glide along the bottom without a pause.
void clock(const Clock &c, uint32_t ms) {
  gfx::clear();
  bool news = c.news && *c.news;
  {   // the battery stays whole in a corner while the rest roams (burn-in care)
    int w = batteryWidth(c.battery, c.charging), sx = gfx::shiftX, sy = gfx::shiftY;
    uint8_t k = news ? (c.corner & 1) : (c.corner & 3);   // the ticker owns the bottom
    gfx::shiftX = gfx::shiftY = 0;
    batteryAt(k & 1 ? GFX_W - 2 - w : 2, k & 2 ? GFX_H - 8 : 2, c.battery, c.charging, ms, 15);
    gfx::shiftX = sx; gfx::shiftY = sy;
  }
  int w = gfx::textWidth(F_CLOCK, c.time);
  gfx::text(F_CLOCK, (GFX_W - w) / 2, news ? 27 : 33, c.time, 15);
  char line[96];
  if (*c.note) snprintf(line, sizeof line, "%s  \xC2\xB7  %s", c.date, c.note);
  else snprintf(line, sizeof line, "%s", c.date);
  w = gfx::textWidth(F_META, line);
  if (w > GFX_W) {   // the note does not fit beside the date: the date alone
    snprintf(line, sizeof line, "%s", c.date);
    w = gfx::textWidth(F_META, line);
  }
  gfx::text(F_META, (GFX_W - w) / 2, news ? 41 : 50, line, 15);
  if (!news && *c.note && strcmp(line, c.date) == 0) {
    w = gfx::textWidth(F_META, c.note);
    gfx::text(F_META, (GFX_W - w) / 2, 61, c.note, 15);
  }
  if (!news) return;
  static const int pxs[] = {12, 20, 32};
  int nw = gfx::textWidth(F_META, c.news) + GAP;
  int off = (int)((uint64_t)ms * pxs[c.speed >= 3 ? 1 : c.speed] / 1000 % nw);   // the ticker always glides
  for (int x = -off; x < GFX_W; x += nw) gfx::text(F_META, x, 60, c.news, 15);
  gfx::fadeEdges(0, GFX_W, 50, 64, 8, 8);
}

void miniClock(const char *time, int x, int y) {
  gfx::clear();
  gfx::text(F_META, x, y, time, 15);
}

static void qrBox(const char *payload) {
  static uint8_t buf[256];
  QRCode qr;
  // The library does not report data that is too long for a version (it silently makes
  // a broken code), so pick the version from the byte capacity at ECC level L.
  static const int cap[] = {0, 17, 32, 53, 78, 106};
  int len = strlen(payload), v = 1;
  while (v <= 5 && len > cap[v]) v++;
  if (v > 5 || qrcode_initText(&qr, buf, v, ECC_LOW, payload) != 0) return;
  int scale = (GFX_H - 4) / qr.size;               // 2 px per module up to version 3
  int side = qr.size * scale + 4;                  // 2 px light border
  int x0 = GFX_W - side, y0 = (GFX_H - side) / 2;
  gfx::fill(x0, y0, side, side, 15);
  for (int y = 0; y < qr.size; y++)
    for (int x = 0; x < qr.size; x++)
      if (qrcode_getModule(&qr, x, y)) {
        int px = x0 + 2 + x * scale, py = y0 + 2 + y * scale;
        for (int j = 0; j < scale; j++)
          for (int i = 0; i < scale; i++) {
            // the light square is drawn first; dark modules punch holes in it
            gfx::unset(px + i, py + j);
          }
      }
}

// Draws s word-wrapped (breaks after a space or a hyphen) into [0, right); returns the next baseline.
static int wrap(const Font &f, const char *s, int base, int step, int right, int maxLines) {
  char buf[96];
  while (*s && maxLines-- > 0) {
    int n = (int)strlen(s), take = n;
    for (;;) {
      memcpy(buf, s, take); buf[take] = 0;
      if (gfx::textWidth(f, buf) <= right || take <= 1) break;
      int k = take - 1;
      while (k > 0 && s[k - 1] != ' ' && s[k - 1] != '-') k--;
      if (k > 0) take = k;
      else {   // one long word: cut it where it fits (on a UTF-8 boundary)
        take--;
        while (take > 1 && (s[take] & 0xC0) == 0x80) take--;
      }
    }
    memcpy(buf, s, take); buf[take] = 0;
    while (take && buf[take - 1] == ' ') buf[--take] = 0;
    gfx::text(f, 0, base, buf, 15, 0, right);
    s += strlen(buf);
    while (*s == ' ') s++;
    base += step;
  }
  return base;
}

void message(const char *title, const char *line1, const char *line2, const char *qr, uint32_t ms) {
  gfx::clear();
  (void)ms;
  if (qr && *qr) {   // QR on the right (2 px per module), the text wrapped into the left half
    qrBox(qr);
    int right = GFX_W - 64;
    int y = wrap(F_SUB, title, 10, 11, right, 1) + 1;
    if (line1) y = wrap(F_META, line1, y, 10, right, 3);
    if (line2) wrap(F_META, line2, y, 10, right, 2);
    return;
  }
  // small lifted-dot mark before the title, like the logo
  gfx::dot(2, 2, 15);
  for (int i = 1; i < 4; i++) gfx::pixel(2 + i * 4, 6, 15);
  gfx::text(F_SUB, 0, 22, title, 15);
  if (line1) gfx::text(F_META, 0, 38, line1, 15);
  if (line2) gfx::text(F_META, 0, 51, line2, 15);
}

void info(const char *title, const char *l1, const char *l2, const char *l3) {
  gfx::clear();
  gfx::text(F_SUB, 0, 11, title, 15);
  const char *l[3] = {l1, l2, l3};
  for (int i = 0; i < 3; i++) if (l[i]) gfx::text(F_META, 0, 28 + i * 13, l[i], 15);
}

void logo(uint32_t ms, const char *version) {
  gfx::clear();
  // 7 dots, the 5th lifted out of the row: the Track Fly mark
  const float pitch = 10, cx0 = GFX_W / 2 - 3 * pitch, cy = 28;
  float rise = ms > 900 ? 8 : 8.0f * ms / 900;     // the dot lifts once at power on
  for (int i = 0; i < 7; i++) {
    if (i == 4) disc(cx0 + i * pitch, cy - rise, 3.2f, 15);
    else disc(cx0 + i * pitch, cy, 1.6f, 15);       // the row: small dots, the lifted one big
  }
  const char *name = "TRACK FLY";
  int w = gfx::textWidth(F_META, name);
  gfx::text(F_META, (GFX_W - w) / 2, 48, name, 15);
  if (version && *version) {
    int vw = gfx::textWidth(F_META, version);
    gfx::text(F_META, (GFX_W - vw) / 2, 60, version, 15);
  }
}

// ---------- paused / new track: only the title and the artist, big ----------
static void bigLines(const Now &n, uint32_t ms, bool mark) {
  gfx::clear();
  battery(GFX_W - 1, 1, n.battery, n.charging, ms, 15);
  int x0 = 0;
  if (mark) {   // a big pause mark beside the two lines
    gfx::fill(1, 17, 4, 28, 15);
    gfx::fill(8, 17, 4, 28, 15);
    x0 = 17;
  }
  uint32_t t = ms - n.since;
  Seg title[] = {{n.title, 15}};
  line(F_TITLE, 28, 16, 32, title, 1, t, n.speed, x0);
  Seg sub[] = {{n.artist, 15}};
  line(F_SUB, 44, 33, 47, sub, 1, t, n.speed, x0);
}
void paused(const Now &n, uint32_t ms) { bigLines(n, ms, true); }
void newTrack(const Now &n, uint32_t ms) { bigLines(n, ms, false); }

// ---------- full-screen card ----------
static void tri(int x, int cy, int w, int h, bool right, uint8_t level) {   // solid triangle
  for (int i = 0; i < w; i++) {
    int k = right ? i : w - 1 - i;
    int half = (h / 2) * (w - k) / w;
    gfx::fill(x + i, cy - half, 1, 2 * half + 1, level);
  }
}

static void icon(uint8_t ic, int cx, int cy, int pct) {
  const uint8_t L = 13;
  switch (ic) {
    case IC_PLAY:  tri(cx - 9, cy, 20, 24, true, L); break;
    case IC_PAUSE: gfx::fill(cx - 9, cy - 12, 6, 25, L); gfx::fill(cx + 3, cy - 12, 6, 25, L); break;
    case IC_PREV:  gfx::fill(cx - 13, cy - 10, 3, 21, L); tri(cx - 10, cy, 11, 20, false, L); tri(cx + 1, cy, 11, 20, false, L); break;
    case IC_NEXT:  tri(cx - 12, cy, 11, 20, true, L); tri(cx - 1, cy, 11, 20, true, L); gfx::fill(cx + 10, cy - 10, 3, 21, L); break;
    case IC_VOLUME:
      gfx::fill(cx - 12, cy - 4, 6, 9, L); tri(cx - 7, cy, 9, 22, false, L);
      gfx::fill(cx + 5, cy - 3, 2, 7, L - 4); gfx::fill(cx + 10, cy - 7, 2, 15, L - 6); break;
    case IC_BRIGHT:
      disc(cx, cy, 5.5f, L);
      for (int a = 0; a < 8; a++) {
        static const float dx[8] = {1, .707f, 0, -.707f, -1, -.707f, 0, .707f}, dy[8] = {0, .707f, 1, .707f, 0, -.707f, -1, -.707f};
        disc(cx + dx[a] * 10.5f, cy + dy[a] * 10.5f, 1.6f, L);
      }
      break;
    case IC_ZONE:      // the Track Fly mark: three dots, the middle one lifted
      disc(cx - 9, cy + 4, 3, 7); disc(cx, cy - 5, 3.4f, 15); disc(cx + 9, cy + 4, 3, 7); break;
    case IC_BATTERY: {
      int x = cx - 14, y = cy - 8;
      gfx::fill(x, y, 26, 2, L); gfx::fill(x, y + 15, 26, 2, L);
      gfx::fill(x, y, 2, 17, L); gfx::fill(x + 24, y, 2, 17, L); gfx::fill(x + 26, y + 5, 3, 7, L);
      int w = pct < 0 ? 0 : (pct * 20 + 50) / 100;
      if (w > 0) gfx::fill(x + 3, y + 3, w, 11, pct <= 15 ? 15 : 10);
      break;
    }
    case IC_PLUG: {
      static const char *B[13] = {"......###", ".....###.", "....###..", "...###...", "..#######",
                                  ".#######.", "....###..", "...###...", "..###....", ".###.....",
                                  "###......", "##.......", "#........"};
      for (int j = 0; j < 13; j++) for (int i = 0; i < 9; i++)
        if (B[j][i] == '#') gfx::fill(cx - 9 + i * 2, cy - 13 + j * 2, 2, 2, L);
      break;
    }
    case IC_WARN: gfx::fill(cx - 3, cy - 13, 6, 18, 15); gfx::fill(cx - 3, cy + 8, 6, 6, 15); break;
    case IC_MOON:
      for (int y = cy - 13; y <= cy + 13; y++)
        for (int x = cx - 13; x <= cx + 13; x++) {
          float a = (x - cx) * (x - cx) + (y - cy) * (y - cy), b = (x - cx - 7) * (x - cx - 7) + (y - cy + 4) * (y - cy + 4);
          if (a <= 144 && b > 110) gfx::pixel(x, y, L);
        }
      break;
  }
}

void card(const Card &c, uint32_t ms) {
  (void)ms;
  gfx::clear();
  int x0 = 2;
  if (c.icon) {
    icon(c.icon, 16, c.bar >= 0 ? 26 : 32, c.battery);
    x0 = 36;
  }
  int avail = GFX_W - x0 - 4;
  bool bar = c.bar >= 0;
  if (c.head && *c.head) gfx::text(F_META, x0, bar ? 12 : 18, c.head, 15, x0, GFX_W);
  const Font *f = &F_TITLE;
  if (gfx::textWidth(*f, c.big) > avail) f = &F_SUB;
  if (gfx::textWidth(*f, c.big) > avail) f = &F_META;
  int base = bar ? 34 : 40;
  gfx::text(*f, x0, base, c.big, 15, x0, GFX_W);
  if (gfx::textWidth(*f, c.big) > avail) gfx::fadeEdges(x0, GFX_W, base - 16, base + 5, 0, 8);
  if (bar) {
    int n = (GFX_W - x0 - 2) / PITCH, lit = (c.bar * n + 50) / 100;
    for (int i = 0; i < n; i++) gfx::dot(x0 + 1 + i * PITCH, 52, i < lit ? 14 : 2);
  }
}

void status(const Row *rows, int n) {
  gfx::clear();
  int lw = 0;
  for (int i = 0; i < n; i++) { int w = gfx::textWidth(F_META, rows[i].label); if (w > lw) lw = w; }
  lw += 6;
  for (int i = 0; i < n && i < 5; i++) {
    int base = 9 + i * 13;
    int vw = gfx::textWidth(F_META, rows[i].value), rw = gfx::textWidth(F_META, rows[i].right);
    if (lw + vw + rw + 6 > GFX_W) rw = 0;   // no room for the note
    gfx::text(F_META, 0, base, rows[i].label, 15);
    int vx = lw + gfx::text(F_META, lw, base, rows[i].value, 15, lw, GFX_W - (rw ? rw + 6 : 0));
    if (rows[i].bolt) bolt(vx + 3, base - 7, 15);
    if (rw) gfx::text(F_META, GFX_W - rw, base, rows[i].right, 15);
    // label column dimmed by dithering would blur 9 px text: a thin rule instead
  }
  for (int y = 0; y < GFX_H; y += 2) gfx::pixel(lw - 4, y, 15);
}

void progress(const char *head, int pct) {
  gfx::clear();
  int hw = gfx::textWidth(F_META, head);
  gfx::text(F_META, (GFX_W - hw) / 2, 10, head, 15);
  char big[16];
  if (pct >= 0) snprintf(big, sizeof big, "%d %%", pct); else snprintf(big, sizeof big, "Starting");
  int bw = gfx::textWidth(F_TITLE, big);
  gfx::text(F_TITLE, (GFX_W - bw) / 2, 36, big, 15);
  int n = DOTS, lit = pct < 0 ? 0 : (pct * n + 50) / 100;
  for (int i = 0; i < n; i++) gfx::dot(DOT_X0 + i * PITCH, 54, i < lit ? 14 : 2);
}

void toast(const char *s) {
  int w = gfx::textWidth(F_META, s);
  if (w > GFX_W - 4) w = GFX_W - 4;
  int x = (GFX_W - w) / 2;
  // clear a band, a rule above it, and the text in it
  for (int y = 50; y < 64; y++)
    for (int i = x - 3; i < x + w + 3; i++) gfx::unset(i, y);
  for (int i = x - 3; i < x + w + 3; i++) gfx::pixel(i, 50, 15);
  gfx::text(F_META, x, 61, s, 15, x, x + w);
}

}  // namespace screens
