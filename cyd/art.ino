// Album cover. Track Fly serves the current cover at <feed>/artwork?... (artwork_url in
// /now, a JPEG of up to 640 px). It is decoded straight from the socket by the JPEG
// decoder in the ESP32's ROM (TJpgDec, 1/2, 1/4, 1/8 scaling) into one 160x160 RGB565
// buffer (50 KB, only while covers are on). Runs in the feed task; the screen reads the
// buffer under a lock and shows the placeholder while a new cover is being decoded.

#include "screens.h"

extern Settings cfg;

static const int ART = screens::ART;
static uint16_t *artBuf = nullptr;
static bool artOk = false;                // artBuf holds the current cover (guarded by artMux)
static SemaphoreHandle_t artMux;
static String artUrlNow;                  // feed task only
static uint32_t artFailAt = 0;

struct ArtIo {
  WiFiClient *s;
  int left;                               // bytes still to come, -1 unknown
  uint32_t lastData;
  int sw, sh, dw, dh, ox, oy;             // scaled source size, box inside ART x ART
};

static void artInit() { if (!artMux) artMux = xSemaphoreCreateMutex(); }

static void setOk(bool ok) {
  artInit();
  xSemaphoreTake(artMux, portMAX_DELAY);
  artOk = ok;
  xSemaphoreGive(artMux);
}

const uint16_t *artLock() {
  artInit();
  xSemaphoreTake(artMux, portMAX_DELAY);
  return artOk ? artBuf : nullptr;
}
void artUnlock() { xSemaphoreGive(artMux); }

void artRelease() {
  artInit();
  xSemaphoreTake(artMux, portMAX_DELAY);
  artOk = false;
  free(artBuf);
  artBuf = nullptr;
  xSemaphoreGive(artMux);
  artUrlNow = "";               // fetched again when it is wanted
}

static unsigned int artIn(JDEC *jd, uint8_t *buf, unsigned int n) {
  ArtIo *a = (ArtIo *)jd->device;
  uint8_t skip[64];
  unsigned int got = 0;
  while (got < n && a->left != 0) {
    int av = a->s->available();
    if (av <= 0) {
      if (!a->s->connected() || millis() - a->lastData > 4000) break;
      delay(2);
      continue;
    }
    int want = n - got;
    if (want > av) want = av;
    if (a->left > 0 && want > a->left) want = a->left;
    if (!buf && want > (int)sizeof skip) want = sizeof skip;
    int r = a->s->read(buf ? buf + got : skip, want);
    if (r <= 0) break;
    got += r;
    if (a->left > 0) a->left -= r;
    a->lastData = millis();
  }
  return got;
}

// A block of decoded pixels (RGB888) -> nearest-neighbour into the ART box.
static unsigned int artOut(JDEC *jd, void *bitmap, JRECT *r) {
  ArtIo *a = (ArtIo *)jd->device;
  const uint8_t *p = (const uint8_t *)bitmap;
  int bw = r->right - r->left + 1;
  for (int sy = r->top; sy <= r->bottom; sy++) {
    int dy0 = sy * a->dh / a->sh, dy1 = (sy + 1) * a->dh / a->sh;
    for (int sx = r->left; sx <= r->right; sx++) {
      const uint8_t *q = p + ((sy - r->top) * bw + (sx - r->left)) * 3;
      uint16_t c = ((q[0] & 0xF8) << 8) | ((q[1] & 0xFC) << 3) | (q[2] >> 3);
      int dx0 = sx * a->dw / a->sw, dx1 = (sx + 1) * a->dw / a->sw;
      for (int dy = dy0; dy < dy1; dy++) {
        int y = dy + a->oy;
        if ((unsigned)y >= (unsigned)ART) continue;
        for (int dx = dx0; dx < dx1; dx++) {
          int x = dx + a->ox;
          if ((unsigned)x < (unsigned)ART) artBuf[y * ART + x] = c;
        }
      }
    }
  }
  return 1;
}

// Called by the feed task after every /now. Fetches only when the cover changed (or a
// failed one is 20 s old).
void artFetch(const String &url) {
  if (!cfg.art) { if (artBuf) artRelease(); return; }
  if (url == artUrlNow && !(artFailAt && millis() - artFailAt > 20000)) return;
  bool same = url == artUrlNow;
  artUrlNow = url;
  artFailAt = 0;
  if (!same) setOk(false);
  if (!url.length()) return;
  if (!artBuf) {
    artBuf = (uint16_t *)malloc(ART * ART * 2);
    if (!artBuf) { Serial.println("art: no memory"); artFailAt = millis() | 1; return; }
  }
  setOk(false);                           // the screen shows the placeholder while we write
  String full = url.startsWith("http") ? url : feedBase() + url;
  // Ask for a cover already at our size (Track Fly 1.11.3 / Server 1.2.8: ~14 KB instead of ~200 KB);
  // older versions ignore the parameter and send the 640 px one.
  full += (full.indexOf('?') < 0 ? "?" : "&");
  full += "size=" + String(ART);
  WiFiClient client;
  HTTPClient http;
  http.useHTTP10(true);                   // no chunked framing in the stream
  http.setConnectTimeout(2500);
  http.setTimeout(4000);
  JRESULT r = JDR_INP;
  if (http.begin(client, full)) {
    http.addHeader("X-TrackFly-Device", cfg.name + ";" FW_VERSION ";" + WiFi.macAddress() + ";" DEVICE_KIND);
    int code = http.GET();
    if (code == 200) {
      ArtIo a{http.getStreamPtr(), http.getSize(), millis(), 0, 0, 0, 0, 0, 0};
      static uint8_t work[4096];
      JDEC jd;
      r = jd_prepare(&jd, artIn, work, sizeof work, &a);
      if (r == JDR_OK) {
        int w = jd.width, h = jd.height, big = max(w, h);
        uint8_t sc = 0;
        while (sc < 3 && (big >> (sc + 1)) >= ART) sc++;
        a.sw = max(1, w >> sc); a.sh = max(1, h >> sc);
        int s = max(a.sw, a.sh);
        a.dw = a.sw * ART / s; a.dh = a.sh * ART / s;
        a.ox = (ART - a.dw) / 2; a.oy = (ART - a.dh) / 2;
        for (int i = 0; i < ART * ART; i++) artBuf[i] = screens::P.bg;   // letterbox
        uint32_t t0 = millis();
        r = jd_decomp(&jd, artOut, sc);
        Serial.printf("art: %dx%d 1/%d in %lu ms -> %d\n", w, h, 1 << sc, millis() - t0, (int)r);
      } else Serial.printf("art: not a JPEG I can read (%d)\n", (int)r);
    } else Serial.printf("art: HTTP %d\n", code);
    http.end();
  }
  if (r == JDR_OK) setOk(true);
  else artFailAt = millis() | 1;
}
