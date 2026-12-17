// XPT2046 resistive touch on the CYD's own touch pins (bit-banged: CLK 25, DIN 32, DO 39,
// CS 33, IRQ 36). Pressure (Z) says
// whether the film is pressed; X/Y are averaged over a few samples and mapped to screen
// pixels with a 3-point calibration (stored in settings, run on first start and from the
// web page). The IRQ line alone does not count as a touch here (GPIO36 has no pull-up of
// its own): it needs some pressure reading too.

extern Settings cfg;

static const int Z_MIN = 350;             // pressure threshold

static uint16_t xptRead(uint8_t cmd) {
  for (int i = 7; i >= 0; i--) {
    digitalWrite(PIN_T_DIN, (cmd >> i) & 1);
    delayMicroseconds(1);
    digitalWrite(PIN_T_CLK, HIGH); delayMicroseconds(1);
    digitalWrite(PIN_T_CLK, LOW);
  }
  digitalWrite(PIN_T_DIN, LOW);
  delayMicroseconds(4);
  uint16_t v = 0;
  for (int i = 0; i < 16; i++) {
    digitalWrite(PIN_T_CLK, HIGH); delayMicroseconds(1);
    v = (v << 1) | digitalRead(PIN_T_DO);
    digitalWrite(PIN_T_CLK, LOW); delayMicroseconds(1);
  }
  return v >> 3;                          // 12 bits
}

// Raw reading; false when not pressed. Pressed = enough pressure (Z), or the chip's
// PENIRQ line (T_IRQ, GPIO8) is low.
static int dZ1, dZ2, dX, dY;               // last values, for the web page's touch test
bool touchRaw(int &rx, int &ry) {
  bool irq = digitalRead(PIN_T_IRQ) == LOW;
  digitalWrite(PIN_T_CS, LOW);
  int z1 = xptRead(0xB1), z2 = xptRead(0xC1);
  int z = z1 + 4095 - z2;
  bool down = (z1 > 20 && z > Z_MIN && z < 4095 + 4000) || (irq && z1 > 20);
  int sx = 0, sy = 0;
  xptRead(0xD1); xptRead(0x91);           // first conversions after a press are noisy
  for (int i = 0; i < 4; i++) { sx += xptRead(0xD1); sy += xptRead(0x91); }
  xptRead(0x90);                          // power down, PENIRQ on
  digitalWrite(PIN_T_CS, HIGH);
  dZ1 = z1; dZ2 = z2; dX = sx / 4; dY = sy / 4;
  if (!down) return false;
  rx = sx / 4; ry = sy / 4;
  return rx > 50 && rx < 4050 && ry > 50 && ry < 4050;
}

// One fresh reading as text, for the web page: pressed, IRQ, z1, z2, raw x/y, screen x/y.
String touchDiag() {
  int rx = 0, ry = 0, x = -1, y = -1;
  bool irq = digitalRead(PIN_T_IRQ) == LOW;
  bool down = touchRaw(rx, ry);
  if (down) touchRead(x, y);
  char b[120];
  snprintf(b, sizeof b, "{\"down\":%d,\"irq\":%d,\"z1\":%d,\"z2\":%d,\"rx\":%d,\"ry\":%d,\"x\":%d,\"y\":%d}",
           down, irq, dZ1, dZ2, dX, dY, x, y);
  return b;
}

// Screen coordinates (after calibration and the 180 degree setting).
bool touchRead(int &x, int &y) {
  int rx, ry;
  if (!touchRaw(rx, ry)) return false;
  if (cfg.tSwap) { int t = rx; rx = ry; ry = t; }
  x = (int)((rx - cfg.tx0) * (float)GFX_W / (cfg.tx1 - cfg.tx0));
  y = (int)((ry - cfg.ty0) * (float)GFX_H / (cfg.ty1 - cfg.ty0));
  if (cfg.flip) { x = GFX_W - 1 - x; y = GFX_H - 1 - y; }
  x = constrain(x, 0, GFX_W - 1); y = constrain(y, 0, GFX_H - 1);
  return true;
}

// Calibration from three taps: top-left (20,20), top-right (GFX_W-20,20), bottom-left (20,GFX_H-20),
// given as raw readings. Works out which raw axis is the screen's x, and the scale.
bool touchCalibrate(const int rx[3], const int ry[3]) {
  int dxx = abs(rx[1] - rx[0]), dxy = abs(ry[1] - ry[0]);   // moving right along the top
  bool swap = dxy > dxx;
  float ax[3], ay[3];
  for (int i = 0; i < 3; i++) { ax[i] = swap ? ry[i] : rx[i]; ay[i] = swap ? rx[i] : ry[i]; }
  // raw per pixel along x (TL -> TR) and y (TL -> BL)
  float kx = (ax[1] - ax[0]) / (float)(GFX_W - 40), ky = (ay[2] - ay[0]) / (float)(GFX_H - 40);
  if (fabsf(kx) < 5 || fabsf(ky) < 5) return false;          // taps too close together: try again
  // The screen may be flipped (180) while calibrating: undo it so the stored map is for 0.
  float x0 = ax[0] - 20 * kx, y0 = ay[0] - 20 * ky;
  cfg.tSwap = swap;
  cfg.tx0 = x0; cfg.tx1 = x0 + GFX_W * kx;
  cfg.ty0 = y0; cfg.ty1 = y0 + GFX_H * ky;
  if (cfg.flip) { int t = cfg.tx0; cfg.tx0 = cfg.tx1; cfg.tx1 = t; t = cfg.ty0; cfg.ty0 = cfg.ty1; cfg.ty1 = t; }
  return true;
}
