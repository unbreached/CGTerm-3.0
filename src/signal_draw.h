#ifndef SIGNAL_DRAW_H
#define SIGNAL_DRAW_H
#include <SDL.h>
#include "thumbnail.h"

/* Logical coordinates at zoom 3. Text uses the actual display resolution. */
enum Face { UI, BOLD, MONO, CODE, FACE_COUNT };
enum Icon {
  BOARDS,
  CLOCK,
  TOOLS,
  FOLDER,
  SLIDERS,
  TERMINAL,
  SEARCH,
  BOLT,
  ARROW,
  BACK,
  DOWNLINK,
  RECORD,
  COPY,
  ENTER,
  CROSS,
  CAMERA,
  EXPAND_VIEW,
  SHRINK_VIEW,
  FLOPPY_OUTLINE,
  FLOPPY_FILLED,
  SPEAKER,
  MUTED,
  RADIO_ICON,
  HANGUP
};
enum Palette {
  BASE = 0x09081b,
  PANEL = 0x161333,
  EDGE = 0x41396c,
  SUBTLE = 0x292453,
  INK = 0xf0f7fa,
  DIM = 0xcac8ec,
  SOFT = 0xaaa4d0,
  ACCENT = 0x64ffca,
  MINT = 0x60deff,
  RED = 0xff829f,
  VIOLET = 0xc19aff,
  PEACH = 0xffbd73,
  BLACK = 0x0c1027,
  SELECTED = 0x24235b,
  SELECT_EDGE = 0x6e65da,
  EMPHASIS = 0xaaffca,
  OUTLINE = 0x615891
};

int paint_begin(int width, int height, int strip);
void paint_backdrop(SDL_Surface *snapshot);
void paint_split(SDL_Surface *screen, int top);
void paint_end(SDL_Surface *screen, int y);
void rect(int x, int y, int w, int h, int r, Uint32 color);
void panel(int x, int y, int w, int h, int r, Uint32 border, Uint32 fill);
void icon(int x, int y, enum Icon shape, Uint32 color);
void wordmark(int x, int y);
void nav_tile(int x, int width, enum Icon shape, Uint32 tint, int active, int hot, int live);
void modem_panel(int x, int y, int connected, int tls, int audio);
void computer_icon(int x, int y, int platform);
void session_tab(int x, int y, int w, int platform, int activity, int active, int hot, int closing);
void keyboard_icon(int x, int y, Uint32 color);
Uint32 platform_color(int platform);
void draw_spectrum(int x, int y, int w, int h);
void copper(int x, int y, int w, Uint32 tint);
void scene_backdrop(int modal);
int scene_title(int x, int y, const char *s, int width, Uint32 tint);
void gallery_art(int x, int y, unsigned seed);
void studio(int x, int y, int width, int height, int platform, unsigned seed);
void logo(int x, int y);
void favorite_disk(int x, int y, int saved, int hot);
void disk(int x, int y, int index);
void draw_scene_line(int x, int y, const unsigned char *line, int pet);
int draw_disk_name(int x, int y, const unsigned char raw[16], Uint32 color);
int draw_thumbnail(int x, int y, int width, int height, const Thumbnail *image);
int measure(const char *text, int size, enum Face face);
void scrolling_label(int x, int y, const char *text, int size, enum Face face, Uint32 color, int width,
                     int offset);
void label(int x, int y, const char *text, int size, enum Face face, Uint32 color, int width);
void right(int x, int y, const char *text, int size, enum Face face, Uint32 color);
#endif
