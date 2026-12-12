// Self-update from the Track Fly website.
//   https://trackfly.stream/firmware/ssd1306/latest.json   (made by release_firmware.sh)
// Checked a minute after WiFi comes up and then once a day. With "auto update" on, a
// newer version is installed as soon as nothing plays. The .bin is checked against the
// manifest's SHA-256 before it is made bootable; settings (LittleFS) stay.
//
// The ESP8266 runs this in the loop (no tasks): the screen shows the progress while the
// download runs. HTTPS uses BearSSL with the ISRG roots. trackfly.stream does not do
// TLS "max fragment length", so BearSSL needs its full 16 KB receive buffer plus ~13 KB
// (context, certificate check, its own 6 KB stack): more than the ~34 KB this firmware
// has left in DRAM (0.1.0 ran out of memory a minute after every boot and restarted).
// The build therefore uses the "16KB cache + 48KB IRAM and 2nd heap" memory layout:
// BearSSL puts its buffers in the ~19 KB IRAM heap first. A check never starts unless
// both heaps have room, so a shortage only postpones it.
#include <WiFiClientSecureBearSSL.h>
#include <umm_malloc/umm_heap_select.h>
#include <bearssl/bearssl_hash.h>
#include "ca_certs.h"

#define MANIFEST_URL "https://trackfly.stream/firmware/ssd1306/latest.json"

static String updLatest, updUrl, updSha, updStatus = "Not checked yet";
static uint32_t updSize = 0;
static bool updWantCheck = false, updWantInstall = false, updInstalling = false;
static uint32_t updLastCheck = 0, updWifiSince = 0, updFailAt = 0;
static BearSSL::X509List *updTrust = nullptr;

bool updateBusy() { return updInstalling; }
String updateStatus() { return updStatus; }
String updateLatest() { return updLatest; }

static int vcmp(const String &a, const String &b) {
  int i = 0, j = 0;
  while (i < (int)a.length() || j < (int)b.length()) {
    long x = 0, y = 0;
    while (i < (int)a.length() && a[i] != '.') x = x * 10 + (isdigit(a[i]) ? a[i] - '0' : 0), i++;
    while (j < (int)b.length() && b[j] != '.') y = y * 10 + (isdigit(b[j]) ? b[j] - '0' : 0), j++;
    if (x != y) return x < y ? -1 : 1;
    i++; j++;
  }
  return 0;
}

static bool newer() { return updLatest.length() && vcmp(FW_VERSION, updLatest) < 0 && updUrl.length(); }

static void tlsSetup(BearSSL::WiFiClientSecure &tls) {
  if (!updTrust) updTrust = new BearSSL::X509List(TRACKFLY_CA);
  tls.setTrustAnchors(updTrust);
  tls.setBufferSizes(16384, 512);   // the server has no smaller fragments (MFLN probe said no)
}

// Room for a TLS connection? The 16.7 KB receive buffer goes to the IRAM heap when it
// fits there, else to DRAM; the rest (~13 KB incl. BearSSL's 6 KB stack) is always DRAM.
static bool tlsRoom(String &why) {
  uint32_t iram = 0;
#ifdef MMU_IRAM_HEAP
  { HeapSelectIram sel; iram = ESP.getMaxFreeBlockSize(); }
#endif
  uint32_t dram = ESP.getMaxFreeBlockSize(), dfree = ESP.getFreeHeap();
  bool ok = iram >= 16800 ? (dfree >= 16000 && dram >= 7000) : (dfree >= 33000 && dram >= 17500);
  why = "IRAM " + String(iram) + ", DRAM " + String(dfree) + " / " + String(dram);
  Serial.printf("update: memory %s -> %s\n", why.c_str(), ok ? "ok" : "too little, later");
  return ok;
}

static void doCheck() {
  if (time(nullptr) < 1700000000) { updStatus = "Waiting for the clock (needed for HTTPS)"; return; }
  String why;
  if (!tlsRoom(why)) { updStatus = "Waiting for memory (" + why + ")"; return; }
  BearSSL::WiFiClientSecure tls;
  tlsSetup(tls);
  HTTPClient http;
  http.setTimeout(8000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(tls, MANIFEST_URL)) { updStatus = "Website not reachable"; return; }
  int code = http.GET();
  if (code != 200) {
    updStatus = code == 404 ? "No firmware published yet" : "Website answered " + String(code);
    http.end();
    return;
  }
  String body = http.getString();
  http.end();
  JsonDocument filter;
  filter["releases"][0]["version"] = true;
  filter["releases"][0]["url"] = true;
  filter["releases"][0]["sha256"] = true;
  filter["releases"][0]["size"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, body, DeserializationOption::Filter(filter))) { updStatus = "Bad manifest"; return; }
  JsonObject r = doc["releases"][0];
  updLatest = r["version"] | "";
  updUrl = r["url"] | "";
  updSha = r["sha256"] | "";
  updSha.toLowerCase();
  updSize = r["size"] | 0;
  updStatus = newer() ? "Version " + updLatest + " available" : "Up to date";
  Serial.println("update check: " + updStatus);
}

extern bool fwLooksEsp8266(const uint8_t *b, size_t n);

static bool doInstall() {
  String why;
  if (!tlsRoom(why)) { updStatus = "Not enough memory to update (" + why + ")"; return false; }
  String head = "UPDATING TO v" + updLatest;
  uiProgress(head, -1);
  BearSSL::WiFiClientSecure tls;
  tlsSetup(tls);
  HTTPClient http;
  http.setTimeout(15000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(tls, updUrl)) { updStatus = "Download failed"; return false; }
  int code = http.GET();
  int len = http.getSize();
  if (code != 200 || len <= 0) { updStatus = "Download failed (" + String(code) + ")"; http.end(); return false; }
  if (!Update.begin(len, U_FLASH)) { updStatus = Update.getErrorString(); http.end(); return false; }

  br_sha256_context sha;
  br_sha256_init(&sha);
  WiFiClient *s = http.getStreamPtr();
  uint8_t buf[512];   // on the stack, only while downloading
  int got = 0, shown = -2;
  uint32_t lastData = millis();
  bool ok = true;
  while (got < len && ok) {
    size_t avail = s->available();
    if (!avail) {
      if (!http.connected() || millis() - lastData > 15000) { updStatus = "Download stopped"; ok = false; break; }
      delay(2);
      continue;
    }
    int n = s->readBytes(buf, min(avail, sizeof buf));
    if (n <= 0) continue;
    if (got == 0 && !fwLooksEsp8266(buf, n)) { updStatus = "Not a firmware for this board"; ok = false; break; }
    br_sha256_update(&sha, buf, n);
    if (Update.write(buf, n) != (size_t)n) { updStatus = Update.getErrorString(); ok = false; break; }
    got += n;
    lastData = millis();
    int pct = (int)((int64_t)got * 100 / len);
    if (pct != shown) { shown = pct; uiProgress(head, pct); }
    yield();
  }
  http.end();
  uint8_t digest[32];
  br_sha256_out(&sha, digest);
  if (ok) {
    char hex[65];
    for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", digest[i]);
    if (updSha.length() && updSha != hex) { updStatus = "Checksum mismatch, not installed"; ok = false; }
  }
  if (!ok) { Update.end(); return false; }   // end() without a full image: nothing is switched
  if (!Update.end(true)) { updStatus = Update.getErrorString(); return false; }
  return true;
}

void updateBegin() {}

void updateCheckNow() { if (wifiReady()) updWantCheck = true; }

bool updateInstallNow() {
  if (!newer() || updInstalling) return false;
  updWantInstall = true;
  return true;
}

void updateLoop(bool idle) {
  if (updWantInstall) {
    updWantInstall = false;
    updInstalling = true;
    mem("update start");
    bool ok = doInstall();
    updInstalling = false;
    if (ok) {
      String v = "v" + updLatest;
      uiMessage("Updated", v.c_str(), "Restarting");
      uiDrawNow();
      delay(800);
      ESP.restart();
    }
    updFailAt = millis();
    Serial.println("update failed: " + updStatus);
    uiShowMain();
    uiToast(updStatus);
    return;
  }
  if (!wifiReady()) { updWifiSince = 0; return; }
  if (!updWifiSince) updWifiSince = millis();
  bool due = updLastCheck ? millis() - updLastCheck > 24UL * 3600 * 1000 : millis() - updWifiSince > 60000;
  if (due || updWantCheck) {
    updWantCheck = false;
    doCheck();
    updLastCheck = millis();
    // the clock was not set yet, or memory was short: try again in 5 minutes rather than tomorrow
    if (updStatus.startsWith("Waiting")) updLastCheck = millis() - 24UL * 3600 * 1000 + 300000;
    return;
  }
  // Install by itself only after two quiet minutes, and not again soon after a failure.
  static uint32_t idleSince = 0;
  if (!idle) { idleSince = 0; return; }
  if (!idleSince) idleSince = millis();
  bool backoff = updFailAt && millis() - updFailAt < 6UL * 3600 * 1000;
  if (cfg.autoUpdate && newer() && !backoff && millis() - idleSince > 120000) updateInstallNow();
}
