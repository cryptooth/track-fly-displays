// What each screen looks like. Plain C++ (no Arduino): every frame is a pure function
// of the inputs and the time, so tools/preview.cpp can render the same pixels on a Mac.
#pragma once
#include <stdint.h>

namespace screens {

struct Now {
  const char *title = "", *artist = "", *album = "";
  const char *metaL = "";       // top left: source / zone / place in the album
  const char *metaR = "";       // top right: elapsed / total
  bool playing = true;          // false = paused
  float progress = -1;          // 0..1, < 0 = unknown length (stream)
  bool dots = true;             // dot row at the bottom
  uint32_t since = 0;           // ms when this track appeared (scrolling starts from here)
  uint8_t speed = 1;            // scroll speed 0 slow, 1 normal, 2 fast
  int volume = -1;              // 0..100: the dot row shows the volume instead of progress
  int battery = -1;             // 0..100: battery at the top right, -1 = none
  bool charging = false;        // a plug mark beside the battery
};

struct Clock {
  const char *time = "", *date = "", *note = "";   // note: e.g. the followed zone
  bool seconds = false;         // colon blink phase
  const char *news = "";        // headlines gliding along the bottom ("" = none)
  uint8_t speed = 1;            // their pace: 0 slow, 1 normal, 2 fast
  int battery = -1;             // 0..100: battery in a corner, -1 = none
  bool charging = false;
  uint8_t corner = 1;           // where the battery sits: 0 top left, 1 top right, 2 bottom left, 3 bottom right
};

// Full screen for a moment: what a key did, the volume, a warning. An icon on the left,
// a small heading, one big line, and a row of dots as a bar (0..100, -1 = none).
enum Icon : uint8_t { IC_NONE, IC_PREV, IC_PLAY, IC_PAUSE, IC_NEXT, IC_VOLUME, IC_BRIGHT, IC_ZONE,
                      IC_BATTERY, IC_PLUG, IC_WARN, IC_MOON };
struct Card {
  const char *head = "", *big = "";
  uint8_t icon = IC_NONE;
  int bar = -1;
  int battery = -1;             // for IC_BATTERY: the level drawn inside the big cell
};

void nowPlaying(const Now &n, uint32_t ms);
void clock(const Clock &c, uint32_t ms);
// Paused: only the title and the artist, large, beside a big pause mark.
void paused(const Now &n, uint32_t ms);
// A new track: the same two big lines without the mark, for the first seconds.
void newTrack(const Now &n, uint32_t ms);
void card(const Card &c, uint32_t ms);
// Burn-in care after a long idle: just the time, small, somewhere on the screen.
void miniClock(const char *time, int x, int y);
// Title + up to two lines; with qr (a QR payload) the code sits on the right.
void message(const char *title, const char *line1, const char *line2, const char *qr, uint32_t ms);
void logo(uint32_t ms, const char *version = "");
// Track details on demand (a key): a heading and up to three small lines.
void info(const char *title, const char *l1, const char *l2, const char *l3);
void toast(const char *s);
// Device status (the Info key): four rows of label + value, and a dim note on the right.
struct Row { const char *label = "", *value = "", *right = ""; bool bolt = false; };   // bolt: charging mark after the value
void status(const Row *rows, int n);
// Firmware update: heading, a big percentage and a bar (pct < 0: "Starting").
void progress(const char *head, int pct);      // drawn over whatever is on screen

// Burn-in care: the whole picture wanders by a pixel or two over time.
void setShift(int dx, int dy);
}
