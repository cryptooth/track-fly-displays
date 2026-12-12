// Renders the SSD1306 screens to PNG on a computer, using the firmware's own drawing code.
//   tools/preview.sh            -> tools/preview/*.png
#include "../gfx.h"
#include "../screens.h"
#include <zlib.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include <string>

static const int S = 5;   // screen pixel -> 4x4 image pixels (with a dark gap, like a real OLED)

static void put32(std::vector<uint8_t> &v, uint32_t x) { for (int i = 3; i >= 0; i--) v.push_back(x >> (i * 8)); }
static void chunk(FILE *f, const char *type, const std::vector<uint8_t> &data) {
  std::vector<uint8_t> c; put32(c, data.size());
  std::vector<uint8_t> body(type, type + 4); body.insert(body.end(), data.begin(), data.end());
  c.insert(c.end(), body.begin(), body.end());
  put32(c, crc32(0, body.data(), body.size()));
  fwrite(c.data(), 1, c.size(), f);
}

static void save(const std::string &name) {
  const int W = GFX_W * S + 2 * 24, H = GFX_H * S + 2 * 24;
  std::vector<uint8_t> raw;
  for (int y = 0; y < H; y++) {
    raw.push_back(0);
    for (int x = 0; x < W; x++) {
      int sx = (x - 24) / S, sy = (y - 24) / S;
      uint8_t r = 12, g = 12, b = 13;   // panel glass
      if (x >= 24 && y >= 24 && sx < GFX_W && sy < GFX_H && (x - 24) % S != S - 1 && (y - 24) % S != S - 1) {
        // white SSD1306: lit or dark
        if (gfx::get(sx, sy)) { r = 236; g = 240; b = 255; } else { r = 18; g = 18; b = 19; }
      }
      raw.push_back(r); raw.push_back(g); raw.push_back(b);
    }
  }
  uLongf zl = compressBound(raw.size());
  std::vector<uint8_t> z(zl);
  compress2(z.data(), &zl, raw.data(), raw.size(), 9);
  z.resize(zl);
  FILE *f = fopen(("tools/preview/" + name + ".png").c_str(), "wb");
  const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  fwrite(sig, 1, 8, f);
  std::vector<uint8_t> ihdr; put32(ihdr, W); put32(ihdr, H);
  ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});
  chunk(f, "IHDR", ihdr); chunk(f, "IDAT", z); chunk(f, "IEND", {});
  fclose(f);
  printf("tools/preview/%s.png\n", name.c_str());
}

int main() {
  screens::Now n;
  n.title = "Wish You Were Here";
  n.artist = "Pink Floyd";
  n.album = "Wish You Were Here";
  n.metaL = "ROON \xC2\xB7 KITCHEN \xC2\xB7 4/5";
  n.metaR = "2:41 / 5:34";
  n.progress = 161.0f / 334;
  screens::nowPlaying(n, 0); save("1-playing");
  n.battery = 72; screens::nowPlaying(n, 0); save("1b-battery"); n.battery = -1;

  n.playing = false;
  screens::nowPlaying(n, 0); save("2-paused");

  n.playing = true;
  n.title = "Shine On You Crazy Diamond (Parts I\xE2\x80\x93V)";
  n.artist = "Pink Floyd"; n.album = "Wish You Were Here (2011 Remaster)";
  n.metaL = "APPLE MUSIC \xC2\xB7 1/5"; n.metaR = "0:52 / 13:31"; n.progress = 52.0f / 811;
  screens::nowPlaying(n, 5200); save("3-scrolling");
  n.speed = 3; screens::nowPlaying(n, 60000); save("3b-scroll-off"); n.speed = 1;
  screens::miniClock("21:47", 60, 38); save("6c-mini-clock");

  n.title = "\xC4\xB0stanbul\xE2\x80\x99u Dinliyorum";   // Istanbul'u Dinliyorum with Turkish I
  n.artist = "Zeki M\xC3\xBCren"; n.album = "Gazeller"; n.metaL = "SPOTIFY"; n.metaR = "1:05 / 3:58";
  n.progress = 65.0f / 238;
  screens::nowPlaying(n, 0); save("4-turkish");

  n.title = "Radio Paradise \xE2\x80\x94 Main Mix"; n.artist = "Radio Paradise"; n.album = "";
  n.metaL = "ROON \xC2\xB7 DAC"; n.metaR = "LIVE"; n.progress = -1;
  screens::nowPlaying(n, 12000); save("5-stream");

  screens::Clock c; c.time = "21:08"; c.date = "TUE 17 NOV"; c.note = "ROON \xC2\xB7 DAC";
  screens::clock(c, 0); save("6-clock");
  c.battery = 35; screens::clock(c, 0); save("6c-clock-battery"); c.battery = -1;
  c.news = "Ukrayna Devlet Ba\xC5\x9Fkan\xC4\xB1 Zelenskiy\xE2\x80\x99" "den \xE2\x80\x98NATO\xE2\x80\x99 a\xC3\xA7\xC4\xB1klamas\xC4\xB1   \xE2\x80\xA2   Galatasaray farkl\xC4\xB1, T\xC3\xBCrkiye'nin en iyi tak\xC4\xB1m\xC4\xB1";
  screens::clock(c, 9000); save("6b-clock-news");

  screens::message("Setup", "Join TRACK-FLY-3068", "password trackfly", "WIFI:T:WPA;S:TRACK-FLY-3068;P:trackfly;;", 0);
  save("7-setup");

  screens::message("Connected", "track-fly-3068.local", "192.168.1.42", nullptr, 0); save("8-connected");

  screens::logo(2000); save("9-logo");
  n.title = "Wish You Were Here"; n.artist = "Pink Floyd"; n.album = "Wish You Were Here";
  n.metaL = "ROON \xC2\xB7 KITCHEN \xC2\xB7 4/5"; n.metaR = "VOLUME 42"; n.progress = 0.48f; n.volume = 42;
  screens::nowPlaying(n, 0); save("10-volume");
  screens::info("Wish You Were Here", "Pink Floyd", "ROON \xC2\xB7 KITCHEN \xC2\xB7 4/5 \xC2\xB7 VOL 42",
                "192.168.1.42 \xC2\xB7 v0.2.0");
  save("11-info");
  // 0.6: full-screen cards, the paused screen, battery corners
  { screens::Now p; p.title = "Wish You Were Here"; p.artist = "Pink Floyd"; p.playing = false; p.battery = 64;
    screens::paused(p, 0); save("12-paused-full");
    p.title = "Shine On You Crazy Diamond (Parts I\xE2\x80\x93V)"; p.charging = true; screens::paused(p, 0); save("12b-paused-long"); }
  { screens::Card k;
    k.icon = screens::IC_PAUSE; k.head = "PAUSE"; k.big = "Wish You Were Here"; screens::card(k, 0); save("13-card-pause");
    k = screens::Card(); k.icon = screens::IC_NEXT; k.big = "Next"; screens::card(k, 0); save("13b-card-next");
    k = screens::Card(); k.icon = screens::IC_VOLUME; k.head = "VOLUME"; k.big = "42"; k.bar = 42; screens::card(k, 0); save("13c-card-volume");
    k = screens::Card(); k.icon = screens::IC_BRIGHT; k.head = "BRIGHTNESS"; k.big = "High"; k.bar = 75; screens::card(k, 0); save("13d-card-bright");
    k = screens::Card(); k.icon = screens::IC_ZONE; k.head = "FOLLOWING"; k.big = "Roon \xC2\xB7 Living Room"; screens::card(k, 0); save("13e-card-zone");
    k = screens::Card(); k.icon = screens::IC_BATTERY; k.head = "BATTERY LOW"; k.big = "14 %"; k.battery = 14; screens::card(k, 0); save("13f-card-battery");
    k = screens::Card(); k.icon = screens::IC_PLUG; k.head = "CHARGING"; k.big = "62 %"; screens::card(k, 0); save("13g-card-charging");
    k = screens::Card(); k.icon = screens::IC_WARN; k.head = "PLAY / PAUSE"; k.big = "Track Fly not reachable"; screens::card(k, 0); save("13h-card-unreachable");
    k = screens::Card(); k.icon = screens::IC_MOON; k.head = "SLEEP TIMER"; k.big = "30 min"; screens::card(k, 0); save("13i-card-sleep"); }
  { screens::Clock c2; c2.time = "21:08"; c2.date = "TUE 17 NOV"; c2.note = "ROON \xC2\xB7 DAC"; c2.battery = 80; c2.charging = true;
    screens::setShift(16, 6); c2.corner = 3; screens::clock(c2, 0); save("14-clock-battery-corner");
    screens::setShift(-16, -6); c2.corner = 0; c2.charging = false; screens::clock(c2, 0); save("14b-clock-battery-corner");
    screens::setShift(0, 0); }
  screens::logo(2000, "v0.6.0"); save("9b-logo-version");
  { screens::Row r[4];
    r[0].label = "IP"; r[0].value = "192.168.86.227";
    r[1].label = "WIFI"; r[1].value = "-57 dBm"; r[1].right = "v0.1.0";
    r[2].label = "SCREEN"; r[2].value = "50 %";
    r[3].label = "SLEEP"; r[3].value = "25 MIN";
    screens::status(r, 4); save("11b-status"); }
  screens::progress("UPDATING TO v0.6.1", 42); save("15-update-progress");
  return 0;
}
