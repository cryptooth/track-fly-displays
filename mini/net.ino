// WiFi (setup portal + home network), web UI, firmware upload, mDNS, clock.
#include <time.h>
#include <TZ.h>
#include "web_html.h"

extern Settings cfg;
extern Preferences prefs;
extern ESP8266WebServer server;
extern DNSServer dnsServer;

#define AP_PASS "trackfly"
#define CONNECT_TIMEOUT_MS 20000

enum NetMode { NET_IDLE, NET_CONNECTING, NET_STA, NET_AP };
static NetMode netMode = NET_IDLE;
static char apSsid[24];
static String savedSsid, savedPass;
static uint32_t connectStart = 0, showMainAt = 0, lastRetry = 0;

bool wifiReady() { return netMode == NET_STA && WiFi.status() == WL_CONNECTED; }
bool netInSetup() { return netMode == NET_AP; }

static String sanitizeHost(String s) {
  s.toLowerCase();
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') o += c;
  }
  while (o.startsWith("-")) o.remove(0, 1);
  while (o.endsWith("-")) o.remove(o.length() - 1);
  if (!o.length()) o = "track-fly-" + macSuffix();
  return o.substring(0, 31);
}

// A region's POSIX TZ string (daylight saving switches by itself), else the fixed offset.
static void applyClock() {
  if (cfg.tzp.length()) configTime(cfg.tzp.c_str(), "pool.ntp.org", "time.google.com");
  else configTime(cfg.tz, 0, "pool.ntp.org", "time.google.com");
}

// POSIX TZ from the web page: letters, digits, <>+-,./: only, at most 64 characters.
static String cleanTz(String p) {
  p.trim();
  if (p.length() > 64) return "";
  for (size_t i = 0; i < p.length(); i++)
    if (!isalnum((unsigned char)p[i]) && !strchr("<>+-,./:", p[i])) return "";
  return p;
}

static void startMdns() {
  MDNS.end();
  if (MDNS.begin(cfg.name.c_str())) MDNS.addService("http", "tcp", 80);
}

// The page is a few KB of flash text with two blanks to fill: sent in pieces straight from
// flash, never copied whole into the ESP8266's RAM.
static void sendPage(PGM_P page) {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html; charset=utf-8", "");
  String fw = FW_VERSION, feed = feedSaved();
  size_t len = strlen_P(page), at = 0;
  char buf[513];
  while (at < len) {
    size_t n = min((size_t)512, len - at);
    memcpy_P(buf, page + at, n);
    buf[n] = 0;
    // do not cut a placeholder in two: a "__" (or a lone '_' at the end) that may run past
    // this piece goes to the next one
    if (at + n < len) {
      for (size_t i = 0; i < n; i++) {
        if (buf[i] != '_') continue;
        if (!strncmp(buf + i, "__FW__", 6)) { i += 5; continue; }
        if (!strncmp(buf + i, "__FEED__", 8)) { i += 7; continue; }
        if (i + 8 > n && i > 0) { n = i; buf[n] = 0; break; }
      }
    }
    String part(buf);
    part.replace("__FW__", fw);
    part.replace("__FEED__", feed);
    server.sendContent(part);
    at += n;
  }
  server.sendContent("");
}

// ---------------- Modes ----------------
static void beginConnect() {
  netMode = NET_CONNECTING;
  connectStart = millis();
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.hostname(cfg.name.c_str());
  WiFi.setSleepMode(WIFI_NONE_SLEEP);   // answers the web page and the feed at once
  WiFi.setAutoReconnect(true);
  WiFi.begin(savedSsid.c_str(), savedPass.c_str());
  uiMessage("Connecting", savedSsid.c_str());
}

static void onConnected() {
  netMode = NET_STA;
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  startMdns();
  applyClock();
  String host = cfg.name + ".local", ip = WiFi.localIP().toString();
  uiMessage("Connected", host.c_str(), ip.c_str());
  showMainAt = millis() + 4000;
  feedKick();
  Serial.println("WiFi OK " + ip);
  mem("connected");
}

static void startSetupPortal(const char *why) {
  netMode = NET_AP;
  WiFi.disconnect(false);          // drop the home network while the portal is open
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(apSsid, AP_PASS);
  dnsServer.start(53, "*", WiFi.softAPIP());
  lastRetry = millis();
  String l1 = String("Join ") + apSsid, l2 = "password " AP_PASS;
  String qr = String("WIFI:T:WPA;S:") + apSsid + ";P:" AP_PASS ";;";
  uiMessage(why, l1.c_str(), l2.c_str(), qr.c_str());
  Serial.printf("Setup portal %s\n", apSsid);
  mem("setup portal");
}

// ---------------- Web handlers ----------------
static bool requireAuth() {
  if (netMode == NET_AP || cfg.webPass.length() == 0) return true;
  if (server.authenticate("admin", cfg.webPass.c_str())) return true;
  server.requestAuthentication();
  return false;
}

static void handleRoot() {
  if (!requireAuth()) return;
  sendPage(netMode == NET_AP ? SETUP_HTML : CONTROL_HTML);
}

static void handleScan() {
  int n = WiFi.scanNetworks(false, false);
  for (int t = 0; n <= 0 && t < 2; t++) { WiFi.scanDelete(); delay(300); n = WiFi.scanNetworks(false, false); }
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (int i = 0; i < n; i++) {
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = WiFi.SSID(i);
    o["rssi"] = WiFi.RSSI(i);
    o["lock"] = WiFi.encryptionType(i) != ENC_TYPE_NONE;
  }
  WiFi.scanDelete();
  String out; serializeJson(doc, out);
  server.send(200, "application/json", out);
}

void netSaveWifi(const String &ssid, const String &pass) {
  Serial.printf("Saving WiFi '%s'\n", ssid.c_str());
  prefs.begin("wifi", false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
  savedSsid = ssid; savedPass = pass;
  dnsServer.stop();
  WiFi.softAPdisconnect(true);
  beginConnect();
}

static void handleWifiSave() {
  String ssid = server.arg("ssid");
  if (!ssid.length()) { server.send(400, "text/plain", "network name is empty"); return; }
  if (server.hasArg("feed") && server.arg("feed").length()) { feedChosen(server.arg("feed"), "", false); settingsSave(); }
  server.send(200, "text/plain", "OK");
  delay(300);
  netSaveWifi(ssid, server.arg("pass"));
}

static void handleState() {
  if (!requireAuth()) return;
  NowPlaying n; uint32_t rev;
  feedTake(n, rev);
  Target tg[12]; int tc = feedTargets(tg, 12);
  JsonDocument doc;
  doc["fw"] = FW_VERSION;
  doc["heap"] = ESP.getFreeHeap();
  doc["uptime"] = millis() / 1000;
  doc["time"] = (uint32_t)time(nullptr);
  doc["name"] = cfg.name;
  doc["mac"] = WiFi.macAddress();
  doc["ip"] = WiFi.localIP().toString();
  doc["ssid"] = WiFi.SSID();
  doc["rssi"] = WiFi.RSSI();
  doc["feed"] = feedSaved();            // the primary's address
  doc["active"] = feedBase();           // the one read now (a backup while the primary is away)
  doc["primary"] = cfg.primary;
  doc["backup"] = feedBackupName();
  doc["searching"] = feedSearching();
  {
    TfFound fl[6]; int fc = feedFound(fl, 6);
    JsonArray fa = doc["found"].to<JsonArray>();   // Track Fly instances seen by the last search
    for (int k = 0; k < fc; k++) { JsonObject f = fa.add<JsonObject>(); f["name"] = fl[k].name; f["url"] = fl[k].base; }
  }
  doc["zone"] = cfg.zone;
  doc["source"] = cfg.source;
  doc["bright"] = cfg.bright;
  doc["flip"] = cfg.flip;
  doc["night"] = cfg.night;
  doc["nightFrom"] = cfg.nightFrom;
  doc["nightTo"] = cfg.nightTo;
  doc["nightMode"] = cfg.nightMode;
  doc["tz"] = cfg.tz;
  doc["tzp"] = cfg.tzp;
  doc["speed"] = cfg.speed;
  doc["newsOn"] = cfg.newsOn;
  doc["miniClock"] = cfg.miniClock;
  doc["reset"] = ESP.getResetReason();
  doc["newsUrl"] = cfg.newsUrl;
  doc["newsN"] = cfg.newsN;
  doc["newsStatus"] = newsStatus();
  doc["show"] = cfg.show;
  doc["autoUpdate"] = cfg.autoUpdate;
  doc["panel"] = cfg.panel;
  doc["latest"] = updateLatest();
  doc["updStatus"] = updateStatus();
  doc["hasPass"] = cfg.webPass.length() > 0;
  JsonArray s = doc["targets"].to<JsonArray>();   // the "Follow" menu
  for (int i = 0; i < tc; i++) {
    if (!tg[i].source.length() && !tg[i].zone.length()) continue;   // "Auto" is added by the page
    JsonObject t = s.add<JsonObject>();
    t["label"] = tg[i].zone.length() ? "Roon \xC2\xB7 " + tg[i].zone : tg[i].label;
    t["source"] = tg[i].zone.length() ? String("") : tg[i].source;
    t["zone"] = tg[i].zone;
  }
  JsonObject o = doc["now"].to<JsonObject>();
  o["reachable"] = n.reachable;
  o["state"] = n.state;
  o["title"] = n.title;
  o["artist"] = n.artist;
  o["text"] = n.text;
  o["source"] = n.source;
  o["zone"] = n.zone;
  String out; serializeJson(doc, out);
  server.send(200, "application/json", out);
}

static void handleSettings() {
  if (!requireAuth()) return;
  if (server.hasArg("search")) { feedSearch(); server.send(200, "text/plain", "OK"); return; }
  if (server.hasArg("feed"))   feedChosen(server.arg("feed"), server.arg("primary"), server.hasArg("primary"));
  if (server.hasArg("zone"))   { cfg.zone = server.arg("zone"); cfg.zone.trim(); }
  if (server.hasArg("source")) cfg.source = server.arg("source");
  if (server.hasArg("bright")) cfg.bright = constrain(server.arg("bright").toInt(), 0, 3);
  if (server.hasArg("flip"))   cfg.flip = server.arg("flip") == "1";
  if (server.hasArg("night"))     cfg.night = server.arg("night") == "1";
  if (server.hasArg("nightFrom")) cfg.nightFrom = constrain(server.arg("nightFrom").toInt(), 0, 1439);
  if (server.hasArg("nightTo"))   cfg.nightTo = constrain(server.arg("nightTo").toInt(), 0, 1439);
  if (server.hasArg("nightMode")) cfg.nightMode = constrain(server.arg("nightMode").toInt(), 0, 1);
  if (server.hasArg("tz"))  cfg.tz = constrain(server.arg("tz").toInt(), -43200, 50400);
  if (server.hasArg("tzp")) cfg.tzp = cleanTz(server.arg("tzp"));   // empty: the fixed offset tz
  if (server.hasArg("tz") || server.hasArg("tzp")) applyClock();
  if (server.hasArg("name")) {
    String nm = sanitizeHost(server.arg("name"));
    if (nm != cfg.name) { cfg.name = nm; startMdns(); }
  }
  if (server.hasArg("newsUrl")) {
    String u = server.arg("newsUrl"); u.trim();
    if (u.length() && !u.startsWith("http://") && !u.startsWith("https://")) u = "https://" + u;
    cfg.newsUrl = u.substring(0, 300);
  }
  if (server.hasArg("newsOn")) cfg.newsOn = server.arg("newsOn") == "1" && cfg.newsUrl.length();
  if (server.hasArg("newsN"))  cfg.newsN = constrain(server.arg("newsN").toInt(), 1, 30);
  if (server.hasArg("newsOn") || server.hasArg("newsUrl")) newsRefresh();
  if (server.hasArg("speed")) cfg.speed = constrain(server.arg("speed").toInt(), 0, 3);
  if (server.hasArg("show"))  cfg.show = (uint16_t)server.arg("show").toInt();
  if (server.hasArg("miniClock")) cfg.miniClock = server.arg("miniClock") == "1";
  if (server.hasArg("autoUpdate")) cfg.autoUpdate = server.arg("autoUpdate") == "1";
  if (server.hasArg("wpass") && server.arg("wpass").length()) cfg.webPass = server.arg("wpass");
  if (server.hasArg("nopass")) cfg.webPass = "";
  bool rewire = server.hasArg("panel") && (uint8_t)constrain(server.arg("panel").toInt(), 0, 1) != cfg.panel;
  if (rewire) cfg.panel = constrain(server.arg("panel").toInt(), 0, 1);
  settingsSave();
  uiApplySettings();
  feedKick();
  server.send(200, "text/plain", "OK");
  if (rewire) { delay(400); ESP.restart(); }   // the controller is set up at start
}

static void handleUpdateCheck() {
  if (!requireAuth()) return;
  updateCheckNow();
  server.send(200, "text/plain", "OK");
}

static void handleUpdateInstall() {
  if (!requireAuth()) return;
  server.send(200, "text/plain", updateInstallNow() ? "OK" : "nothing to install");
}

static void handleForget() {
  if (!requireAuth()) return;
  prefs.begin("wifi", false); prefs.clear(); prefs.end();
  server.send(200, "text/plain", "OK");
  delay(400);
  ESP.restart();
}

static void handleFactory() {
  if (!requireAuth()) return;
  Preferences::eraseAll();
  WiFi.disconnect(true);           // and the network the ESP8266 keeps by itself
  server.send(200, "text/plain", "OK");
  delay(400);
  ESP.restart();
}

// Firmware upload (multipart field "fw"). Only ESP8266 images are taken: an Arduino ESP8266
// .bin starts with its eboot loader, whose entry point (bytes 4-7) is in the ESP8266's IRAM
// at 0x4010xxxx; ESP32 images jump to other addresses. The Updater also checks the flash size.
bool fwLooksEsp8266(const uint8_t *b, size_t n) {
  if (n < 8 || b[0] != 0xE9) return false;
  uint32_t entry = b[4] | (b[5] << 8) | (b[6] << 16) | ((uint32_t)b[7] << 24);
  return entry >= 0x40100000 && entry < 0x40110000;
}
static bool fwAuth = false;
static String fwErr;
static int fwTotal = 0;

static void handleUpdateUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    fwErr = "";
    fwAuth = netMode == NET_AP || cfg.webPass.length() == 0 || server.authenticate("admin", cfg.webPass.c_str());
    if (!fwAuth) { fwErr = "not authorized"; return; }
    fwTotal = up.contentLength;   // the whole request: the file plus a little form framing
    uiProgress("UPDATING \xC2\xB7 DO NOT UNPLUG", fwTotal > 0 ? 0 : -1);
    uint32_t room = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
    if (!Update.begin(room, U_FLASH)) fwErr = Update.getErrorString();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!fwAuth || fwErr.length()) return;
    if (up.totalSize == 0 && up.currentSize >= 16) {
      if (up.buf[0] != 0xE9) { fwErr = "not a firmware file"; Update.end(); return; }
      if (!fwLooksEsp8266(up.buf, up.currentSize)) {
        fwErr = "this firmware is for another board (this one is an ESP8266)"; Update.end(); return;
      }
    }
    if (Update.write(up.buf, up.currentSize) != up.currentSize) fwErr = Update.getErrorString();
    if (fwTotal > 0) uiProgress("UPDATING \xC2\xB7 DO NOT UNPLUG", min(99, (int)((up.totalSize + up.currentSize) * 100LL / fwTotal)));
  } else if (up.status == UPLOAD_FILE_END) {
    if (!fwAuth || fwErr.length()) return;
    if (!Update.end(true)) fwErr = Update.getErrorString();
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.end(); fwErr = "upload aborted";
  }
}

static void handleUpdateDone() {
  if (!fwAuth) { server.requestAuthentication(); return; }
  if (fwErr.length() || !Update.isFinished()) {
    server.send(500, "text/plain", fwErr.length() ? fwErr : String("incomplete"));
    uiShowMain();
    return;
  }
  server.send(200, "text/plain", "OK");
  uiMessage("Updated", "Restarting");
  uiDrawNow();
  delay(600);
  ESP.restart();
}

static void handleNotFound() {
  if (netMode == NET_AP) {   // captive portal: send everything to the setup page
    server.sendHeader("Location", "http://192.168.4.1/", true);
    server.send(302, "text/plain", "");
  } else {
    server.send(404, "text/plain", "not found");
  }
}

// ---------------- Public ----------------
void netBegin() {
  String sfx = macSuffix(); sfx.toUpperCase();
  snprintf(apSsid, sizeof(apSsid), "TRACK-FLY-%s", sfx.c_str());   // same 4 digits as the .local name
  prefs.begin("wifi", true);
  savedSsid = prefs.getString("ssid", "");
  savedPass = prefs.getString("pass", "");
  prefs.end();

  WiFi.mode(WIFI_STA);
  if (!savedSsid.length()) {
    // Nothing saved by us yet: reuse the network the ESP8266 itself remembers
    // (e.g. from an earlier firmware on this board, like the LED scroller).
    struct station_config sc;
    if (wifi_station_get_config_default(&sc) && sc.ssid[0]) {
      char ss[33] = {0}, pw[65] = {0};
      memcpy(ss, sc.ssid, 32); memcpy(pw, sc.password, 64);
      savedSsid = ss; savedPass = pw;
      Serial.println("Using stored WiFi " + savedSsid);
    }
  }
  server.on("/", HTTP_GET, handleRoot);
  server.on("/scan", HTTP_GET, handleScan);
  server.on("/wifi", HTTP_POST, handleWifiSave);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/settings", HTTP_POST, handleSettings);
  server.on("/api/update-check", HTTP_POST, handleUpdateCheck);
  server.on("/api/update-install", HTTP_POST, handleUpdateInstall);
  server.on("/forget", HTTP_POST, handleForget);
  server.on("/factory", HTTP_POST, handleFactory);
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.onNotFound(handleNotFound);
  server.begin();

  if (!savedSsid.length()) startSetupPortal("Setup");
  else beginConnect();
}

void netLoop() {
  server.handleClient();
  if (netMode == NET_STA) MDNS.update();
  switch (netMode) {
    case NET_CONNECTING:
      if (WiFi.status() == WL_CONNECTED) onConnected();
      else if (millis() - connectStart > CONNECT_TIMEOUT_MS) {
        String why = "No " + savedSsid;
        startSetupPortal(why.c_str());
      }
      break;
    case NET_AP:
      dnsServer.processNextRequest();
      // The saved network may come back (router restart): retry while nobody uses the portal.
      if (savedSsid.length() && millis() - lastRetry > 180000) {
        lastRetry = millis();
        if (WiFi.softAPgetStationNum() == 0) {
          WiFi.begin(savedSsid.c_str(), savedPass.c_str());
          connectStart = millis();
        }
      }
      if (savedSsid.length() && WiFi.status() == WL_CONNECTED) onConnected();
      break;
    case NET_STA: {
      if (showMainAt && millis() > showMainAt) { showMainAt = 0; uiShowMain(); }
      feedApplyDiscovery();   // a search found the primary elsewhere, or a backup
    }
      break;
    default: break;
  }
}

void netStartSetup() {
  if (netMode != NET_AP) startSetupPortal("Setup");
}
