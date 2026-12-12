// 128x64 monochrome frame buffer in the SSD1306's own layout: 8 pages of 128 bytes,
// each byte a column of 8 pixels (bit 0 = top). Plain C++, no Arduino: the same code
// renders the PNG previews on a computer (tools/preview.cpp).
//
// The drawing calls keep the grey "level" of the 16-grey OLED firmware so the layouts
// read the same: a pixel is lit when its level is at least GFX_ON.
#pragma once
#include <stdint.h>
#include <string.h>

#define GFX_W 128
#define GFX_H 64
#define GFX_ON 5

// Fonts and other tables live in flash. On the ESP8266 a plain const array is copied to
// its small RAM, so they are PROGMEM and read through these.
#if defined(ARDUINO_ARCH_ESP8266)
#include <pgmspace.h>
#define GFX_PROGMEM PROGMEM
#define gfx_rd8(p) pgm_read_byte(p)
#define gfx_rd16(p) pgm_read_word(p)
#define gfx_rdblk(dst, src, n) memcpy_P(dst, src, n)
#else
#define GFX_PROGMEM
#define gfx_rd8(p) (*(const uint8_t *)(p))
#define gfx_rd16(p) (*(const uint16_t *)(p))
#define gfx_rdblk(dst, src, n) memcpy(dst, src, n)
#endif

struct Glyph { uint32_t off; uint16_t adv; uint8_t w, h; int8_t x, y; };   // adv in 1/16 px; 1 bit per pixel
struct Font  { const uint8_t *bmp; const Glyph *gl; const uint16_t *cp; uint16_t n; uint8_t lineH, ascent; };

namespace gfx {
extern uint8_t fb[GFX_W * GFX_H / 8];
extern int shiftX, shiftY;                          // added to every pixel (burn-in care)

void clear();
void pixel(int x, int y, uint8_t level);           // level >= GFX_ON lights it
void unset(int x, int y);                          // dark pixel (holes in a lit area)
bool get(int x, int y);                            // raw buffer, no shift
void fill(int x, int y, int w, int h, uint8_t level);
void dot(int cx, int cy, uint8_t level);           // 3x3 dot; dim levels give a single pixel
void ring(int cx, int cy, uint8_t level);          // 3x3 dot outline (centre dark)

// Text is UTF-8. x/baseline in pixels; glyphs outside [clipL, clipR) are cut.
int  textWidth(const Font &f, const char *s);
int  text(const Font &f, int x, int baseline, const char *s, uint8_t level,
          int clipL = 0, int clipR = GFX_W);
int  capHeight(const Font &f);                     // height of "H" (or "0")
// Thins text out over `fade` pixels at the clip edges (ordered dither, for scrolling lines).
void fadeEdges(int x0, int x1, int y0, int y1, int fadeL, int fadeR);
}
