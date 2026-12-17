// Screen layouts, 320x240 landscape (the CYD lying in its box). Visual language of the
// Track Fly icon: a row of LED dots on a dark ground, one orange dot lifted out of the line.
//
//   ┌──────────────────────────────────────┐
//   │ ┌────────────┐  ROON · KITCHEN · 3/12 │  meta line
//   │ │            │  Title, big,           │  wraps over up to 3 lines
//   │ │   cover    │  in bold               │  (smaller bold when longer)
//   │ │  160x160   │  Artist                │
//   │ │            │  Album                 │
//   │ └────────────┘                        │
//   │  ●●●●●●●●●●●●●●○○○○○○○○○○○○○○○○○○○    │  29 dots: played lit, playhead lifted (orange)
//   │  1:23           21:47            4:05 │  elapsed · time of day · length
//   └──────────────────────────────────────┘
#include "screens.h"
#include "gfx.h"
#include "fonts.h"
#include "tf_qrcode.h"
#include <string.h>
#include <stdio.h>

namespace screens {

Pal P;
static const uint32_t PALETTES[4][5] = {
  {0x0E0E0F, 0xF2EFEA, 0x8E8B86, 0x343437, 0xFF5A1F},   // Track Fly
  {0x000000, 0x3CFF7A, 0x1F9A4B, 0x0C3519, 0xC6FFD2},   // green phosphor
  {0x000000, 0xFFB000, 0xA86C00, 0x3A2500, 0xFFE3A0},   // amber phosphor
  {0x000000, 0xE4E4E4, 0x7A7A7A, 0x242424, 0xFFFFFF},   // white
};
void setPalette(uint8_t m) {
  if (m > 3) m = 0;
  const uint32_t *p = PALETTES[m];
  P = Pal{gfx::rgb(p[0]), gfx::rgb(p[1]), gfx::rgb(p[2]), gfx::rgb(p[3]), gfx::rgb(p[4])};
}
static struct PalInit { PalInit() { setPalette(0); } } palInit;

static const char *ELL = "\xE2\x80\xA6";
static const int MARGIN = 12;

// ---------- text helpers ----------
static void centered(const Font &f, int baseline, const char *s, uint16_t c) {
  gfx::text(f, (GFX_W - gfx::textWidth(f, s)) / 2, baseline, s, c);
}

// One line, cut with an ellipsis when it does not fit in w.
static void fitted(const Font &f, int x, int baseline, const char *s, uint16_t c, int w, bool center = false) {
  int tw = gfx::textWidth(f, s);
  if (tw <= w) { gfx::text(f, center ? x + (w - tw) / 2 : x, baseline, s, c); return; }
  int ew = gfx::textWidth(f, ELL);
  int n = gfx::fitBytes(f, s, w - ew, false);
  char buf[160];
  if (n > (int)sizeof buf - 4) n = sizeof buf - 4;
  memcpy(buf, s, n);
  while (n && buf[n - 1] == ' ') n--;
  memcpy(buf + n, ELL, 4);
  gfx::text(f, x, baseline, buf, c);
}

// Wrapped over up to maxLines lines; the last one ends with an ellipsis if needed.
// Returns the number of lines used.
static int wrapped(const Font &f, int x, int baseline, int step, const char *s, uint16_t c, int w, int maxLines) {
  int lines = 0;
  while (*s && lines < maxLines) {
    while (*s == ' ') s++;
    if (!*s) break;
    if (lines == maxLines - 1) { fitted(f, x, baseline + lines * step, s, c, w); return lines + 1; }
    int n = gfx::fitBytes(f, s, w, true);
    if (n <= 0) n = 1;
    char buf[160];
    int m = n < (int)sizeof buf - 1 ? n : (int)sizeof buf - 1;
    memcpy(buf, s, m); buf[m] = 0;
    gfx::text(f, x, baseline + lines * step, buf, c);
    s += n;
    lines++;
  }
  return lines;
}

// Marquee: hold at the start, glide left, wrap round. speed 3 = no scrolling (ellipsis).
static const uint32_t HOLD = 2600;
static const int GAP = 48;
static void marquee(const Font &f, int x0, int x1, int baseline, const char *s, uint16_t c, uint32_t t, uint8_t speed) {
  int w = gfx::textWidth(f, s), avail = x1 - x0;
  if (w <= avail) { gfx::text(f, x0, baseline, s, c); return; }
  if (speed >= 3) { fitted(f, x0, baseline, s, c, avail); return; }
  static const int pxs[] = {20, 34, 54};
  uint32_t travel = (uint32_t)(w + GAP) * 1000 / pxs[speed];
  uint32_t ph = t % (HOLD + travel);
  int off = ph < HOLD ? 0 : (int)((uint64_t)(ph - HOLD) * (w + GAP) / travel);
  for (int copy = 0; copy < 2; copy++)
    gfx::text(f, x0 - off + copy * (w + GAP), baseline, s, c, x0, x1);
  gfx::fadeEdges(x0, x1, baseline - f.ascent, baseline + f.lineH - f.ascent, off ? 12 : 0, 16, P.bg);
}

// ---------- dots ----------
static const int ROW_DOTS = 29, ROW_PITCH = 10, ROW_X0 = 20, ROW_Y = 200;
static const int COL_X = 182, COL_R = GFX_W - MARGIN;   // text column right of the cover

static void dotRow(const Now &n, uint32_t ms) {
  if (!gfx::rowsVisible(ROW_Y - 12, ROW_Y + 6)) return;
  int head = -1;
  if (n.progress >= 0) head = (int)(n.progress * (ROW_DOTS - 1) + 0.5f);
  else head = (int)((ms / 700) % ROW_DOTS);          // a stream: the lifted dot drifts along
  for (int i = 0; i < ROW_DOTS; i++) {
    int x = ROW_X0 + i * ROW_PITCH;
    if (i == head) continue;
    bool lit = n.progress >= 0 && i < head;
    gfx::dot(x, ROW_Y, 2, lit ? P.tx : P.slot);
  }
  int x = ROW_X0 + head * ROW_PITCH;
  if (n.playing) gfx::dot(x, ROW_Y - 7, 3, P.acc);   // lifted out of the row
  else gfx::ring(x, ROW_Y, 3, 1, P.acc);             // paused: back in the row, as a ring
}

static void dotIcon(const char *const *rows, int nrows, int cx, int cy, int pitch, int r, uint16_t c) {
  int cols = strlen(rows[0]);
  int x0 = cx - (cols - 1) * pitch / 2, y0 = cy - (nrows - 1) * pitch / 2;
  for (int j = 0; j < nrows; j++)
    for (int i = 0; i < cols; i++)
      if (rows[j][i] == '#') gfx::dot(x0 + i * pitch, y0 + j * pitch, r, c);
}
static const char *const I_PLAY[]  = {"#   ", "##  ", "### ", "####", "### ", "##  ", "#   "};
static const char *const I_PAUSE[] = {"## ##", "## ##", "## ##", "## ##", "## ##", "## ##", "## ##"};
static const char *const I_NEXT[]  = {"#   #", "##  #", "### #", "#####", "### #", "##  #", "#   #"};
static const char *const I_PREV[]  = {"#   #", "#  ##", "# ###", "#####", "# ###", "#  ##", "#   #"};
static const char *const I_VOL[]   = {"   # ", "  ## ", "#### ", "#####", "#### ", "  ## ", "   # "};
static const char *const I_SUN[]   = {"# # #", " ### ", "#####", " ### ", "# # #"};
static const char *const I_ZONE[]  = {"#####", "#   #", "# # #", "#   #", "#####"};
static const char *const I_WARN[]  = {"  #  ", "  #  ", "  #  ", "  #  ", "     ", "  #  "};
static const char *const I_MOON[]  = {" ### ", "##   ", "##   ", "##   ", " ### "};

static void icon(uint8_t ic, int cx, int cy, int pitch, int r, uint16_t c) {
  switch (ic) {
    case IC_PREV:   dotIcon(I_PREV, 7, cx, cy, pitch, r, c); break;
    case IC_PLAY:   dotIcon(I_PLAY, 7, cx, cy, pitch, r, c); break;
    case IC_PAUSE:  dotIcon(I_PAUSE, 7, cx, cy, pitch, r, c); break;
    case IC_NEXT:   dotIcon(I_NEXT, 7, cx, cy, pitch, r, c); break;
    case IC_VOLUME: dotIcon(I_VOL, 7, cx, cy, pitch, r, c); break;
    case IC_BRIGHT: dotIcon(I_SUN, 5, cx, cy, pitch, r, c); break;
    case IC_ZONE:   dotIcon(I_ZONE, 5, cx, cy, pitch, r, c); break;
    case IC_WARN:   dotIcon(I_WARN, 6, cx, cy, pitch, r, c); break;
    case IC_MOON:   dotIcon(I_MOON, 5, cx, cy, pitch, r, c); break;
    default: break;
  }
}

// The Track Fly mark: a row of dots centred on cx, one orange and lifted by `lift` px.
static void mark(int cx, int cy, int pitch, int r, int lift) {
  const int N = 7, LIFTED = 4;
  int x0 = cx - (N - 1) * pitch / 2;
  for (int i = 0; i < N; i++)
    if (i != LIFTED) gfx::dot(x0 + i * pitch, cy, r, P.slot);
  gfx::dot(x0 + LIFTED * pitch, cy - lift, r, P.acc);
}
static void mark(int cy, int pitch, int r, int lift) { mark(GFX_W / 2, cy, pitch, r, lift); }

// Lines a text needs when wrapped into w px (up to max + 1, to tell "too long").
static int linesFor(const Font &f, const char *s, int w, int max) {
  int lines = 0;
  while (*s && lines <= max) {
    while (*s == ' ') s++;
    if (!*s) break;
    int n = gfx::fitBytes(f, s, w, true);
    if (n <= 0) n = 1;
    s += n;
    lines++;
  }
  return lines;
}

// Widest single word of s in font f (a word wider than the column gets cut mid-word).
static int widestWord(const Font &f, const char *s) {
  int best = 0;
  char w[64];
  while (*s) {
    while (*s == ' ') s++;
    int n = 0;
    while (s[n] && s[n] != ' ') n++;
    int m = n < 63 ? n : 63;
    memcpy(w, s, m); w[m] = 0;
    int px = gfx::textWidth(f, w);
    if (px > best) best = px;
    s += n;
  }
  return best;
}

// The meta line ("ROON · KITCHEN · 3/12") over up to two lines, broken only between its
// " · " parts. Returns the lines used.
static int metaLines(const char *s, int x, int baseline, int w, uint16_t c) {
  if (gfx::textWidth(F_META, s) <= w) { gfx::text(F_META, x, baseline, s, c); return 1; }
  static const char *SEP = " \xC2\xB7 ";
  const char *best = nullptr;                          // the last separator that keeps line 1 in w
  for (const char *p = strstr(s, SEP); p; p = strstr(p + 1, SEP)) {
    char b[96]; int n = p - s < 95 ? p - s : 95;
    memcpy(b, s, n); b[n] = 0;
    if (gfx::textWidth(F_META, b) > w) break;
    best = p;
  }
  if (!best) { fitted(F_META, x, baseline, s, c, w); return 1; }
  char b[96]; int n = best - s < 95 ? best - s : 95;
  memcpy(b, s, n); b[n] = 0;
  gfx::text(F_META, x, baseline, b, c);
  fitted(F_META, x, baseline + 16, best + strlen(SEP), c, w);
  return 2;
}

// ---------- now playing ----------
static void cover(const Now &n) {
  if (!gfx::rowsVisible(ART_Y, ART_Y + ART)) return;
  if (n.artPx) gfx::image(ART_X, ART_Y, ART, ART, n.artPx, n.playing ? 255 : 110);
  else {
    gfx::roundRect(ART_X, ART_Y, ART, ART, 6, P.slot);
    // no cover (yet): the mark, small, in the middle
    int x0 = ART_X + ART / 2 - 3 * 12;
    for (int i = 0; i < 7; i++) if (i != 4) gfx::dot(x0 + i * 12, ART_Y + ART / 2 + 4, 3, P.dim);
    gfx::dot(x0 + 48, ART_Y + ART / 2 - 4, 3, P.acc);
  }
  if (!n.playing) {   // pause mark over the dimmed cover
    int cx = ART_X + ART / 2, cy = ART_Y + ART / 2;
    gfx::roundRect(cx - 18, cy - 24, 13, 48, 3, P.tx);
    gfx::roundRect(cx + 5, cy - 24, 13, 48, 3, P.tx);
  }
}

static void bottomRows(const Now &n, uint32_t ms) {
  if (n.dots) dotRow(n, ms);
  if (gfx::rowsVisible(214, 236)) {
    gfx::text(F_SUB, MARGIN + 4, 230, n.elapsed, P.dim);
    gfx::text(F_SUB, GFX_W - MARGIN - 4 - gfx::textWidth(F_SUB, n.total), 230, n.total, P.dim);
    if (*n.clock) centered(F_SUB, 230, n.clock, P.tx);
  }
}

// Title, artist and album stacked in a column [x, x + w), from the first baseline y,
// down to yMax. The title takes the big bold font if it fits in two lines, otherwise a
// smaller bold one over up to three; long ones end with an ellipsis.
static void textStack(const Now &n, int x, int w, int y, int yMax) {
  const Font *tf = &F_TITLE; int step = 29, maxL = 2;
  if (linesFor(F_TITLE, n.title, w, 2) > 2 || widestWord(F_TITLE, n.title) > w) { tf = &F_HEAD; step = 24; maxL = 3; }
  int artistL = *n.artist ? (linesFor(F_SUB, n.artist, w, 2) > 1 ? 2 : 1) : 0;
  int albumL = *n.album ? 1 : 0;
  // keep room for the artist and album: give up title lines first if it would not fit
  while (maxL > 1 && y + (maxL - 1) * step + 8 + (artistL + albumL) * 22 > yMax) maxL--;
  int l = wrapped(*tf, x, y, step, n.title, P.tx, w, maxL);
  y += (l - 1) * step + 28;
  if (artistL) {
    if (y + (artistL - 1) * 22 + (albumL ? 22 : 0) > yMax) artistL = 1;
    l = wrapped(F_SUB, x, y, 22, n.artist, P.tx, w, artistL);
    y += l * 22;
  }
  if (albumL && y <= yMax) {
    int al = (y + 22 <= yMax && linesFor(F_SUB, n.album, w, 2) > 1) ? 2 : 1;
    wrapped(F_SUB, x, y, 22, n.album, P.dim, w, al);
  }
}

void nowPlaying(const Now &n, uint32_t ms) {
  gfx::clear(P.bg);
  (void)n.since; (void)n.speed;
  if (n.art) {
    cover(n);
    if (n.lower && gfx::rowsVisible(0, 180)) {
      int ml = metaLines(n.metaL, COL_X, 22, COL_R - COL_X, n.playing ? P.dim : P.acc);
      textStack(n, COL_X, COL_R - COL_X, ml > 1 ? 70 : 56, 172);
    }
  } else if (gfx::rowsVisible(0, 184)) {
    // No cover: the whole width for the words.
    fitted(F_META, MARGIN + 4, 22, n.metaL, n.playing ? P.dim : P.acc, GFX_W - 2 * MARGIN - 8);
    if (n.lower) textStack(n, MARGIN + 4, GFX_W - 2 * MARGIN - 8, 60, 172);
  }
  bottomRows(n, ms);
}

// ---------- clock ----------
void clock(const Clock &c, uint32_t ms) {
  gfx::clear(P.bg);
  if (gfx::rowsVisible(20, 50)) mark(38, 14, 3, 7);
  if (gfx::rowsVisible(60, 150)) centered(F_CLOCK, 140, c.time, P.tx);
  if (gfx::rowsVisible(150, 182)) centered(F_SUB, 176, c.date, P.dim);
  if (!c.lower) return;
  if (*c.note && gfx::rowsVisible(184, 206)) fitted(F_META, MARGIN, 200, c.note, P.acc, GFX_W - 2 * MARGIN, true);
  if (*c.news && gfx::rowsVisible(208, 240)) {
    // continuous glide, no hold
    int w = gfx::textWidth(F_SUB, c.news);
    static const int pxs[] = {24, 40, 64};
    int px = pxs[c.speed >= 3 ? 1 : c.speed];
    int span = w + GAP;
    int off = (int)((uint64_t)ms * px / 1000 % span);
    for (int copy = 0; copy < 2 + GFX_W / span; copy++)
      gfx::text(F_SUB, GFX_W - off + copy * span - GFX_W, 228, c.news, P.dim, 0, GFX_W);
    gfx::fadeEdges(0, GFX_W, 210, 236, 24, 24, P.bg);
  }
}

// ---------- control panel (right column) ----------
static const int P_ROW1 = 30, P_BTN = 86;
static const int V_DOTS = 12, V_PITCH = 10, V_X0 = PANEL_X + 14;
static const int BX[3] = {PANEL_X + 26, PANEL_X + 71, PANEL_X + 116};

static void panelBase() {
  gfx::fill(PANEL_X - 6, 0, GFX_W - PANEL_X + 6, PANEL_B, P.bg);
  gfx::fill(PANEL_X - 4, 10, 1, PANEL_B - 20, P.slot);
}

void controls(const Panel &p, uint32_t ms) {
  (void)ms;
  if (!gfx::rowsVisible(0, PANEL_B)) return;
  panelBase();
  // < target >
  if (p.lit == 4) gfx::dot(PANEL_X + 10, P_ROW1 - 6, 13, P.slot);
  if (p.lit == 5) gfx::dot(GFX_W - 12, P_ROW1 - 6, 13, P.slot);
  gfx::text(F_SUB, PANEL_X + 5, P_ROW1, "<", P.acc);
  gfx::text(F_SUB, GFX_W - 17, P_ROW1, ">", P.acc);
  fitted(F_META, PANEL_X + 22, P_ROW1 - 2, p.target, P.tx, GFX_W - PANEL_X - 44, true);
  // previous | play-pause | next
  for (int i = 0; i < 3; i++)
    if (p.lit == i + 1) gfx::roundRect(BX[i] - 21, P_BTN - 25, 42, 50, 8, P.slot);
  icon(IC_PREV, BX[0], P_BTN, 5, 2, P.tx);
  icon(p.playing ? IC_PAUSE : IC_PLAY, BX[1], P_BTN, 5, 2, P.acc);
  icon(IC_NEXT, BX[2], P_BTN, 5, 2, P.tx);
  // volume
  if (p.volume < 0) { fitted(F_META, PANEL_X, VOL_Y + 4, "NO VOLUME", P.dim, GFX_W - PANEL_X, true); return; }
  char b[16]; snprintf(b, sizeof b, "VOLUME %d", p.volume);
  fitted(F_META, PANEL_X, VOL_Y - 16, b, P.dim, GFX_W - PANEL_X, true);
  int lit = (p.volume * V_DOTS + 50) / 100;
  for (int i = 0; i < V_DOTS; i++) gfx::dot(V_X0 + i * V_PITCH, VOL_Y, 3, i < lit ? P.tx : P.slot);
}

int panelHit(int x, int y, int *vol) {
  if (x < PANEL_X - 6 || y >= PANEL_B) return 0;
  if (y < 52) return x < PANEL_X + 40 ? 4 : x > GFX_W - 40 ? 5 : 0;
  if (y < 124) return x < PANEL_X + 48 ? 1 : x < PANEL_X + 94 ? 2 : 3;
  int v = (x - V_X0 + V_PITCH / 2) * 100 / (V_DOTS * V_PITCH);
  if (vol) *vol = v < 0 ? 0 : v > 100 ? 100 : v;
  return 6;
}

// ---------- card (key / touch feedback), over the right column ----------
void card(const Card &c, uint32_t ms) {
  (void)ms;
  if (!gfx::rowsVisible(0, PANEL_B)) return;
  panelBase();
  int cx = PANEL_X + (GFX_W - PANEL_X) / 2, w = GFX_W - PANEL_X - 8;
  if (c.icon) icon(c.icon, cx, 52, 6, 2, P.acc);
  int y = c.icon ? 108 : 70;
  if (*c.head) { fitted(F_META, PANEL_X + 4, y, c.head, P.dim, w, true); y += 32; }
  if (gfx::textWidth(F_TITLE, c.big) <= w) fitted(F_TITLE, PANEL_X + 4, y, c.big, P.tx, w, true);
  else wrapped(F_SUB, PANEL_X + 4, y - 6, 22, c.big, P.tx, w, 2);
  if (c.bar >= 0) {
    int lit = (c.bar * V_DOTS + 50) / 100;
    for (int i = 0; i < V_DOTS; i++) gfx::dot(V_X0 + i * V_PITCH, 166, 3, i < lit ? P.tx : P.slot);
  }
}

// ---------- messages ----------
static void qrBox(const char *payload, int cx, int cy) {
  static uint8_t buf[256];
  static char last[110] = "";
  static QRCode qr;
  static bool ok = false;
  if (strncmp(last, payload, sizeof last - 1)) {        // build once, not once per band
    strncpy(last, payload, sizeof last - 1);
    static const int cap[] = {0, 17, 32, 53, 78, 106};
    int len = strlen(payload), v = 1;
    while (v <= 5 && len > cap[v]) v++;
    ok = v <= 5 && qrcode_initText(&qr, buf, v, ECC_LOW, payload) == 0;
  }
  if (!ok) return;
  int scale = 128 / qr.size; if (scale < 2) scale = 2;
  int side = qr.size * scale + 12;
  int x0 = cx - side / 2, y0 = cy - side / 2;
  if (!gfx::rowsVisible(y0, y0 + side)) return;
  gfx::roundRect(x0, y0, side, side, 6, gfx::rgb(0xFFFFFF));
  for (int y = 0; y < qr.size; y++)
    for (int x = 0; x < qr.size; x++)
      if (qrcode_getModule(&qr, x, y)) gfx::fill(x0 + 6 + x * scale, y0 + 6 + y * scale, scale, scale, 0);
}

void message(const char *title, const char *line1, const char *line2, const char *qr, uint32_t ms) {
  gfx::clear(P.bg);
  int lift = (ms / 900) % 2 ? 6 : 2;
  if (qr && *qr) {
    // QR on the left, the words on the right
    qrBox(qr, 80, 120);
    int x = 160, w = GFX_W - x - MARGIN;
    int l = wrapped(F_TITLE, x, 62, 29, title, P.tx, w, 2);
    int y = 62 + l * 29 + 10;
    l = wrapped(F_SUB, x, y, 22, line1, P.tx, w, 3);
    y += l * 22 + 4;
    wrapped(F_SUB, x, y, 22, line2, P.dim, w, 2);
    mark(x + w / 2, 206, 12, 2, lift);
    return;
  }
  mark(60, 14, 3, lift + 2);
  fitted(F_TITLE, MARGIN, 120, title, P.tx, GFX_W - 2 * MARGIN, true);
  fitted(F_SUB, MARGIN, 156, line1, P.tx, GFX_W - 2 * MARGIN, true);
  fitted(F_SUB, MARGIN, 182, line2, P.dim, GFX_W - 2 * MARGIN, true);
}

void logo(uint32_t ms, const char *version) {
  gfx::clear(P.bg);
  int lift = ms < 300 ? 0 : ms > 900 ? 14 : (int)((ms - 300) * 14 / 600);
  mark(100, 18, 4, lift);
  if (ms > 500) centered(F_TITLE, 158, "TRACK FLY", P.tx);
  centered(F_META, 226, version, P.dim);
}

void status(const char *title, const Row *rows, int n, const char *foot) {
  gfx::clear(P.bg);
  gfx::text(F_SUB, MARGIN, 28, title, P.acc);
  gfx::fill(MARGIN, 38, GFX_W - 2 * MARGIN, 1, P.slot);
  for (int i = 0; i < n; i++) {
    int y = 66 + i * 31;
    gfx::text(F_META, MARGIN, y, rows[i].label, P.dim);
    fitted(F_SUB, 104, y, rows[i].value, P.tx, GFX_W - 104 - MARGIN);
  }
  fitted(F_META, MARGIN, 230, foot, P.dim, GFX_W - 2 * MARGIN, true);
}

void progress(const char *head, int pct) {
  gfx::clear(P.bg);
  fitted(F_META, MARGIN, 50, head, P.dim, GFX_W - 2 * MARGIN, true);
  char b[8];
  if (pct < 0) { centered(F_TITLE, 130, "Starting", P.tx); return; }
  snprintf(b, sizeof b, "%d", pct);
  int w = gfx::textWidth(F_CLOCK, b), w2 = gfx::textWidth(F_TITLE, "%");
  int x = (GFX_W - w - w2 - 4) / 2;
  gfx::text(F_CLOCK, x, 150, b, P.tx);
  gfx::text(F_TITLE, x + w + 4, 150, "%", P.dim);
  int lit = (pct * ROW_DOTS + 50) / 100;
  for (int i = 0; i < ROW_DOTS; i++) gfx::dot(ROW_X0 + i * ROW_PITCH, 196, 3, i < lit ? P.acc : P.slot);
}

// ---------- on-screen settings ----------
static const int S_TOP = 42, S_ROW = 34, S_FOOT = 214;

void settings(const SetPage &p) {
  gfx::clear(P.bg);
  // header: < title >
  if (gfx::rowsVisible(0, 42)) {
    gfx::text(F_SUB, 12, 27, "<", P.acc);
    gfx::text(F_SUB, GFX_W - 22, 27, ">", P.acc);
    fitted(F_SUB, 40, 27, p.title, P.tx, GFX_W - 80, true);
    gfx::fill(MARGIN, 39, GFX_W - 2 * MARGIN, 1, P.slot);
  }
  for (int i = 0; i < p.n && i < SET_ROWS; i++) {
    int y = S_TOP + i * S_ROW;
    if (!gfx::rowsVisible(y, y + S_ROW)) continue;
    const SetRow &r = p.rows[i];
    if (p.lit == i) gfx::roundRect(6, y + 2, GFX_W - 12, S_ROW - 4, 6, P.slot);
    else if (i) gfx::fill(MARGIN, y, GFX_W - 2 * MARGIN, 1, gfx::mix(P.bg, P.slot, 140));
    int base = y + 23, right = GFX_W - 16;
    if (r.kind == 0) {
      gfx::text(F_META, 14, base - 1, r.label, P.dim);
      int lw = gfx::textWidth(F_META, r.label) + 14;
      int w = right - 14 - (lw > 96 ? lw : 96);
      int tw = gfx::textWidth(F_SUB, r.value);
      fitted(F_SUB, tw < w ? right - tw : right - w, base, r.value, P.tx, w);
      continue;
    }
    gfx::text(F_SUB, 14, base, r.label, P.tx);
    if (r.kind == 1) {                       // switch: a pill with a dot that moves over
      int pw = 40, ph = 20, px = right - pw, py = y + (S_ROW - ph) / 2;
      gfx::roundRect(px, py, pw, ph, ph / 2, r.on ? P.acc : P.slot);
      gfx::dot(r.on ? px + pw - ph / 2 : px + ph / 2, py + ph / 2, 7, r.on ? P.tx : P.dim);
    } else if (r.kind == 2) {
      int lw = gfx::textWidth(F_SUB, r.label) + 30;
      int w = right - lw;
      int tw = gfx::textWidth(F_SUB, r.value);
      fitted(F_SUB, tw < w ? right - tw : lw, base, r.value, P.acc, w);
    } else {
      int tw = gfx::textWidth(F_SUB, r.value);
      gfx::text(F_SUB, right - tw - (*r.value ? 16 : 6), base, r.value, P.dim);
      gfx::text(F_SUB, right - 6, base, ">", P.dim);
    }
  }
  if (gfx::rowsVisible(S_FOOT, GFX_H)) {
    // page dots: the current one orange and lifted, like the mark
    int pitch = 14, x0 = GFX_W / 2 - (p.pages - 1) * pitch / 2;
    for (int i = 0; i < p.pages; i++)
      if (i == p.page) gfx::dot(x0 + i * pitch, 223, 3, P.acc);
      else gfx::dot(x0 + i * pitch, 228, 3, P.slot);
    gfx::text(F_META, GFX_W - 16 - gfx::textWidth(F_META, "DONE"), 232, "DONE", P.acc);
  }
}

int settingsHit(int x, int y, int n) {
  if (y < 40) return x < 80 ? SET_PREV : x > GFX_W - 80 ? SET_NEXT : SET_NONE;
  if (y >= S_FOOT) return x > GFX_W - 90 ? SET_DONE : x < 90 ? SET_PREV : SET_NONE;
  int i = (y - S_TOP) / S_ROW;
  return i >= 0 && i < n ? i : SET_NONE;
}

void calibrate(int step, int x, int y, const char *hint) {
  gfx::clear(P.bg);
  gfx::ring(x, y, 12, 2, P.acc);
  gfx::dot(x, y, 3, P.acc);
  centered(F_SUB, 122, hint, P.tx);
  char b[16]; snprintf(b, sizeof b, "%d / 3", step + 1);
  centered(F_META, 148, b, P.dim);
}

void blank() { gfx::clear(0); }

}  // namespace screens
