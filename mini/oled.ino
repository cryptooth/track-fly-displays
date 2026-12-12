// SSD1306 / SH1106 128x64 OLED over I2C (Wemos D1 mini: SDA D2 = GPIO4, SCL D1 = GPIO5).
// Most 0.96" modules are SSD1306; most 1.3" ones are SH1106 (132-column RAM, the
// picture starts at column 2). Pick it on the web page (Display controller) or with
// the serial command "panel 0|1".
//
// Sent page by page (8 rows x 128 columns); a page that did not change since the last
// push is not sent again, so a still screen costs nothing on the bus.
#include <Wire.h>
#include "gfx.h"

#define OLED_SDA 4
#define OLED_SCL 5
#define OLED_HZ  400000

static uint8_t oledAddr = 0x3C;
static uint8_t shown[GFX_W * GFX_H / 8];   // what the panel holds now
static bool shownValid = false;
static bool oledOn = true;

static void cmds(const uint8_t *c, size_t n) {
  Wire.beginTransmission(oledAddr);
  Wire.write(0x00);                         // control byte: commands follow
  for (size_t i = 0; i < n; i++) Wire.write(c[i]);
  Wire.endTransmission();
}
static void cmd(uint8_t a) { cmds(&a, 1); }
static void cmd(uint8_t a, uint8_t b) { uint8_t c[2] = {a, b}; cmds(c, 2); }

void oledFlip(bool flip) {
  // Segment remap + COM scan direction; 180 degrees = the other pair.
  cmd(flip ? 0xA0 : 0xA1);
  cmd(flip ? 0xC0 : 0xC8);
  shownValid = false;
}

bool oledBegin() {
  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.setClock(OLED_HZ);
  bool found = false;
  for (uint8_t a : {0x3C, 0x3D}) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) { oledAddr = a; found = true; break; }
  }
  Serial.printf("OLED %s at 0x%02X (%s)\n", found ? "found" : "not found", oledAddr, cfg.panel ? "SH1106" : "SSD1306");
  static const uint8_t init1306[] = {
    0xAE,             // display off
    0xD5, 0x80,       // clock divider
    0xA8, 0x3F,       // multiplex 1/64
    0xD3, 0x00,       // display offset
    0x40,             // start line 0
    0x8D, 0x14,       // charge pump on (SSD1306; SH1106 ignores it)
    0x20, 0x02,       // page addressing (the only mode the SH1106 has)
    0xDA, 0x12,       // COM pins: alternative, 128x64
    0xD9, 0xF1,       // pre-charge
    0xDB, 0x40,       // VCOMH
    0xA4,             // show RAM
    0xA6,             // normal, not inverted
  };
  static const uint8_t init1106[] = {
    0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40,
    0xAD, 0x8B,       // DC-DC on (SH1106)
    0xDA, 0x12, 0xD9, 0x22, 0xDB, 0x35, 0xA4, 0xA6,
  };
  if (cfg.panel == 1) cmds(init1106, sizeof init1106);
  else cmds(init1306, sizeof init1306);
  oledFlip(false);
  gfx::clear();
  oledPush();
  cmd(0xAF);          // display on
  return found;
}

void oledPush() {
  if (!oledOn) return;
  const uint8_t col0 = cfg.panel == 1 ? 2 : 0;
  for (int page = 0; page < GFX_H / 8; page++) {
    const uint8_t *src = gfx::fb + page * GFX_W;
    if (shownValid && memcmp(src, shown + page * GFX_W, GFX_W) == 0) continue;
    uint8_t addr[3] = {(uint8_t)(0xB0 | page), (uint8_t)(col0 & 0x0F), (uint8_t)(0x10 | (col0 >> 4))};
    cmds(addr, 3);
    for (int x = 0; x < GFX_W; x += 32) {   // the Wire buffer holds 128 bytes; 32 per write keeps it simple
      Wire.beginTransmission(oledAddr);
      Wire.write(0x40);                     // control byte: data follows
      Wire.write(src + x, 32);
      Wire.endTransmission();
    }
    memcpy(shown + page * GFX_W, src, GFX_W);
  }
  shownValid = true;
}

// Steps 0..3; 255 = night (dimmer than step 0: lowest contrast and a short pre-charge).
void oledBrightness(uint8_t step) {
  static const uint8_t contrast[] = {0x06, 0x30, 0x80, 0xFF};
  if (step == 255) { cmd(0x81, 0x00); cmd(0xD9, 0x11); cmd(0xDB, 0x00); return; }
  cmd(0xD9, cfg.panel == 1 ? 0x22 : 0xF1);
  cmd(0xDB, cfg.panel == 1 ? 0x35 : 0x40);
  cmd(0x81, contrast[step > 3 ? 3 : step]);
}

void oledPower(bool on) {
  if (on == oledOn) return;
  oledOn = on;
  cmd(on ? 0xAF : 0xAE);
  if (on) shownValid = false;
}
