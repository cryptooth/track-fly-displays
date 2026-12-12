#include "gfx.h"
#include <string.h>

namespace gfx {

uint8_t fb[GFX_W * GFX_H / 8];
int shiftX = 0, shiftY = 0;

void clear() { memset(fb, 0, sizeof fb); }

void pixel(int x, int y, uint8_t level) {
  x += shiftX; y += shiftY;
  if ((unsigned)x >= GFX_W || (unsigned)y >= GFX_H || level < GFX_ON) return;
  fb[(y >> 3) * GFX_W + x] |= 1 << (y & 7);
}

void unset(int x, int y) {
  x += shiftX; y += shiftY;
  if ((unsigned)x >= GFX_W || (unsigned)y >= GFX_H) return;
  fb[(y >> 3) * GFX_W + x] &= ~(1 << (y & 7));
}

bool get(int x, int y) {
  if ((unsigned)x >= GFX_W || (unsigned)y >= GFX_H) return false;
  return fb[(y >> 3) * GFX_W + x] & (1 << (y & 7));
}

void fill(int x, int y, int w, int h, uint8_t level) {
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++) pixel(i, j, level);
}

// Bright: a full 3x3 square. Dim (an unplayed dot): only its centre pixel, so the row
// still reads as a row of dots on a screen that has no grey.
void dot(int cx, int cy, uint8_t level) {
  if (level >= 8) { fill(cx - 1, cy - 1, 3, 3, 15); return; }
  pixel(cx, cy, level >= 2 ? 15 : 0);
}

void ring(int cx, int cy, uint8_t level) {
  for (int j = -1; j <= 1; j++)
    for (int i = -1; i <= 1; i++)
      if (i || j) pixel(cx + i, cy + j, level >= 2 ? 15 : 0);
}

static uint32_t nextCp(const char *&s) {
  uint8_t c = *s++;
  if (c < 0x80) return c;
  int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
  uint32_t cp = c & (0x3F >> extra);
  while (extra-- && (*s & 0xC0) == 0x80) cp = (cp << 6) | (*s++ & 0x3F);
  return cp;
}

static bool find(const Font &f, uint32_t cp, Glyph &out) {
  int lo = 0, hi = f.n - 1;
  while (lo <= hi) {
    int m = (lo + hi) / 2;
    uint16_t c = gfx_rd16(&f.cp[m]);
    if (c == cp) { gfx_rdblk(&out, &f.gl[m], sizeof(Glyph)); return true; }
    if (c < cp) lo = m + 1; else hi = m - 1;
  }
  return false;
}

// Characters the font lacks: close look-alikes, else '?'.
static bool glyphFor(const Font &f, uint32_t cp, Glyph &g) {
  if (find(f, cp, g)) return true;
  bool ok = false;
  if (cp == 0x2019 || cp == 0x2018) ok = find(f, '\'', g);
  else if (cp == 0x201C || cp == 0x201D) ok = find(f, '"', g);
  else if (cp >= 0x2010 && cp <= 0x2015) ok = find(f, '-', g);
  return ok || find(f, '?', g);
}

int textWidth(const Font &f, const char *s) {
  uint32_t w16 = 0;
  Glyph g;
  while (*s) if (glyphFor(f, nextCp(s), g)) w16 += g.adv;
  return (w16 + 8) >> 4;
}

int text(const Font &f, int x, int baseline, const char *s, uint8_t level, int clipL, int clipR) {
  uint32_t pen16 = 0;
  Glyph g;
  while (*s) {
    if (!glyphFor(f, nextCp(s), g)) continue;
    int gx = x + (int)((pen16 + 8) >> 4) + g.x;
    int gy = baseline - g.y - g.h;
    pen16 += g.adv;
    if (gx >= clipR || gx + g.w <= clipL || level < GFX_ON) continue;
    const uint8_t *p = f.bmp + g.off;
    int n = g.w * g.h;
    uint8_t byte = 0;
    for (int k = 0; k < n; k++) {
      if ((k & 7) == 0) byte = gfx_rd8(p + (k >> 3));
      if (!(byte & (0x80 >> (k & 7)))) continue;
      int px = gx + k % g.w;
      if (px < clipL || px >= clipR) continue;
      pixel(px, gy + k / g.w, 15);
    }
  }
  return (pen16 + 8) >> 4;
}

int capHeight(const Font &f) {
  Glyph g;
  if (find(f, 'H', g) || find(f, '0', g)) return g.h + g.y;
  return f.ascent;
}

// 4x4 Bayer matrix: a pixel at fade step k of n stays lit when its threshold is below k/n.
static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static void thin(int x, int y, int num, int den) {
  int fx = x + shiftX, fy = y + shiftY;
  if ((unsigned)fx >= GFX_W || (unsigned)fy >= GFX_H) return;
  if (BAYER[fy & 3][fx & 3] * den >= num * 16) unset(x, y);
}

void fadeEdges(int x0, int x1, int y0, int y1, int fadeL, int fadeR) {
  for (int y = y0; y < y1; y++) {
    for (int i = 0; i < fadeL; i++) thin(x0 + i, y, i + 1, fadeL + 1);
    for (int i = 0; i < fadeR; i++) thin(x1 - 1 - i, y, i + 1, fadeR + 1);
  }
}

}  // namespace gfx
