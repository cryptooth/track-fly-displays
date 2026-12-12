// Buttons to GND, internal pull-ups.
//   GPIO0 (the CYD's BOOT button)         short: play / pause   long (0.7 s): next track
//                                         held 5 s: WiFi setup
//   GPIO27 (optional, CN1 connector)      short: next           long: previous
// A press on a dark screen only lights it. Do not hold BOOT while powering up (it is a
// strapping pin: that starts the USB bootloader).

extern Settings cfg;

static const uint8_t KEY_PIN[2] = {PIN_KEY, PIN_KEY2};
static const uint32_t DEBOUNCE = 25, LONG_MS = 700, SETUP_MS = 5000;

struct Key { bool down = false, raw = false, longDone = false, setupDone = false, swallow = false; uint32_t rawAt = 0, downAt = 0; };
static Key keys[2];

void keysBegin() {
  for (int i = 0; i < 2; i++) pinMode(KEY_PIN[i], INPUT_PULLUP);
}

static void action(int k, bool isLong) {
  if (k == 0 && !isLong) {
    bool was = uiPlaying();
    feedControl("playpause");
    uiCard(was ? screens::IC_PAUSE : screens::IC_PLAY, "", was ? "Pause" : "Play", -1, 1300);
  } else if ((k == 0 && isLong) || (k == 1 && !isLong)) {
    feedControl("next");
    uiCard(screens::IC_NEXT, "", "Next", -1, 1300);
  } else {
    feedControl("prev");
    uiCard(screens::IC_PREV, "", "Previous", -1, 1300);
  }
}

void keysLoop() {
  uint32_t now = millis();
  for (int i = 0; i < 2; i++) {
    Key &k = keys[i];
    bool r = digitalRead(KEY_PIN[i]) == LOW;
    if (r != k.raw) { k.raw = r; k.rawAt = now; }
    if (r != k.down && now - k.rawAt >= DEBOUNCE) {
      k.down = r;
      if (r) { k.downAt = now; k.longDone = false; k.setupDone = false; k.swallow = uiKeyWake(); }
      else if (!k.swallow && !k.longDone) action(i, false);
    }
    if (k.down && !k.swallow) {
      if (!k.longDone && now - k.downAt >= LONG_MS) { k.longDone = true; action(i, true); }
      if (i == 0 && !k.setupDone && now - k.downAt >= SETUP_MS) { k.setupDone = true; netStartSetup(); }
    }
  }
}
