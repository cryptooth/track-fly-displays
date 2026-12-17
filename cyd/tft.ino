// CYD: 240x320 SPI TFT on HSPI, ILI9341 or ST7789 (Settings > Panel), portrait. The frame is drawn in
// 40-row bands (gfx.cpp); a band is sent only when its CRC changed, so a moving title
// costs one band, not the whole screen. Backlight: PWM on PIN_BL through the module's
// own transistor.
#include <SPI.h>
#include <rom/crc.h>
#include "gfx.h"

extern Settings cfg;

#define TFT_HZ 40000000
static SPISettings tftSpi(TFT_HZ, MSBFIRST, SPI_MODE0);
static SPIClass tftBus(HSPI);             // the CYD wires the TFT to the HSPI pins
static uint32_t bandCrc[GFX_H / BAND_H];
static bool tftOn = true;
static uint8_t blNow = 0;

static void tftCmd(uint8_t c, const uint8_t *d = nullptr, size_t n = 0) {
  tftBus.beginTransaction(tftSpi);
  digitalWrite(PIN_TFT_CS, LOW);
  digitalWrite(PIN_DC, LOW);
  tftBus.write(c);
  if (n) { digitalWrite(PIN_DC, HIGH); tftBus.writeBytes(d, n); }
  digitalWrite(PIN_TFT_CS, HIGH);
  tftBus.endTransaction();
}
static void tftCmd1(uint8_t c, uint8_t a) { tftCmd(c, &a, 1); }

// panel 0 ILI9341, 1 ST7789 (240x320 glass); 2 / 3 the same controllers on 320x240 glass,
// turned to portrait with MV.
static bool ili() { return cfg.panel == 0 || cfg.panel == 2; }
static uint8_t gamNow = 0xFF;             // colour tuning the panel was set up with

static uint8_t madctl() {
  // CYD: the picture is 320x240 landscape on 240x320 glass, so rows and columns are
  // swapped (MV). ILI9341: MV (+ BGR below). ST7789: MV + MX. Panels 2 / 3 (glass that is
  // already 320x240): no swap.
  uint8_t m = cfg.panel == 3 ? 0x40 : cfg.panel == 2 ? 0x00 : cfg.panel == 1 ? 0x60 : 0x20;
  if (cfg.flip) m ^= 0xC0;                 // MY + MX: 180 degrees
  if (cfg.bgr != ili()) m |= 0x08;         // ILI9341 panels are BGR, ST7789 RGB; the setting swaps it
  return m;
}

static void panelInit();

void tftOrientation() {
  if (cfg.gam != gamNow) { panelInit(); return; }   // colour tuning changed: set the panel up again
  tftCmd1(0x36, madctl());
  tftInvalidate();
}

void tftInvalidate() { memset(bandCrc, 0, sizeof bandCrc); }

void tftBegin() {
  pinMode(PIN_TFT_CS, OUTPUT); digitalWrite(PIN_TFT_CS, HIGH);
  pinMode(PIN_T_CS, OUTPUT);   digitalWrite(PIN_T_CS, HIGH);   // keep the touch chip off the bus
  pinMode(PIN_T_IRQ, INPUT);           // PENIRQ: low while the film is pressed
  pinMode(PIN_T_CLK, OUTPUT); digitalWrite(PIN_T_CLK, LOW);
  pinMode(PIN_T_DIN, OUTPUT); digitalWrite(PIN_T_DIN, LOW);
  pinMode(PIN_T_DO, INPUT);                // GPIO39: input-only, no pull-up
  pinMode(PIN_DC, OUTPUT);
  if (PIN_RST >= 0) pinMode(PIN_RST, OUTPUT);
  ledcAttach(PIN_BL, 25000, 8);            // 25 kHz: no visible flicker at low brightness
  ledcWrite(PIN_BL, 0);                    // dark until the first frame is in
  tftBus.begin(PIN_SCK, -1, PIN_MOSI, -1);
  panelInit();
}

// Reset and set up the controller. Colour tuning (cfg.gam): 0 the sample-code power / gamma
// tables, 1 the controller's own defaults, 2 ILI9342C tables (ILI9341 types only).
static void panelInit() {
  gamNow = cfg.gam;
  if (PIN_RST >= 0) {
    digitalWrite(PIN_RST, HIGH); delay(5);
    digitalWrite(PIN_RST, LOW);  delay(20);
    digitalWrite(PIN_RST, HIGH); delay(150);
  }
  tftCmd(0x01); delay(150);                // software reset
  if (ili() && cfg.gam == 0) {
    // ILI9341: power, VCOM and gamma as in the vendor sample code for these modules
    static const uint8_t
      cb[] = {0x00, 0xC1, 0x30}, ed[] = {0x64, 0x03, 0x12, 0x81}, e8[] = {0x85, 0x00, 0x78},
      cbx[] = {0x39, 0x2C, 0x00, 0x34, 0x02}, f7[] = {0x20}, ea[] = {0x00, 0x00},
      c5[] = {0x3E, 0x28}, b1[] = {0x00, 0x18}, b6[] = {0x08, 0x82, 0x27},
      gp[] = {0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00},
      gn[] = {0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F};
    tftCmd(0xCF, cb, 3); tftCmd(0xED, ed, 4); tftCmd(0xE8, e8, 3); tftCmd(0xCB, cbx, 5);
    tftCmd(0xF7, f7, 1); tftCmd(0xEA, ea, 2);
    tftCmd1(0xC0, 0x23); tftCmd1(0xC1, 0x10); tftCmd(0xC5, c5, 2); tftCmd1(0xC7, 0x86);
    tftCmd(0xB1, b1, 2); tftCmd(0xB6, b6, 3); tftCmd1(0xF2, 0x00); tftCmd1(0x26, 0x01);
    tftCmd(0xE0, gp, 15); tftCmd(0xE1, gn, 15);
  } else if (ili() && cfg.gam == 2) {
    // ILI9342C: its own power, 240 lines and gamma
    static const uint8_t c8[] = {0xFF, 0x93, 0x42}, c0[] = {0x12, 0x12}, b6[] = {0x08, 0x82, 0x1D, 0x04},
      gp[] = {0x00, 0x0C, 0x11, 0x04, 0x11, 0x08, 0x37, 0x89, 0x4C, 0x06, 0x0C, 0x0A, 0x2E, 0x34, 0x0F},
      gn[] = {0x00, 0x0B, 0x11, 0x05, 0x13, 0x09, 0x33, 0x67, 0x48, 0x07, 0x0E, 0x0B, 0x2E, 0x33, 0x0F};
    tftCmd(0xC8, c8, 3);                   // unlock the extended commands
    tftCmd(0xC0, c0, 2); tftCmd1(0xC1, 0x03);
    tftCmd(0xB6, b6, 4);
    tftCmd(0xE0, gp, 15); tftCmd(0xE1, gn, 15);
  } else if (!ili() && cfg.gam == 0) {
    // ST7789V: porch, gate, VCOM, power and gamma as in the vendor sample code
    static const uint8_t b2[] = {0x0C, 0x0C, 0x00, 0x33, 0x33}, c2[] = {0x01, 0xFF}, d0[] = {0xA4, 0xA1},
      gp[] = {0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x32, 0x44, 0x42, 0x06, 0x0E, 0x12, 0x14, 0x17},
      gn[] = {0xD0, 0x00, 0x02, 0x07, 0x0A, 0x28, 0x31, 0x54, 0x47, 0x0E, 0x1C, 0x17, 0x1B, 0x1E};
    tftCmd(0xB2, b2, 5); tftCmd1(0xB7, 0x35); tftCmd1(0xBB, 0x2B); tftCmd1(0xC0, 0x2C);
    tftCmd(0xC2, c2, 2); tftCmd1(0xC3, 0x11); tftCmd1(0xC4, 0x20); tftCmd1(0xC6, 0x0F);
    tftCmd(0xD0, d0, 2);
    tftCmd(0xE0, gp, 14); tftCmd(0xE1, gn, 14);
  }
  tftCmd1(0x3A, 0x55);                     // 16 bits per pixel
  tftCmd1(0x36, madctl());
  tftCmd(0x11); delay(120);                // sleep out
  tftCmd(cfg.inv ? 0x21 : 0x20);           // ST7789 modules usually want inversion on
  tftCmd(0x13);                            // normal display mode
  tftCmd(0x29);                            // display on
  tftInvalidate();
}

static void window(int x, int y, int w, int h) {
  uint8_t ca[4] = {(uint8_t)(x >> 8), (uint8_t)x, (uint8_t)((x + w - 1) >> 8), (uint8_t)(x + w - 1)};
  uint8_t ra[4] = {(uint8_t)(y >> 8), (uint8_t)y, (uint8_t)((y + h - 1) >> 8), (uint8_t)(y + h - 1)};
  tftCmd(0x2A, ca, 4);
  tftCmd(0x2B, ra, 4);
}

// Sends gfx::band (rows y .. y+BAND_H) if it changed since the last time.
void tftPushBand(int y) {
  if (!tftOn) return;
  int i = y / BAND_H;
  uint32_t crc = crc32_le(0, (const uint8_t *)gfx::band, sizeof gfx::band) | 1;
  if (crc == bandCrc[i]) return;
  bandCrc[i] = crc;
  window(0, y, GFX_W, BAND_H);
  tftBus.beginTransaction(tftSpi);
  digitalWrite(PIN_TFT_CS, LOW);
  digitalWrite(PIN_DC, LOW);
  tftBus.write(0x2C);                         // memory write
  digitalWrite(PIN_DC, HIGH);
  tftBus.writePixels(gfx::band, sizeof gfx::band);
  digitalWrite(PIN_TFT_CS, HIGH);
  tftBus.endTransaction();
}

// 0..255 backlight. 0 also paints the screen black first: an LCD left showing the same
// picture with the light off can keep a faint ghost of it.
void tftBacklight(uint8_t level) {
  if (level == blNow) return;
  if (!level && blNow) {
    gfx::clear(0);
    for (int y = 0; y < GFX_H; y += BAND_H) tftPushBand(y);
    tftOn = false;
  }
  if (level && !blNow) { tftOn = true; tftInvalidate(); }
  blNow = level;
  ledcWrite(PIN_BL, level);
}

bool tftLit() { return blNow > 0; }

// Before drawing the first frame of a screen that is about to light up.
void tftWake() { if (!tftOn) { tftOn = true; tftInvalidate(); } }
