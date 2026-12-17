#include "gfx.h"
#include <string.h>
#include <math.h>

namespace gfx {

uint16_t band[GFX_W * BAND_H];
int bandY = 0;

void begin(int y) { bandY = y; }

uint16_t mix(uint16_t bg, uint16_t fg, uint8_t a) {
  if (a == 255) return fg;
  if (a == 0) return bg;
  // 565 blend on the three channels at once (the classic 32-bit spread trick)
  uint32_t b = (bg | ((uint32_t)bg << 16)) & 0x07E0F81F;
  uint32_t f = (fg | ((uint32_t)fg << 16)) & 0x07E0F81F;
  uint32_t r = (b + (((f - b) * ((a + 4) >> 3)) >> 5)) & 0x07E0F81F;
  return (uint16_t)(r | (r >> 16));
}

static inline uint16_t *at(int x, int y) {
  y -= bandY;
  if ((unsigned)x >= GFX_W || (unsigned)y >= BAND_H) return nullptr;
  return &band[y * GFX_W + x];
}

bool rowsVisible(int y0, int y1) { return y1 > bandY && y0 < bandY + BAND_H; }

void clear(uint16_t c) { for (int i = 0; i < GFX_W * BAND_H; i++) band[i] = c; }

void fill(int x, int y, int w, int h, uint16_t c) {
  int y0 = y < bandY ? bandY : y, y1 = y + h > bandY + BAND_H ? bandY + BAND_H : y + h;
  int x0 = x < 0 ? 0 : x, x1 = x + w > GFX_W ? GFX_W : x + w;
  for (int j = y0; j < y1; j++) {
    uint16_t *p = &band[(j - bandY) * GFX_W];
    for (int i = x0; i < x1; i++) p[i] = c;
  }
}

void blend(int x, int y, uint16_t c, uint8_t a) {
  uint16_t *p = at(x, y);
  if (p) *p = mix(*p, c, a);
}

void rect(int x, int y, int w, int h, uint16_t c) {
  fill(x, y, w, 1, c); fill(x, y + h - 1, w, 1, c);
  fill(x, y, 1, h, c); fill(x + w - 1, y, 1, h, c);
}

// Coverage of a pixel by a disc, 4x4 supersampled.
static uint8_t cover(float px, float py, float cx, float cy, float r) {
  int n = 0;
  for (int j = 0; j < 4; j++)
    for (int i = 0; i < 4; i++) {
      float dx = px + (i + 0.5f) / 4 - cx, dy = py + (j + 0.5f) / 4 - cy;
      if (dx * dx + dy * dy <= r * r) n++;
    }
  return n * 255 / 16;
}

void dot(int cx, int cy, int r, uint16_t c) {
  if (!rowsVisible(cy - r - 1, cy + r + 1)) return;
  float fx = cx + 0.5f, fy = cy + 0.5f, fr = r + 0.5f;
  for (int y = cy - r - 1; y <= cy + r + 1; y++)
    for (int x = cx - r - 1; x <= cx + r + 1; x++) {
      uint8_t a = cover(x, y, fx, fy, fr);
      if (a) blend(x, y, c, a);
    }
}

void ring(int cx, int cy, int r, int t, uint16_t c) {
  if (!rowsVisible(cy - r - 1, cy + r + 1)) return;
  float fx = cx + 0.5f, fy = cy + 0.5f, fr = r + 0.5f, ir = r + 0.5f - t;
  for (int y = cy - r - 1; y <= cy + r + 1; y++)
    for (int x = cx - r - 1; x <= cx + r + 1; x++) {
      int a = (int)cover(x, y, fx, fy, fr) - (int)cover(x, y, fx, fy, ir);
      if (a > 0) blend(x, y, c, a);
    }
}

void roundRect(int x, int y, int w, int h, int r, uint16_t c) {
  if (!rowsVisible(y, y + h)) return;
  fill(x + r, y, w - 2 * r, h, c);
  fill(x, y + r, r, h - 2 * r, c);
  fill(x + w - r, y + r, r, h - 2 * r, c);
  float fr = r;
  for (int j = 0; j < r; j++)
    for (int i = 0; i < r; i++) {
      uint8_t a = cover(i, j, r, r, fr);
      if (!a) continue;
      blend(x + i, y + j, c, a);
      blend(x + w - 1 - i, y + j, c, a);
      blend(x + i, y + h - 1 - j, c, a);
      blend(x + w - 1 - i, y + h - 1 - j, c, a);
    }
}

static uint32_t nextCp(const char *&s) {
  uint8_t c = *s++;
  if (c < 0x80) return c;
  int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
  uint32_t cp = c & (0x3F >> extra);
  while (extra-- && (*s & 0xC0) == 0x80) cp = (cp << 6) | (*s++ & 0x3F);
  return cp;
}

static const Glyph *find(const Font &f, uint32_t cp) {
  int lo = 0, hi = f.n - 1;
  while (lo <= hi) {
    int m = (lo + hi) / 2;
    if (f.cp[m] == cp) return &f.gl[m];
    if (f.cp[m] < cp) lo = m + 1; else hi = m - 1;
  }
  return nullptr;
}

static const Glyph *glyphFor(const Font &f, uint32_t cp) {
  const Glyph *g = find(f, cp);
  if (g) return g;
  if (cp == 0x2019 || cp == 0x2018) g = find(f, '\'');
  else if (cp == 0x201C || cp == 0x201D) g = find(f, '"');
  else if (cp >= 0x2010 && cp <= 0x2015) g = find(f, '-');
  return g ? g : find(f, '?');
}

int textWidth(const Font &f, const char *s) {
  uint32_t w16 = 0;
  while (*s) { const Glyph *g = glyphFor(f, nextCp(s)); if (g) w16 += g->adv; }
  return (w16 + 8) >> 4;
}

int fitBytes(const Font &f, const char *s, int w, bool atSpace) {
  const char *p = s, *lastSpace = nullptr;
  uint32_t w16 = 0;
  while (*p) {
    const char *q = p;
    uint32_t cp = nextCp(q);
    const Glyph *g = glyphFor(f, cp);
    uint32_t nw = w16 + (g ? g->adv : 0);
    if (((nw + 8) >> 4) > (uint32_t)w) break;
    if (cp == ' ') lastSpace = p;
    w16 = nw; p = q;
  }
  if (!*p) return p - s;                          // all of it fits
  if (atSpace && *p == ' ') return p - s;         // the line ends right at a word's end
  // break at the last space unless that leaves the line under a third full (narrow columns)
  if (atSpace && lastSpace && lastSpace - s >= (p - s) / 3) return lastSpace - s;
  return p - s;
}

int text(const Font &f, int x, int baseline, const char *s, uint16_t c, int clipL, int clipR) {
  bool vis = rowsVisible(baseline - f.ascent - 2, baseline + f.lineH - f.ascent + 2);
  if (!vis) return textWidth(f, s);
  if (clipL < 0) clipL = 0;
  if (clipR > GFX_W) clipR = GFX_W;
  uint32_t pen16 = 0;
  while (*s) {
    const Glyph *g = glyphFor(f, nextCp(s));
    if (!g) continue;
    int gx = x + (int)((pen16 + 8) >> 4) + g->x;
    int gy = baseline - g->y - g->h;
    pen16 += g->adv;
    if (gx >= clipR || gx + g->w <= clipL) continue;
    const uint8_t *p = f.bmp + g->off;
    for (int j = 0; j < g->h; j++) {
      int py = gy + j - bandY;
      if ((unsigned)py >= BAND_H) continue;
      uint16_t *row = &band[py * GFX_W];
      for (int i = 0; i < g->w; i++) {
        int k = j * g->w + i;
        uint8_t a = (k & 1) ? (p[k >> 1] & 0x0F) : (p[k >> 1] >> 4);
        if (!a) continue;
        int px = gx + i;
        if (px < clipL || px >= clipR) continue;
        row[px] = mix(row[px], c, a * 17);
      }
    }
  }
  return (pen16 + 8) >> 4;
}

int capHeight(const Font &f) {
  const Glyph *g = find(f, 'H');
  if (!g) g = find(f, '0');
  return g ? g->h + g->y : f.ascent;
}

void fadeEdges(int x0, int x1, int y0, int y1, int fadeL, int fadeR, uint16_t bg) {
  for (int y = y0; y < y1; y++) {
    for (int i = 0; i < fadeL; i++) { uint16_t *p = at(x0 + i, y); if (p) *p = mix(bg, *p, (i + 1) * 255 / (fadeL + 1)); }
    for (int i = 0; i < fadeR; i++) { uint16_t *p = at(x1 - 1 - i, y); if (p) *p = mix(bg, *p, (i + 1) * 255 / (fadeR + 1)); }
  }
}

void image(int x, int y, int w, int h, const uint16_t *px, uint8_t dim) {
  if (!px || !rowsVisible(y, y + h)) return;
  for (int j = 0; j < h; j++) {
    int py = y + j - bandY;
    if ((unsigned)py >= BAND_H) continue;
    uint16_t *row = &band[py * GFX_W];
    const uint16_t *src = px + j * w;
    for (int i = 0; i < w; i++) {
      int dx = x + i;
      if ((unsigned)dx >= GFX_W) continue;
      row[dx] = dim == 255 ? src[i] : mix(0, src[i], dim);
    }
  }
}

}  // namespace gfx
