// Screen layouts, 240x320 portrait. Visual language of the Track Fly icon: a row of LED
// dots on a dark ground, one orange dot lifted out of the line.
//
//   ┌────────────────────────┐
//   │ ROON · KITCHEN · 3/12  │  top line
//   │     ┌────────────┐     │
//   │     │   cover    │     │  160 x 160
//   │     └────────────┘     │
//   │ Title, scrolls         │
//   │ Artist                 │
//   │ Album                  │
//   │ ●●●●●●●●○○○○○○○○○○○○   │  played dots lit, the playhead lifted (orange)
//   │ 1:23             4:05  │
//   └────────────────────────┘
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
static const int ROW_DOTS = 20, ROW_PITCH = 11, ROW_X0 = 15, ROW_Y = 285;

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
  if (n.playing) gfx::dot(x, ROW_Y - 6, 3, P.acc);   // lifted out of the row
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

// The Track Fly mark: a row of dots, one orange and lifted by `lift` px.
static void mark(int cy, int pitch, int r, int lift) {
  const int N = 7, LIFTED = 4;
  int x0 = (GFX_W - (N - 1) * pitch) / 2;
  for (int i = 0; i < N; i++)
    if (i != LIFTED) gfx::dot(x0 + i * pitch, cy, r, P.slot);
  gfx::dot(x0 + LIFTED * pitch, cy - lift, r, P.acc);
}

// ---------- now playing ----------
static void cover(const Now &n) {
  if (!gfx::rowsVisible(ART_Y, ART_Y + ART)) return;
  if (n.artPx) gfx::image(ART_X, ART_Y, ART, ART, n.artPx, n.playing ? 255 : 110);
  else {
    gfx::roundRect(ART_X, ART_Y, ART, ART, 6, P.slot);
    // no cover (yet): the mark, small, in the middle
    int x0 = ART_X + ART / 2 - 3 * 10;
    for (int i = 0; i < 7; i++) if (i != 4) gfx::dot(x0 + i * 10, ART_Y + ART / 2 + 4, 2, P.dim);
    gfx::dot(x0 + 40, ART_Y + ART / 2 - 2, 2, P.acc);
  }
  if (!n.playing) {   // pause mark over the dimmed cover
    int cx = ART_X + ART / 2, cy = ART_Y + ART / 2;
    gfx::roundRect(cx - 18, cy - 24, 13, 48, 3, P.tx);
    gfx::roundRect(cx + 5, cy - 24, 13, 48, 3, P.tx);
  }
}

static void bottomRows(const Now &n, uint32_t ms) {
  if (n.dots) dotRow(n, ms);
  if (gfx::rowsVisible(294, 316)) {
    gfx::text(F_META, MARGIN, 308, n.elapsed, P.dim);
    gfx::text(F_META, GFX_W - MARGIN - gfx::textWidth(F_META, n.total), 308, n.total, P.dim);
  }
}

void nowPlaying(const Now &n, uint32_t ms) {
  gfx::clear(P.bg);
  uint32_t t = ms - n.since;
  if (gfx::rowsVisible(0, 22)) fitted(F_META, MARGIN, 15, n.metaL, n.playing ? P.dim : P.acc, GFX_W - 2 * MARGIN);
  if (n.art) {
    cover(n);
    if (!n.lower) return;
    if (gfx::rowsVisible(196, 228)) marquee(F_TITLE, MARGIN, GFX_W - MARGIN, 219, n.title, P.tx, t, n.speed);
    if (gfx::rowsVisible(228, 250)) fitted(F_SUB, MARGIN, 243, n.artist, P.tx, GFX_W - 2 * MARGIN);
    if (gfx::rowsVisible(250, 272)) fitted(F_SUB, MARGIN, 265, n.album, P.dim, GFX_W - 2 * MARGIN);
    bottomRows(n, ms);
    return;
  }
  // No cover: big wrapped text from the top.
  int y = 66;
  int l = wrapped(F_TITLE, MARGIN, y, 30, n.title, P.tx, GFX_W - 2 * MARGIN, 4);
  y += l * 30 + 8;
  if (*n.artist) { l = wrapped(F_SUB, MARGIN, y, 23, n.artist, P.tx, GFX_W - 2 * MARGIN, 2); y += l * 23 + 4; }
  if (*n.album && y < 262) wrapped(F_SUB, MARGIN, y, 23, n.album, P.dim, GFX_W - 2 * MARGIN, y < 236 ? 2 : 1);
  if (n.lower) bottomRows(n, ms);
}

// ---------- clock ----------
void clock(const Clock &c, uint32_t ms) {
  gfx::clear(P.bg);
  if (gfx::rowsVisible(90, 120)) mark(108, 14, 3, 7);
  if (gfx::rowsVisible(120, 190)) centered(F_CLOCK, 186, c.time, P.tx);
  if (gfx::rowsVisible(200, 230)) centered(F_SUB, 222, c.date, P.dim);
  if (!c.lower) return;
  if (gfx::rowsVisible(234, 260)) {
    int w = GFX_W - 2 * MARGIN;
    fitted(F_META, MARGIN, 250, c.note, P.acc, w, true);
  }
  if (*c.news && gfx::rowsVisible(286, 316)) {
    // continuous glide, no hold
    int w = gfx::textWidth(F_SUB, c.news);
    static const int pxs[] = {24, 40, 64};
    int px = pxs[c.speed >= 3 ? 1 : c.speed];
    int span = w + GAP;
    int off = (int)((uint64_t)ms * px / 1000 % span);
    for (int copy = 0; copy < 2 + GFX_W / span; copy++)
      gfx::text(F_SUB, GFX_W - off + copy * span - GFX_W, 304, c.news, P.dim, 0, GFX_W);
    gfx::fadeEdges(0, GFX_W, 286, 312, 18, 18, P.bg);
  }
}

// ---------- control panel ----------
static const int P_ROW1 = 218, P_BTN = 256, P_VOL = 298;
static const int V_DOTS = 17, V_PITCH = 10, V_X0 = 16;

void controls(const Panel &p, uint32_t ms) {
  (void)ms;
  if (!gfx::rowsVisible(PANEL_Y, GFX_H)) return;
  gfx::fill(0, PANEL_Y, GFX_W, GFX_H - PANEL_Y, P.bg);
  gfx::fill(MARGIN, PANEL_Y + 2, GFX_W - 2 * MARGIN, 1, P.slot);
  // < target >
  if (p.lit == 4) gfx::dot(20, P_ROW1 - 6, 14, P.slot);
  if (p.lit == 5) gfx::dot(GFX_W - 21, P_ROW1 - 6, 14, P.slot);
  gfx::text(F_SUB, 14, P_ROW1, "<", P.acc);
  gfx::text(F_SUB, GFX_W - 14 - gfx::textWidth(F_SUB, ">"), P_ROW1, ">", P.acc);
  fitted(F_META, 40, P_ROW1 - 2, p.target, P.tx, GFX_W - 80, true);
  // previous | play-pause | next
  static const int BX[3] = {44, 120, 196};
  for (int i = 0; i < 3; i++)
    if (p.lit == i + 1) gfx::roundRect(BX[i] - 32, P_BTN - 25, 64, 50, 10, P.slot);
  icon(IC_PREV, BX[0], P_BTN, 6, 2, P.tx);
  icon(p.playing ? IC_PAUSE : IC_PLAY, BX[1], P_BTN, 6, 2, P.acc);
  icon(IC_NEXT, BX[2], P_BTN, 6, 2, P.tx);
  // volume
  if (p.volume < 0) { fitted(F_META, 0, P_VOL + 4, "NO VOLUME CONTROL", P.dim, GFX_W, true); return; }
  int lit = (p.volume * V_DOTS + 50) / 100;
  for (int i = 0; i < V_DOTS; i++) gfx::dot(V_X0 + i * V_PITCH, P_VOL, 3, i < lit ? P.tx : P.slot);
  char b[8]; snprintf(b, sizeof b, "%d", p.volume);
  gfx::text(F_SUB, GFX_W - MARGIN - gfx::textWidth(F_SUB, b), P_VOL + 6, b, P.tx);
}

int panelHit(int x, int y, int *vol) {
  if (y < PANEL_Y) return 0;
  if (y < 236) return x < 64 ? 4 : x > GFX_W - 64 ? 5 : 0;
  if (y < 280) return x < 82 ? 1 : x < 158 ? 2 : 3;
  int v = (x - V_X0 + V_PITCH / 2) * 100 / (V_DOTS * V_PITCH);
  if (x > V_X0 + V_DOTS * V_PITCH + 6) return 0;
  if (vol) *vol = v < 0 ? 0 : v > 100 ? 100 : v;
  return 6;
}

// ---------- card (key / touch feedback) ----------
void card(const Card &c, uint32_t ms) {
  (void)ms;
  if (!gfx::rowsVisible(PANEL_Y, GFX_H)) return;
  gfx::fill(0, PANEL_Y, GFX_W, GFX_H - PANEL_Y, P.bg);
  gfx::fill(MARGIN, PANEL_Y + 2, GFX_W - 2 * MARGIN, 1, P.slot);
  int textX = c.icon ? 84 : MARGIN;
  if (c.icon) icon(c.icon, 44, 252, 6, 2, P.acc);
  fitted(F_META, textX, 236, c.head, P.dim, GFX_W - textX - MARGIN);
  fitted(F_TITLE, textX, 266, c.big, P.tx, GFX_W - textX - MARGIN);
  if (c.bar >= 0) {
    int lit = (c.bar * V_DOTS + 50) / 100;
    for (int i = 0; i < V_DOTS; i++) gfx::dot(V_X0 + 18 + i * V_PITCH, P_VOL, 3, i < lit ? P.tx : P.slot);
  }
}

// ---------- messages ----------
static void qrBox(const char *payload, int cy) {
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
  int scale = 120 / qr.size; if (scale < 2) scale = 2;
  int side = qr.size * scale + 12;
  int x0 = (GFX_W - side) / 2, y0 = cy - side / 2;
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
    fitted(F_TITLE, MARGIN, 44, title, P.tx, GFX_W - 2 * MARGIN, true);
    qrBox(qr, 132);
    fitted(F_SUB, MARGIN, 230, line1, P.tx, GFX_W - 2 * MARGIN, true);
    fitted(F_SUB, MARGIN, 256, line2, P.dim, GFX_W - 2 * MARGIN, true);
    mark(298, 12, 2, lift);
    return;
  }
  mark(104, 14, 3, lift + 2);
  fitted(F_TITLE, MARGIN, 160, title, P.tx, GFX_W - 2 * MARGIN, true);
  fitted(F_SUB, MARGIN, 196, line1, P.tx, GFX_W - 2 * MARGIN, true);
  fitted(F_SUB, MARGIN, 222, line2, P.dim, GFX_W - 2 * MARGIN, true);
}

void logo(uint32_t ms, const char *version) {
  gfx::clear(P.bg);
  int lift = ms < 300 ? 0 : ms > 900 ? 14 : (int)((ms - 300) * 14 / 600);
  mark(150, 16, 4, lift);
  if (ms > 500) centered(F_TITLE, 210, "TRACK FLY", P.tx);
  centered(F_META, 306, version, P.dim);
}

void status(const char *title, const Row *rows, int n, const char *foot) {
  gfx::clear(P.bg);
  gfx::text(F_SUB, MARGIN, 30, title, P.acc);
  for (int i = 0; i < n; i++) {
    int y = 62 + i * 42;
    gfx::text(F_META, MARGIN, y, rows[i].label, P.dim);
    fitted(F_SUB, MARGIN, y + 20, rows[i].value, P.tx, GFX_W - 2 * MARGIN);
  }
  fitted(F_META, MARGIN, 308, foot, P.dim, GFX_W - 2 * MARGIN, true);
}

void progress(const char *head, int pct) {
  gfx::clear(P.bg);
  fitted(F_META, MARGIN, 120, head, P.dim, GFX_W - 2 * MARGIN, true);
  char b[8];
  if (pct < 0) { centered(F_TITLE, 180, "Starting", P.tx); return; }
  snprintf(b, sizeof b, "%d", pct);
  int w = gfx::textWidth(F_CLOCK, b), w2 = gfx::textWidth(F_TITLE, "%");
  int x = (GFX_W - w - w2 - 4) / 2;
  gfx::text(F_CLOCK, x, 190, b, P.tx);
  gfx::text(F_TITLE, x + w + 4, 190, "%", P.dim);
  int lit = (pct * V_DOTS + 50) / 100;
  for (int i = 0; i < V_DOTS; i++) gfx::dot(V_X0 + 18 + i * V_PITCH, 232, 3, i < lit ? P.acc : P.slot);
}

void calibrate(int step, int x, int y, const char *hint) {
  gfx::clear(P.bg);
  gfx::ring(x, y, 12, 2, P.acc);
  gfx::dot(x, y, 3, P.acc);
  centered(F_SUB, 166, hint, P.tx);
  char b[16]; snprintf(b, sizeof b, "%d / 3", step + 1);
  centered(F_META, 192, b, P.dim);
}

void blank() { gfx::clear(0); }

}  // namespace screens
