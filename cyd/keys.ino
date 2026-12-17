// The box's four keys, each to GND (pins in app.h):
//   play/pause (GPIO0 = BOOT)   short: play / pause          held 5 s: WiFi setup
//   next       (GPIO27)         short: next track            held: volume up, step by step
//   previous   (GPIO22)         short: previous track        held: volume down
//   i          (GPIO35)         short: info / settings on / off   held 1 s: follow the next player / zone
// While the settings are open, next / previous turn their pages.
// A press on a dark screen only lights it. Do not hold play/pause while powering up (GPIO0
// is a strapping pin: that starts the serial bootloader).

extern Settings cfg;

enum { K_PLAY, K_NEXT, K_PREV, K_INFO, K_N };
static const uint8_t KEY_PIN[K_N] = {PIN_K_PLAY, PIN_K_NEXT, PIN_K_PREV, PIN_K_INFO};
static const uint32_t DEBOUNCE = 25, HOLD_MS = 600, REPEAT_MS = 120, INFO_HOLD_MS = 1000, SETUP_MS = 5000;

struct Key { bool down = false, raw = false, held = false, setupDone = false, swallow = false; uint32_t rawAt = 0, downAt = 0, lastRep = 0; };
static Key keys[K_N];
// GPIO35 has no pull-up inside: without the 10k on the board it floats and chatters. Many
// edges in a short time = nothing is wired there; the i key is then ignored until restart.
static bool infoOff = false;
static uint8_t infoEdges = 0;
static uint32_t infoWin = 0;

void keysBegin() {
  for (int i = 0; i < K_N; i++)
    pinMode(KEY_PIN[i], KEY_PIN[i] >= 34 ? INPUT : INPUT_PULLUP);   // 34-39: no pull-ups inside
}

static void shortPress(int k) {
  switch (k) {
    case K_PLAY: {
      bool was = uiPlaying();
      feedControl("playpause");
      uiCard(was ? screens::IC_PAUSE : screens::IC_PLAY, "", was ? "Pause" : "Play", -1, 1300);
      break;
    }
    case K_NEXT: if (uiSettingsKey(1)) break; feedControl("next"); uiCard(screens::IC_NEXT, "", "Next", -1, 1300); break;
    case K_PREV: if (uiSettingsKey(-1)) break; feedControl("prev"); uiCard(screens::IC_PREV, "", "Previous", -1, 1300); break;
    case K_INFO: uiInfoToggle(); break;
  }
}

void keysLoop() {
  uint32_t now = millis();
  for (int i = 0; i < K_N; i++) {
    Key &k = keys[i];
    if (i == K_INFO && infoOff) continue;
    bool r = digitalRead(KEY_PIN[i]) == LOW;
    if (r != k.raw) {
      k.raw = r; k.rawAt = now;
      if (i == K_INFO) {
        if (now - infoWin > 2000) { infoWin = now; infoEdges = 0; }
        if (++infoEdges > 10) { infoOff = true; k.down = false; Serial.println("keys: GPIO35 floats (no pull-up?), i key off"); continue; }
      }
    }
    if (r != k.down && now - k.rawAt >= DEBOUNCE) {
      k.down = r;
      if (r) { k.downAt = now; k.held = false; k.setupDone = false; k.swallow = uiKeyWake(); }
      else {
        if (!k.swallow && !k.held) shortPress(i);
        if (k.held && (i == K_NEXT || i == K_PREV)) uiVolumeDone();
      }
    }
    if (!k.down || k.swallow) continue;
    uint32_t t = now - k.downAt;
    if (i == K_NEXT || i == K_PREV) {             // held: volume, repeating
      if (t >= HOLD_MS && (!k.held || now - k.lastRep >= REPEAT_MS)) {
        k.held = true; k.lastRep = now;
        uiVolumeStep(i == K_NEXT ? 1 : -1);
      }
    } else if (i == K_INFO) {
      if (!k.held && t >= INFO_HOLD_MS) { k.held = true; uiNextTarget(); }
    } else if (i == K_PLAY) {
      if (t >= HOLD_MS) k.held = true;            // a long press does nothing ...
      if (!k.setupDone && t >= SETUP_MS) { k.setupDone = true; netStartSetup(); }   // ... until 5 s
    }
  }
}
