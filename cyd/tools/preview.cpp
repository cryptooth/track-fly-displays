// Renders every screen to tools/preview/*.ppm with the firmware's own drawing code.
//   tools/preview.sh   (g++ and python3 with Pillow for the PNGs)
#include "../gfx.h"
#include "../screens.h"
#include <stdio.h>
#include <string.h>
#include <functional>

static uint16_t full[GFX_W * GFX_H];
static void render(std::function<void()> draw) {
  for (int y = 0; y < GFX_H; y += BAND_H) {
    gfx::begin(y);
    draw();
    memcpy(&full[y * GFX_W], gfx::band, sizeof gfx::band);
  }
}
static void save(const char *name) {
  char path[128]; snprintf(path, sizeof path, "tools/preview/%s.ppm", name);
  FILE *f = fopen(path, "wb");
  fprintf(f, "P6 %d %d 255\n", GFX_W, GFX_H);
  for (int i = 0; i < GFX_W * GFX_H; i++) {
    uint16_t c = full[i];
    uint8_t rgb[3] = {(uint8_t)((c >> 11) * 255 / 31), (uint8_t)(((c >> 5) & 63) * 255 / 63), (uint8_t)((c & 31) * 255 / 31)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}
static uint16_t art[screens::ART * screens::ART];

int main() {
  for (int y = 0; y < screens::ART; y++)
    for (int x = 0; x < screens::ART; x++) {
      int r = 40 + x * 180 / screens::ART, g = 30 + y * 60 / screens::ART, b = 120 - y * 80 / screens::ART;
      if ((x - 100) * (x - 100) + (y - 60) * (y - 60) < 900) { r = 250; g = 200; b = 60; }
      art[y * screens::ART + x] = gfx::rgb((r << 16) | (g << 8) | b);
    }
  screens::Now n;
  n.title = "Everything In Its Right Place"; n.artist = "Radiohead"; n.album = "Kid A";
  n.metaL = "ROON \xC2\xB7 LIVING ROOM \xC2\xB7 1/10"; n.elapsed = "1:23"; n.total = "4:11";
  n.progress = 0.33f; n.artPx = art; n.clock = "21:47";
  render([&] { screens::nowPlaying(n, 1000); }); save("1-playing");
  render([&] { screens::nowPlaying(n, 9000); }); save("1b-playing-scroll");
  screens::Now p = n; p.playing = false; p.metaL = "ROON \xC2\xB7 LIVING ROOM \xC2\xB7 PAUSED";
  render([&] { screens::nowPlaying(p, 1000); }); save("2-paused");
  screens::Now na = n; na.artPx = nullptr; na.title = "Kırık Kalpler Durağı"; na.artist = "Sezen Aksu"; na.album = "Gülümse";
  render([&] { screens::nowPlaying(na, 1000); }); save("3-no-cover-yet");
  screens::Now lg = n; lg.title = "Bohemian Rhapsody (Remastered 2011)"; lg.artist = "Queen"; lg.album = "A Night at the Opera (Deluxe Edition)";
  lg.metaL = "APPLE MUSIC \xC2\xB7 4/12";
  render([&] { screens::nowPlaying(lg, 1000); }); save("1c-long-title");
  screens::Now st = n; st.title = "Late Night Jazz"; st.artist = "Radio Swiss Jazz"; st.album = ""; st.progress = -1; st.total = "LIVE"; st.elapsed = "";
  st.metaL = "SPOTIFY";
  render([&] { screens::nowPlaying(st, 3000); }); save("1d-stream");
  screens::Now t = n; t.art = false;
  render([&] { screens::nowPlaying(t, 1000); }); save("4-text-only");
  screens::Now c = n; c.lower = false;
  screens::Panel pn; pn.target = "ROON \xC2\xB7 LIVING ROOM"; pn.playing = true; pn.volume = 42; pn.lit = 2;
  render([&] { screens::nowPlaying(c, 1000); screens::controls(pn, 1000); }); save("5-controls");
  screens::Card k; k.icon = screens::IC_VOLUME; k.head = "VOLUME"; k.big = "42"; k.bar = 42;
  render([&] { screens::nowPlaying(c, 1000); screens::card(k, 0); }); save("6-card-volume");
  screens::Clock cl; cl.time = "21:47"; cl.date = "TUE 08 DEC"; cl.note = "ROON \xC2\xB7 LIVING ROOM";
  cl.news = "Headline one goes here \xC2\xB7 Another headline about something";
  render([&] { screens::clock(cl, 5000); }); save("7-clock");
  render([&] { screens::message("Setup", "Join TRACK-FLY-3068", "password trackfly", "WIFI:T:WPA;S:TRACK-FLY-3068;P:trackfly;;", 0); }); save("8-setup");
  render([&] { screens::message("Connecting", "HomeWiFi", "", "", 0); }); save("8b-connecting");
  render([&] { screens::logo(1500, "v0.1.0"); }); save("9-logo");
  screens::Row r[5] = {{"WIFI", "HomeWiFi \xC2\xB7 -58 dBm"}, {"ADDRESS", "track-fly-3068.local"}, {"IP", "192.168.86.77"},
                       {"TRACK FLY", "192.168.86.251:8765"}, {"FOLLOWING", "Auto"}};
  render([&] { screens::status("Track Fly display", r, 5, "v0.2.0 \xC2\xB7 PRESS i TO CLOSE"); }); save("10-info");
  render([&] { screens::progress("UPDATING \xC2\xB7 DO NOT UNPLUG", 64); }); save("11-update");
  render([&] { screens::calibrate(0, 20, 20, "Tap the dot"); }); save("12-calibrate");
  {
    screens::SetRow rr[5];
    rr[0] = {"Brightness", "75%", 2, false}; rr[1] = {"Colours", "Track Fly", 2, false};
    rr[2] = {"Album cover", "", 1, true}; rr[3] = {"Upside down", "", 1, false}; rr[4] = {"Calibrate touch", "", 3, false};
    screens::SetPage sp; sp.title = "Screen"; sp.rows = rr; sp.n = 5; sp.page = 1; sp.pages = 5; sp.lit = 2;
    render([&] { screens::settings(sp); }); save("13-settings-screen");
    screens::SetRow ri[5];
    ri[0] = {"WIFI", "HomeWiFi \xC2\xB7 -58 dBm", 0, false}; ri[1] = {"ADDRESS", "track-fly-a850.local", 0, false};
    ri[2] = {"IP", "192.168.86.77", 0, false}; ri[3] = {"TRACK FLY", "192.168.86.251:8765", 0, false}; ri[4] = {"Follow", "Roon \xC2\xB7 Living Room", 2, false};
    screens::SetPage si; si.title = "Track Fly display"; si.rows = ri; si.n = 5; si.page = 0; si.pages = 5;
    render([&] { screens::settings(si); }); save("14-settings-info");
    screens::SetRow rd[5];
    rd[0] = {"FIRMWARE", "v0.2.1", 0, false}; rd[1] = {"Auto update", "", 1, true}; rd[2] = {"Check for update", "", 3, false};
    rd[3] = {"WiFi setup", "", 3, false}; rd[4] = {"Restart", "Tap again", 3, false};
    screens::SetPage sd; sd.title = "Device"; sd.rows = rd; sd.n = 5; sd.page = 4; sd.pages = 5;
    render([&] { screens::settings(sd); }); save("15-settings-device");
    screens::SetRow rn[5];
    rn[0] = {"Clock", "", 1, true}; rn[1] = {"Headlines", "", 1, false}; rn[2] = {"Scroll speed", "Normal", 2, false};
    rn[3] = {"Night 23-07", "", 1, true}; rn[4] = {"At night", "Dim", 2, false};
    screens::SetPage sn; sn.title = "When idle"; sn.rows = rn; sn.n = 5; sn.page = 3; sn.pages = 5;
    render([&] { screens::settings(sn); }); save("16-settings-idle");
  }
  return 0;
}
