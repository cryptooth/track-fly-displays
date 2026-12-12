// 240x320 colour drawing in horizontal bands. The screen is never held whole in RAM
// (the C3 has no PSRAM): a frame is drawn band by band into one 240x40 RGB565 buffer,
// and each band is sent only when it changed. Every primitive clips to the band, so the
// same drawing code runs once per band. Plain C++, no Arduino: tools/preview.cpp renders
// the same pixels to PNG on a computer.
#pragma once
#include <stdint.h>

#define GFX_W 240
#define GFX_H 320
#define BAND_H 40

struct Glyph { uint32_t off; uint16_t adv; uint8_t w, h; int8_t x, y; };   // adv in 1/16 px
struct Font  { const uint8_t *bmp; const Glyph *gl; const uint16_t *cp; uint16_t n; uint8_t lineH, ascent; };

namespace gfx {
extern uint16_t band[GFX_W * BAND_H];   // RGB565, native byte order
extern int bandY;                       // screen row of band[0]

constexpr uint16_t rgb(uint32_t hex) {
  return (uint16_t)(((hex >> 8) & 0xF800) | ((hex >> 5) & 0x07E0) | ((hex >> 3) & 0x001F));
}
uint16_t mix(uint16_t bg, uint16_t fg, uint8_t a);   // a 0..255 = how much fg

void begin(int y);                      // start a band at screen row y
void clear(uint16_t c);
void fill(int x, int y, int w, int h, uint16_t c);
void blend(int x, int y, uint16_t c, uint8_t a);
void rect(int x, int y, int w, int h, uint16_t c);          // 1 px outline
void roundRect(int x, int y, int w, int h, int r, uint16_t c);
void dot(int cx, int cy, int r, uint16_t c);                // antialiased disc
void ring(int cx, int cy, int r, int t, uint16_t c);        // antialiased circle, t px thick
bool rowsVisible(int y0, int y1);                           // [y0, y1) touches the band

// Text is UTF-8. x/baseline in pixels; glyphs outside [clipL, clipR) are cut.
int  textWidth(const Font &f, const char *s);
int  text(const Font &f, int x, int baseline, const char *s, uint16_t c, int clipL = 0, int clipR = GFX_W);
int  capHeight(const Font &f);
// Fades what is drawn towards bg over `fade` px at the clip edges (scrolling lines).
void fadeEdges(int x0, int x1, int y0, int y1, int fadeL, int fadeR, uint16_t bg);
// Bytes of the longest prefix of s that fits in w px, broken at a space if one is near.
int  fitBytes(const Font &f, const char *s, int w, bool atSpace);

// An RGB565 image (native byte order); dim 0..255 darkens it towards black (255 = as is).
void image(int x, int y, int w, int h, const uint16_t *px, uint8_t dim = 255);
}
