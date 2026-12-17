// What each screen looks like, on a 320x240 landscape panel (CYD in its box). Plain C++ (no Arduino):
// every function draws the whole screen into the current band (gfx::begin), so the
// caller runs it once per band; tools/preview.cpp renders the same code to PNG.
#pragma once
#include <stdint.h>

namespace screens {

struct Pal { uint16_t bg, tx, dim, slot, acc; };
extern Pal P;
void setPalette(uint8_t m);      // 0 Track Fly, 1 green, 2 amber, 3 white

// Album cover box on the now-playing screen. The control panel and the cards cover the
// column right of it (from PANEL_X, above PANEL_B); the cover and the dot row stay.
static const int ART_X = 10, ART_Y = 10, ART = 160;
static const int PANEL_X = 178, PANEL_B = 184;
static const int VOL_Y = 156;    // volume dot row on the panel (touch drags along it)

struct Now {
  const char *title = "", *artist = "", *album = "";
  const char *metaL = "";        // top line: source / zone / place in the album / PAUSED
  const char *elapsed = "", *total = "";   // under the dots; total "" = hide, "LIVE" for streams
  const char *clock = "";        // time of day, between elapsed and total ("" = none)
  bool playing = true;           // false = paused
  float progress = -1;           // 0..1, < 0 = unknown length (stream)
  bool dots = true;              // dot row
  uint32_t since = 0;            // ms when this track appeared (scrolling starts from here)
  uint8_t speed = 1;             // scroll speed 0 slow, 1 normal, 2 fast, 3 off
  bool art = true;               // cover layout (off: big wrapped text)
  const uint16_t *artPx = nullptr;   // ART x ART RGB565, null = placeholder
  bool lower = true;             // draw the text column (false: the panel / a card covers it)
};
void nowPlaying(const Now &n, uint32_t ms);

struct Clock {
  const char *time = "", *date = "", *note = "";
  const char *news = "";         // headlines gliding along the bottom ("" = none)
  uint8_t speed = 1;
  bool lower = true;
};
void clock(const Clock &c, uint32_t ms);

// Touch control layer over the right column (from PANEL_X): what is followed with < >,
// previous / play-pause / next, a volume dot row. lit: 1 prev, 2 play, 3 next, 4 <, 5 >.
struct Panel {
  const char *target = "";
  bool playing = false;
  int volume = -1;               // 0..100, -1 = no volume control
  uint8_t lit = 0;
};
void controls(const Panel &p, uint32_t ms);
// Where a touch lands on the panel: 1 prev, 2 play, 3 next, 4 <, 5 >, 6 volume (vol 0..100), 0 nothing.
int panelHit(int x, int y, int *vol);

enum Icon : uint8_t { IC_NONE, IC_PREV, IC_PLAY, IC_PAUSE, IC_NEXT, IC_VOLUME, IC_BRIGHT, IC_ZONE, IC_WARN, IC_MOON };
struct Card { const char *head = "", *big = ""; uint8_t icon = IC_NONE; int bar = -1; };
void card(const Card &c, uint32_t ms);       // over the right column, like the panel

void message(const char *title, const char *line1, const char *line2, const char *qr, uint32_t ms);
void logo(uint32_t ms, const char *version = "");
struct Row { const char *label = "", *value = ""; };
void status(const char *title, const Row *rows, int n, const char *foot);
void progress(const char *head, int pct);

// On-screen settings: pages of up to 5 rows, swiped or stepped with < >.
// kind: 0 information (label small, value), 1 on/off switch, 2 choice (value in orange), 3 action (>)
struct SetRow { const char *label = "", *value = ""; uint8_t kind = 0; bool on = false; };
struct SetPage { const char *title = ""; const SetRow *rows = nullptr; int n = 0; int page = 0, pages = 1; int lit = -1; };
static const int SET_ROWS = 5;
enum { SET_NONE = -1, SET_PREV = -2, SET_NEXT = -3, SET_DONE = -4 };
void settings(const SetPage &p);
int settingsHit(int x, int y, int n);     // row 0..n-1, or SET_*
void calibrate(int step, int x, int y, const char *hint);   // touch calibration target
void blank();                                               // all background
}
