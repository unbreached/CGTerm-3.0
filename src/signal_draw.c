/* Software drawing for Signal. Keep these surfaces independent of the legacy
 * menus, so a resize never leaves a pointer to a freed menu or screen. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "signal_draw.h"
#include "cp437font.h"
#include "config.h"
#include "paths.h"
#include "signal_logo.h"
#include "profiles.h"
#include "radio.h"
#include "gfx.h"
#include "kernal.h"

static SDL_Surface *atlas, *canvas, *buffers[3];
static double scale, yscale;
static unsigned atlas_bytes;

static int py(int n) { return (int)floor(n * yscale + .5); }

static int px(int n) { return (int)floor(n * scale + .5); }
/* Remap only UI roles before drawing. Never filter terminal pixels, radio
 * artwork or a board's actual capture. Signal is the unchanged default. */
static Uint32 themed(Uint32 c) {
  if (!cfg_theme || (unsigned)cfg_theme >= SIGNAL_THEME_COUNT) return c;
  static const Uint32 colors[][14] = {
    {BASE, PANEL, SUBTLE, EDGE, SELECTED, OUTLINE, INK, DIM, SOFT, ACCENT, MINT, VIOLET, BLACK, SELECT_EDGE},
    {0x151347,0x211c68,0x40378f,0x5c55ad,0x393497,0x7770d8,0xf5f2ff,0xd1d2ff,0xb4aff9,0xacdbff,0xcac1ff,0xd6acff,0x151143,0x938cff},
    {0x101e34,0x1d324e,0x234970,0x487095,0x144e88,0x6398b9,0xffffff,0xd2e6f4,0xaac3df,0xffb358,0x97eaff,0xffde9c,0x291e18,0x60b1ed},
    {0x140e08,0x22190f,0x362310,0x68411c,0x463015,0x956335,0xffe6bc,0xe7c699,0xc7a779,0xffbf57,0xffd48c,0xff9967,0x221107,0xca8439},
    {0x040f0b,0x0b2018,0x143126,0x305b43,0x17402b,0x477758,0xe2ffe6,0xb6e5c4,0x91bd9d,0x74ff91,0x71edcc,0xb0f88f,0x05170e,0x4ab275}
  };
  for (int i = 0; i < 14; ++i)
    if (c == colors[0][i]) return colors[cfg_theme][i];
  return c;
}

static Uint32 mix(Uint32 a, Uint32 b, int t) {
  Uint32 m = 0xff00ff;
  return ((((a & m) * (256 - t) + (b & m) * t) >> 8) & m) |
         ((((a & 0xff00) * (256 - t) + (b & 0xff00) * t) >> 8) & 0xff00);
}

int paint_begin(int w, int h, int strip) {
  SDL_Surface **buf = &buffers[strip];
  if (!atlas) {
    char path[1024];
    path_build_asset(path, sizeof(path), "fonts/signal.bmp");
    atlas = SDL_LoadBMP(path);
    if (!atlas) return 0;
    const Uint8 *data = atlas->pixels;
    atlas_bytes = (unsigned)atlas->pitch * atlas->h;
    if (atlas->w != 2048 || atlas->pitch != 2048 || atlas->h < 2 || atlas->format->BytesPerPixel != 1 ||
        memcmp(data, "CGT2", 4) || !data[4] || atlas_bytes < 2048u + data[4] * FACE_COUNT * 1920u) {
      SDL_FreeSurface(atlas);
      atlas = NULL;
      return 0;
    }
  }
  if (*buf && ((*buf)->w != w || (*buf)->h != h)) {
    SDL_FreeSurface(*buf);
    *buf = NULL;
  }
  if (!*buf) *buf = SDL_CreateRGBSurface(SDL_SWSURFACE, w, h, 32, 0xff0000, 0xff00, 0xff, 0);
  canvas = *buf;
  scale = (double)w / 960;
  /* Move baselines with the layout if the toolbar is hidden. Dropping
   * pixel rows from a finished screen used to erase parts of letters. */
  yscale = strip == 1 ? (double)h / 72 : strip ? scale : (double)h / 672;
  return canvas != NULL;
}

void paint_backdrop(SDL_Surface *snapshot) {
  if (snapshot && snapshot->w == canvas->w && snapshot->h == canvas->h)
    SDL_BlitSurface(snapshot, NULL, canvas, NULL);
}

void paint_end(SDL_Surface *screen, int y) {
  SDL_Rect to = {0, y, canvas->w, canvas->h};
  SDL_BlitSurface(canvas, NULL, screen, &to);
  if (!y && screen == SDL_GetVideoSurface()) SDL_UpdateRect(screen, 0, 0, 0, 0);
}

void paint_split(SDL_Surface *screen, int top) {
  SDL_Rect src = {0, canvas->h - top, canvas->w, top}, dst = {0, 0, canvas->w, top};
  SDL_BlitSurface(canvas, &src, screen, &dst);
  src.y = 0;
  src.h = canvas->h - top;
  dst.y = screen->h - src.h;
  SDL_BlitSurface(canvas, &src, screen, &dst);
}

static void pixel(int x, int y, Uint32 color, int a) {
  Uint32 *p;
  if ((unsigned)x >= (unsigned)canvas->w || (unsigned)y >= (unsigned)canvas->h || a <= 0) return;
  p = (Uint32 *)((Uint8 *)canvas->pixels + y * canvas->pitch) + x;
  *p = a >= 255 ? color : mix(*p, color, a);
}

void rect(int x, int y, int w, int h, int r, Uint32 color) {
  color = themed(color);
  int left = px(x), top = py(y), width = px(x + w) - left, height = py(y + h) - top;
  int i, j;
  SDL_Rect rc = {left, top, width > 0 ? width : 1, height > 0 ? height : 1};
  if (w <= 0 || h <= 0) return;
  r = px(r > 4 && w > 26 && h > 20 ? 4 : r);
  if (!r) {
    SDL_FillRect(canvas, &rc, color);
    return;
  }
  if (r > width / 2) r = width / 2;
  if (r > height / 2) r = height / 2;
  for (j = 0; j < height; j++) {
    int dy = j < r ? r - 1 - j : j >= height - r ? j - height + r : -1;
    int pad = 0;
    if (dy >= 0) {
      for (i = 0; i < r; i++) {
        double dx = r - i - .5, d = sqrt(dx * dx + (dy + .5) * (dy + .5));
        int a = (int)(256 * (r + .5 - d));
        if (a >= 255) break;
        pixel(left + i, top + j, color, a);
        pixel(left + width - 1 - i, top + j, color, a);
        pad++;
      }
    }
    rc.x = left + pad;
    rc.y = top + j;
    rc.w = width - 2 * pad;
    rc.h = 1;
    if (rc.w) SDL_FillRect(canvas, &rc, color);
  }
}

void panel(int x, int y, int w, int h, int r, Uint32 border, Uint32 fill) {
  /* Hard-edged frames, light from the upper left like a Workbench gadget. */
  rect(x, y, w, h, 0, border);
  rect(x + 1, y + 1, w - 2, h - 2, 0, fill);
  if (w < 22 || h < 18 || !r) return;
  if (w > 260 && h > 148) {
    copper(x, y, w, border == EDGE ? 0x9374ed : border);
    rect(x, y + 3, 2, 14, 0, MINT);
    rect(x + w - 2, y + 3, 2, 14, 0, 0xff89bd);
    rect(x + 1, y + h - 3, w - 2, 2, 0, mix(fill, BASE, 140));
  } else {
    Uint32 lit = fill == SELECTED ? VIOLET : fill == ACCENT ? INK : mix(fill, border, 172);
    rect(x + 1, y + 1, w - 2, 1, 0, lit);
    rect(x + 1, y + h - 3, w - 2, 2, 0, mix(BASE, fill, 156));
    if (fill == SELECTED) rect(x, y, 3, h, 0, ACCENT);
  }
}

/* Latin-1. Unsupported UTF-8 characters consume a single replacement
 * glyph. Choose a hinted strike once per label; never resample the mask. */
static const Uint8 *glyph(const char **p, const Uint8 *strike) {
  const Uint8 *s = (const Uint8 *)*p;
  unsigned c = *s++;
  if (c >= 0xc2 && c <= 0xc3 && (*s & 0xc0) == 0x80)
    c = ((c & 3) << 6) | (*s++ & 63);
  else if (c >= 0xc0) {
    while ((*s & 0xc0) == 0x80)
      s++;
    c = '?';
  }
  if (c < 32 || (c >= 127 && c < 160)) c = '?';
  *p = (const char *)s;
  return strike + 10 * (c >= 160 ? c - 64 : c - 32);
}

static const Uint8 *font_strike(int size, enum Face face, int *height) {
  const Uint8 *data = atlas->pixels;
  /* Metrics and rasterization must always select the same strike. Protocol
   * readouts, shortcuts and terminal prompts keep their fixed column grid. */
  if (cfg_mono_ui && (face == UI || face == BOLD)) face = face == UI ? MONO : CODE;
  int want = px(size), index = 0;
  while (index + 1 < data[4] && want * 2 > data[5 + index] + data[6 + index])
    index++;
  *height = data[5 + index];
  return data + atlas->pitch + (face * data[4] + index) * 192 * 10;
}

static int advance(const Uint8 *g) { return g[4] + 256 * g[5]; }
static int text_width(const char *s, const Uint8 *strike) {
  int width = 0;
  while (*s)
    width += advance(glyph(&s, strike));
  return width;
}

int measure(const char *s, int size, enum Face face) {
  int height;
  const Uint8 *strike = font_strike(size, face, &height);
  return (int)ceil(text_width(s, strike) / (64 * scale));
}

/* Clip moving text in pixels, never by slicing a UTF-8 string. A negative
 * offset is an ordinary label with a continuation mark. */
static void draw_label(int x, int y, const char *s, int size, enum Face face, Uint32 color, int width,
                       int offset) {
  color = themed(color);
  int start_x = px(x), end_x = px(x + width);
  int origin = start_x - (offset > 0 ? px(offset) : 0);
  int height;
  const Uint8 *strike = font_strike(size, face, &height);
  int base = py(y) + (int)(height * .35 + .5);
  int limit = (int)(width * scale * 64 + .5);
  /* One cell for the continuation mark in fixed-width text. A three-cell
   * suffix would leave little of a board name visible at four tabs. */
  int fixed = cfg_mono_ui || face == CODE || face == MONO;
  int dots = offset < 0 && text_width(s, strike) > limit ? text_width(fixed ? "." : "...", strike) : 0;
  int pen = 0;
  while (*s) {
    const Uint8 *g = glyph(&s, strike);
    if (dots && pen + advance(g) + dots > limit) {
      if (pen + dots > limit) break;
      if (fixed) {
        int start = px(x) + (pen + 32) / 64;
        int cell = dots / 64;
        int dot = cell >= 9 ? 2 : 1;
        for (int j = 0; j < 3; j++)
          for (int row = 0; row < dot; row++)
            for (int col = 0; col < dot; col++)
              pixel(start + j * (cell - dot) / 2 + col, base - dot + row, color, 255);
        break;
      }
      s = "...";
      dots = 0;
      continue;
    }
    Uint32 pos = g[0] | (g[1] << 8) | (g[2] << 16) | ((Uint32)g[3] << 24);
    int w = g[6], h = g[7];
    if (pos > atlas_bytes || (unsigned)(w * h) > atlas_bytes - pos) return;
    const Uint8 *mask = (const Uint8 *)atlas->pixels + pos;
    int left = origin + (pen + 32) / 64 + (Sint8)g[8];
    int top = base - (Sint8)g[9];
    if (offset >= 0 && left >= end_x) break;
    int first = offset >= 0 && left < start_x ? start_x - left : 0;
    int last = offset >= 0 && left + w > end_x ? end_x - left : w;
    for (int j = 0; j < h; j++)
      for (int i = first; i < last; i++)
        pixel(left + i, top + j, color, mask[j * w + i]);
    pen += advance(g);
  }
}
void label(int x, int y, const char *s, int size, enum Face face, Uint32 color, int width) {
  draw_label(x, y, s, size, face, color, width, -1);
}
void scrolling_label(int x, int y, const char *s, int size, enum Face face, Uint32 color, int width,
                     int offset) {
  draw_label(x, y, s, size, face, color, width, offset);
}
void right(int x, int y, const char *s, int size, enum Face face, Uint32 color) {
  int w = measure(s, size, face);
  label(x - w, y, s, size, face, color, w);
}

static void stroke(double x, double y, double tx, double ty, double width, Uint32 c) {
  int i, j;
  double dx, dy, den;
  x *= scale;
  y *= yscale;
  tx *= scale;
  ty *= yscale;
  width *= scale / 2;
  dx = tx - x;
  dy = ty - y;
  den = dx * dx + dy * dy;
  for (j = (int)(fmin(y, ty) - width - 1); j <= fmax(y, ty) + width + 1; j++)
    for (i = (int)(fmin(x, tx) - width - 1); i <= fmax(x, tx) + width + 1; i++) {
      double t = den ? ((i + .5 - x) * dx + (j + .5 - y) * dy) / den : 0;
      double a, b;
      t = fmax(0, fmin(1, t));
      a = i + .5 - x - t * dx;
      b = j + .5 - y - t * dy;
      pixel(i, j, c, (int)((width + .5 - sqrt(a * a + b * b)) * 256));
    }
}
static void ring(int x, int y, int r, Uint32 c) {
  int i, j;
  for (j = -px(r) - 2; j < px(r) + 2; j++)
    for (i = -px(r) - 2; i < px(r) + 2; i++) {
      double d = sqrt((i + .5) * (i + .5) + (j + .5) * (j + .5));
      pixel(px(x) + i, py(y) + j, c, (int)(((.9 * scale + .5) - fabs(d - r * scale)) * 256));
    }
}
/* One 30-unit sprite for the Favorites tab, directory and disk browser.
 * Snap shared edges together at both sizes so the shutter stays closed. */
static void media_sprite(int x, int y, int size, int filled, int hot, Uint32 shell) {
  int edge[31];
  for (int i = 0; i <= 30; i++)
    edge[i] = (size * i + 15) / 30;
#define PART(l, t, w, h, c)                                                                            \
  rect(x + edge[l], y + edge[t], edge[(l) + (w)] - edge[l], edge[(t) + (h)] - edge[t], 0, c)
  Uint32 shadow = mix(BASE, shell, 106), light = filled ? mix(INK, shell, 92) : shell;
  Uint32 body = filled ? shell : mix(BASE, shell, 38);
  /* Stepped corner, raised lip and a recessed band under the slider. */
  PART(1, 0, 24, 30, shadow);
  PART(0, 1, 26, 28, shadow);
  for (int j = 1; j < 5; j++)
    PART(25 + j, j, 1, 29 - j, shadow);
  PART(0, 1, 2, 27, light);
  PART(1, 0, 24, 2, light);
  PART(1, 28, 28, 2, filled ? shadow : shell);
  PART(28, 5, 2, 24, filled ? shadow : shell);
  for (int j = 0; j < 5; j++)
    PART(24 + j, j, 2, 2, light);
  PART(2, 2, 23, 26, body);
  PART(24, 5, 4, 23, body);
  PART(24, 3, 2, 4, body);
  PART(3, 0, 20, 13, shadow);
  PART(4, 0, 18, 12, BLACK);
  /* Slide the shutter aside when the pointer is over the target. */
  int x0 = hot ? 4 : 7;
  PART(x0, 0, 15, 11, filled ? 0xa2bad4 : shell);
  PART(x0 + 1, 0, 13, 9, filled ? 0xf9fcff : body);
  PART(x0 + 2, 1, 3, 9, filled ? 0xcbd8e6 : body);
  PART(x0 + 9, 1, 4, 9, filled ? 0x7087aa : shell);
  PART(x0 + 9, 2, 3, 8, BLACK);
  PART(4, 15, 22, 15, filled ? shadow : shell);
  PART(5, 16, 20, filled ? 14 : 12, filled ? 0xfff0cf : body);
  if (filled) {
    PART(5, 16, 20, 3, 0x353461);
    const Uint32 stripe[] = {0xff517e, 0xff983b, 0xffe05e, 0x56efba, 0x65baff};
    for (int i = 0; i < 5; i++)
      for (int j = 0; j < 3; j++)
        PART(10 + 3 * i - j, 16 + j, 3, 1, stripe[i]);
    PART(7, 21, 15, 1, 0x463863);
    PART(7, 24, 10, 1, 0x463863);
    PART(5, 28, 20, 2, 0xd7b5af);
    PART(2, 11, 1, 3, light);
    PART(26, 11, 1, 3, light);
  } else {
    PART(7, 19, 15, 2, shadow);
    PART(7, 24, 10, 1, shadow);
  }
  /* Write-protect tab and density hole. */
  PART(1, 24, 2, 3, BLACK);
  PART(27, 24, 2, 3, BLACK);
  PART(1, 26, 2, 1, filled ? 0x8489c8 : shell);
#undef PART
}

void favorite_disk(int x, int y, int saved, int hot) {
  media_sprite(x + 4, y + 4, 22, saved, hot,
               saved ? (hot ? EMPHASIS : ACCENT) : (hot ? INK : 0x66618b));
}

void icon(int x, int y, enum Icon shape, Uint32 c) {
  c = themed(c);
  int i;
#define L(a, b, d, e) stroke(x + (a), y + (b), x + (d), y + (e), 1.85, c)
  switch (shape) {
  case CAMERA:
    panel(x + 1, y + 5, 19, 14, 3, c, PANEL);
    ring(x + 10, y + 12, 4, c);
    L(7, 5, 8, 3);
    L(8, 3, 13, 3);
    L(13, 3, 14, 5);
    break;
  case BOARDS:
    for (i = 0; i < 4; i++)
      rect(x + 2 + (i % 2) * 9, y + 2 + (i / 2) * 9, 7, 7, 2, c);
    break;
  case CLOCK:
    ring(x + 10, y + 10, 8, c);
    L(10, 5, 10, 10);
    L(10, 10, 13, 12);
    break;
  case FOLDER:
    L(2, 4, 8, 4);
    L(8, 4, 11, 7);
    L(2, 7, 18, 7);
    L(2, 4, 2, 17);
    L(18, 7, 18, 17);
    L(2, 17, 18, 17);
    break;
  case TOOLS:
    L(2, 7, 18, 7);
    L(2, 7, 2, 17);
    L(18, 7, 18, 17);
    L(2, 17, 18, 17);
    L(7, 7, 7, 4);
    L(7, 4, 13, 4);
    L(13, 4, 13, 7);
    L(2, 11, 18, 11);
    L(10, 11, 10, 13);
    break;
  case SLIDERS:
    for (i = 0; i < 3; i++) {
      int k = i == 1 ? 13 : 7;
      L(2, 4 + 6 * i, k - 3, 4 + 6 * i);
      L(k + 3, 4 + 6 * i, 18, 4 + 6 * i);
      ring(x + k, y + 4 + i * 6, 2, c);
    }
    break;
  case TERMINAL:
    L(2, 5, 7, 10);
    L(7, 10, 2, 15);
    L(10, 15, 17, 15);
    break;
  case SEARCH:
    ring(x + 8, y + 8, 6, c);
    L(13, 13, 18, 18);
    break;
  case BOLT:
    L(12, 2, 4, 11);
    L(4, 11, 10, 11);
    L(10, 11, 8, 18);
    L(8, 18, 16, 8);
    L(16, 8, 10, 8);
    L(10, 8, 12, 2);
    break;
  case ARROW:
    L(7, 5, 12, 10);
    L(12, 10, 7, 15);
    break;
  case BACK:
    L(12, 5, 7, 10);
    L(7, 10, 12, 15);
    break;
  case DOWNLINK:
    L(6, 3, 6, 16);
    L(2, 7, 6, 3);
    L(6, 3, 10, 7);
    L(14, 17, 14, 4);
    L(10, 13, 14, 17);
    L(14, 17, 18, 13);
    break;
  case RECORD:
    ring(x + 10, y + 10, 8, c);
    rect(x + 6, y + 6, 8, 8, 4, c);
    break;
  case COPY:
    L(3, 12, 3, 3);
    L(3, 3, 12, 3);
    L(7, 7, 17, 7);
    L(7, 7, 7, 17);
    L(17, 7, 17, 17);
    L(7, 17, 17, 17);
    break;
  case ENTER:
    L(17, 5, 17, 13);
    L(17, 13, 3, 13);
    L(3, 13, 7, 9);
    L(3, 13, 7, 17);
    break;
  case CROSS:
    L(5, 5, 15, 15);
    L(5, 15, 15, 5);
    break;
  case EXPAND_VIEW:
  case SHRINK_VIEW:
    for (int a = -1; a <= 1; a += 2)
      for (int b = -1; b <= 1; b += 2) {
        int near_corner = shape == EXPAND_VIEW ? 7 : 2;
        int far_corner = 9 - near_corner;
        L(10 + a * near_corner, 10 + b * near_corner, 10 + a * far_corner, 10 + b * near_corner);
        L(10 + a * near_corner, 10 + b * near_corner, 10 + a * near_corner, 10 + b * far_corner);
      }
    break;
  case FLOPPY_FILLED:
  case FLOPPY_OUTLINE:
    media_sprite(x, y, 20, shape == FLOPPY_FILLED, 0, c);
    break;
  case SPEAKER:
  case MUTED:
    rect(x + 1, y + 7, 5, 7, 1, c);
    L(5, 7, 10, 3);
    L(10, 3, 10, 17);
    L(10, 17, 5, 13);
    if (shape == MUTED) {
      L(14, 8, 19, 13);
      L(14, 13, 19, 8);
    } else {
      L(14, 8, 14, 12);
      L(17, 5, 19, 9);
      L(19, 9, 19, 11);
      L(19, 11, 17, 15);
    }
    break;
  case RADIO_ICON:
    for (int j = 0; j < 5; j++) {
      static const int heights[] = {6, 13, 20, 11, 7};
      rect(x + 4 * j + 1, y + 10 - heights[j] / 2, 2, heights[j], 0, c);
    }
    break;
  case HANGUP:
    L(2, 11, 6, 8);
    L(6, 8, 14, 8);
    L(14, 8, 18, 11);
    rect(x + 1, y + 10, 6, 5, 2, c);
    rect(x + 13, y + 10, 6, 5, 2, c);
    break;
  }
#undef L
}
void draw_spectrum(int x, int y, int w, int h) {
  float levels[RADIO_BANDS];
  radio_spectrum(levels);
  int step = h > 35 ? 5 : 4;
  for (int b = 0; b < RADIO_BANDS; ++b) {
    int l = x + w * b / RADIO_BANDS, width = x + w * (b + 1) / RADIO_BANDS - l;
    int count = (int)(levels[b] * (h / step) + .5);
    int t = b * 512 / (RADIO_BANDS - 1);
    Uint32 color = t < 256 ? mix(ACCENT, MINT, t) : mix(MINT, VIOLET, t - 256);
    rect(l, y + h - step, width - 1, step - 1, 0, EDGE);
    for (int i = 0; i < count; ++i)
      rect(l, y + h - (i + 1) * step, width - (width > 6 ? 2 : 1), step - 1, 0,
           i == count - 1 ? mix(color, INK, 112) : color);
  }
}

/* Eighteen by eighteen pixel workstations. The screen identifies the
 * platform even in a mixed directory without using the favorite color. */
Uint32 platform_color(int platform) {
  static const Uint32 colors[] = {0xafa6ff, 0xff92ae, 0xffc777, 0x68ddff};
  return colors[platform];
}
static void workstation(int x, int y, int platform, int size) {
  Uint32 lit = platform_color(platform);
  Uint32 bevel = platform == PLATFORM_C64 ? 0xdfbc98 : 0xe2e1ed;
  Uint32 shade = mix(bevel, 0x312542, 120);
  int pc = platform == PLATFORM_PC;
  int dx = pc ? 0 : 2;
#define BOX(a, b, w, h, c) rect(x + size * (a), y + size * (b), size * (w), size * (h), 0, c)
  BOX(1, 17, 16, 1, 0x060811);
  BOX(dx + 1, 0, 12, 12, shade);
  BOX(dx, 1, 14, 10, shade);
  BOX(dx, 1, 13, 9, bevel);
  BOX(dx + 1, 0, 11, 1, 0xfff0de);
  BOX(dx + 1, 1, 11, 8, 0x433e59);
  BOX(dx + 2, 2, 9, 6, platform == PLATFORM_C64 ? 0x4437ad : 0x101530);
  if (platform == PLATFORM_C64) {
    BOX(dx + 2, 2, 9, 1, 0x948aff);
    BOX(dx + 2, 7, 9, 1, 0x948aff);
    BOX(dx + 3, 4, 5, 1, lit);
    BOX(dx + 3, 5, 1, 1, INK);
  } else if (platform == PLATFORM_AMIGA) {
    BOX(dx + 2, 2, 9, 6, 0x3169c1);
    BOX(dx + 5, 2, 3, 6, INK);
    BOX(dx + 4, 3, 5, 4, INK);
    BOX(dx + 4, 4, 2, 2, 0xf95068);
    BOX(dx + 7, 3, 2, 1, 0xf95068);
    BOX(dx + 6, 6, 2, 2, 0xf95068);
  } else if (platform == PLATFORM_ATARI) {
    BOX(dx + 4, 3, 1, 3, lit);
    BOX(dx + 3, 6, 1, 1, lit);
    BOX(dx + 6, 3, 1, 4, lit);
    BOX(dx + 8, 3, 1, 3, lit);
    BOX(dx + 9, 6, 1, 1, lit);
  } else {
    BOX(3, 3, 1, 1, lit);
    BOX(4, 4, 1, 1, lit);
    BOX(3, 5, 1, 1, lit);
    BOX(6, 5, 3, 1, lit);
    BOX(15, 3, 3, 12, shade);
    BOX(15, 3, 3, 10, bevel);
    BOX(15, 5, 3, 1, 0x443653);
    BOX(15, 7, 3, 1, 0x443653);
    BOX(16, 11, 1, 1, 0xef5363);
  }
  BOX(dx + 10, 10, 2, 1, ACCENT);
  int width = pc ? 14 : 18;
  BOX(2, 12, width - 4, 2, bevel);
  BOX(1, 13, width - 2, 3, bevel);
  BOX(0, 15, width, 2, shade);
  BOX(2, 13, width - 4, 2, 0x4a425b);
  for (int i = 4; i < width - 2; i += 3)
    BOX(i, 13, 1, 1, shade);
  BOX(4, 15, width - 8, 1, 0x39314b);
  if (!pc) BOX(14, 12, 2, 1, 0xff6759);
#undef BOX
}
void computer_icon(int x, int y, int platform) { workstation(x, y, platform, 1); }

/* A stepped tab shoulder and a matching computer for every terminal.
 * The LED follows buffered data and disconnects independently of focus. */
void session_tab(int x, int y, int w, int platform, int activity, int active, int hot, int closing) {
  Uint32 base = active ? 0x292859 : hot ? 0x302b59 : 0x191733;
  Uint32 accent = activity < 0 ? RED : activity > 0 ? ACCENT : platform_color(platform);
  Uint32 edge = active ? ACCENT : hot ? VIOLET : EDGE;
  for (int j = 0; j < 28; j += 2) {
    int bevel = j < 6 ? 6 - j : 0;
    Uint32 fill = j == 0 ? edge : mix(base, active ? 0x456582 : EDGE, hot ? 76 : (28 - j) * 2);
    rect(x + bevel, y + j, w - 2 * bevel, 2, 0, fill);
  }
  rect(x, y + 6, 1, 22, 0, active ? 0x438281 : EDGE);
  rect(x + w - 1, y + 6, 1, 22, 0, EDGE);
  if (active) {
    for (int k = 0; k < 4; k++)
      rect(x + 6 + 6 * k, y, 6, 2, 0, (Uint32[]){0xff88a8, PEACH, VIOLET, MINT}[k]);
    rect(x + 1, y + 26, w - 2, 2, 0, 0x353663);
  }
  workstation(x + 7, y + 6, platform, 1);
  if (activity || active) {
    rect(x + 19, y + 15, 8, 8, 3, BASE);
    rect(x + 20, y + 16, 6, 6, 3, activity == 0 ? MINT : accent);
    rect(x + 21, y + 17, 2, 2, 0, INK);
  }
  if (activity) rect(x + 31, y + 24, 14, 2, 0, accent);
  int cx = x + w - 14;
  if (closing) rect(cx - 10, y + 5, 20, 20, 3, 0x823052);
  for (int i = -4; i <= 4; i++) {
    Uint32 ink = closing ? INK : active ? MINT : SOFT;
    rect(cx + i - 1, y + 14 + i, 2, 2, 0, ink);
    rect(cx - i - 1, y + 14 + i, 2, 2, 0, ink);
  }
}

void keyboard_icon(int x, int y, Uint32 color) {
  rect(x, y, 22, 14, 2, color);
  rect(x + 1, y + 1, 20, 12, 1, BLACK);
  for (int row = 0; row < 2; row++)
    for (int k = 0; k < 5 - row; k++)
      rect(x + 2 + row * 2 + k * 4, y + 3 + row * 3, 2, 2, 0, color);
  rect(x + 6, y + 9, 10, 2, 0, color);
}

/* The desktop masthead uses its own wide, beveled chrome lettering.
 * Keep the smaller 5x7 version on the simulated CRT and in the terminal. */
void wordmark(int x, int y) {
  static const Uint8 chrome[6][9] = {
      {31, 63, 112, 96, 96, 96, 112, 63, 31},     {31, 63, 112, 96, 103, 99, 115, 63, 31},
      {127, 127, 12, 12, 12, 12, 12, 12, 12},     {63, 63, 48, 48, 62, 48, 48, 63, 63},
      {126, 127, 99, 99, 126, 124, 110, 103, 99}, {99, 119, 127, 127, 107, 99, 99, 99, 99}};
  static const int start[] = {0, 21, 45, 68, 92, 116};
  static const Uint32 bands[] = {0xffffff, 0xcefaff, 0x78edff, 0x43bffa, 0x5973f1,
                                 0x8463fa, 0xd18bff, 0xffb5ef, 0xff83c4};
  for (int shadow = 1; shadow >= 0; shadow--)
    for (int row = 0; row < 9; row++)
      for (int c = 0; c < 6; c++)
        for (int col = 0; col < 7; col++) {
          if (!(chrome[c][row] & (64 >> col))) continue;
          int left = x + start[c] + col * 3 + (8 - row) - shadow, top = y + 3 * row + shadow * 3;
          rect(left, top, 4, 3, 0, shadow ? 0x522581 : bands[row]);
          if (!shadow && (row == 0 || row == 4 || row == 8))
            rect(left, top, 4, 1, 0, row == 4 ? 0x343898 : 0xfff8ff);
        }
  /* A small centered imprint flanked by short multicolor raster bars. */
  const char *edition = "S I G N A L";
  int width = measure(edition, 12, CODE), mid = x + 74;
  label(mid - width / 2, y + 41, edition, 12, CODE, 0xd8d2ff, width + 2);
  for (int j = 0; j < 3; j++) {
    int w = (142 - width) / 2 - 8 - j * 4;
    Uint32 ink = (Uint32[]){MINT, VIOLET, 0xff89bd}[j];
    rect(mid - width / 2 - 8 - w, y + 37 + j * 3, w, 2, 0, ink);
    rect(mid + width / 2 + 8, y + 37 + j * 3, w, 2, 0, ink);
  }
}

/* Share pixel boundaries on a 24-unit grid so the controls stay crisp. */
static void nav_sprite(int x, int y, enum Icon shape, Uint32 tint, int live) {
  Uint32 glint = mix(0xffffff, tint, 68), shade = mix(BASE, tint, 148), ink = 0x100c27;
  int edge[17];
  for (int i = 0; i <= 16; i++)
    edge[i] = (3 * i + 1) / 2;
#define BLOCK(a, b, w, h, c)                                                                           \
  rect(x + edge[a], y + edge[b], edge[(a) + (w)] - edge[a], edge[(b) + (h)] - edge[b], 0, c)
  switch (shape) {
  case BOARDS: /* CRT with directory rows and a cursor */
    BLOCK(1, 1, 14, 10, shade);
    BLOCK(2, 0, 12, 11, tint);
    BLOCK(2, 0, 12, 1, glint);
    BLOCK(2, 1, 11, 8, shade);
    BLOCK(3, 1, 10, 8, ink);
    BLOCK(4, 3, 1, 1, glint);
    BLOCK(6, 3, 6, 1, tint);
    BLOCK(4, 5, 1, 1, tint);
    BLOCK(6, 5, 4, 1, shade);
    BLOCK(4, 7, 3, 1, glint);
    BLOCK(11, 9, 2, 1, ink);
    BLOCK(5, 11, 6, 1, shade);
    BLOCK(3, 12, 10, 1, tint);
    break;
  case TOOLS: /* metal latches on a violet toolbox */
    BLOCK(4, 0, 8, 3, shade);
    BLOCK(5, 0, 6, 1, glint);
    BLOCK(6, 1, 4, 2, ink);
    BLOCK(1, 4, 14, 9, shade);
    BLOCK(0, 4, 16, 3, tint);
    BLOCK(1, 3, 14, 1, glint);
    BLOCK(1, 7, 14, 1, ink);
    BLOCK(2, 8, 12, 4, tint);
    BLOCK(2, 6, 3, 4, ink);
    BLOCK(11, 6, 3, 4, ink);
    BLOCK(3, 6, 1, 3, glint);
    BLOCK(12, 6, 1, 3, glint);
    BLOCK(6, 10, 4, 1, shade);
    break;
  case FOLDER: /* open manila folder */
    BLOCK(0, 1, 6, 11, shade);
    BLOCK(1, 2, 13, 10, shade);
    BLOCK(1, 1, 5, 1, tint);
    BLOCK(2, 3, 11, 7, glint);
    BLOCK(3, 4, 7, 1, shade);
    BLOCK(1, 11, 13, 2, shade);
    for (int j = 0; j < 6; j++)
      BLOCK(3 - j / 3, 6 + j, 13, 1, j == 0 ? glint : tint);
    BLOCK(10, 9, 3, 1, shade);
    break;
  case SLIDERS: /* tracker mixer */
    for (int j = 0; j < 3; j++) {
      int col = j * 5 + 1, pos = (int[]){2, 7, 4}[j];
      BLOCK(col + 1, 0, 1, 13, shade);
      BLOCK(col + 1, pos + 4, 1, 9 - pos, tint);
      BLOCK(col, pos, 3, 4, shade);
      BLOCK(col, pos, 3, 1, glint);
      BLOCK(col, pos + 1, 3, 2, tint);
      BLOCK(col, pos + 2, 3, 1, ink);
    }
    break;
  case RADIO_ICON: /* portable stereo with a cassette window */
    BLOCK(3, 0, 10, 3, shade);
    BLOCK(4, 1, 8, 2, ink);
    BLOCK(1, 2, 2, 1, 0xff82ac);
    BLOCK(0, 3, 16, 9, shade);
    BLOCK(1, 3, 14, 10, tint);
    BLOCK(1, 3, 14, 1, glint);
    BLOCK(2, 4, 12, 1, ink);
    BLOCK(10, 4, 1, 1, live ? ACCENT : 0xff8ca6);
    BLOCK(6, 7, 4, 4, shade);
    BLOCK(6, 8, 4, 2, ink);
    BLOCK(7, 8, 2, 1, glint);
    for (int j = 1; j <= 11; j += 10) {
      BLOCK(j, 7, 4, 4, ink);
      BLOCK(j + 1, 6, 2, 6, ink);
      BLOCK(j + 1, 8, 2, 2, live ? ACCENT : shade);
    }
    break;
  default:
    break;
  }
#undef BLOCK
}

void nav_tile(int x, int width, enum Icon shape, Uint32 tint, int active, int hot, int live) {
  if (hot) rect(x + 5, 4, width - 10, 57, 4, 0x211e40);
  if (active) rect(x + 12, 64, width - 24, 3, 0, tint);
  nav_sprite(x + width / 2 - 12, 11, shape, tint, live);
  if (live) rect(x + width / 2 + 17, 10, 5, 5, 2, ACCENT);
}
/* A 288 x 52 pixel desktop modem. CD and OH reflect the carrier,
 * the last lamps show the actual transport and audio settings. */
void modem_panel(int x, int y, int connected, int tls, int audio) {
  rect(x + 5, y + 5, 282, 48, 3, 0x080b16);
  rect(x + 1, y + 1, 284, 46, 3, 0x786783);
  rect(x, y, 284, 44, 3, 0xe0c7a8);
  rect(x + 3, y, 278, 3, 0, 0xffefd5);
  rect(x + 4, y + 5, 276, 36, 2, 0x30293b);
  rect(x + 6, y + 7, 272, 32, 1, 0x100f22);
  for (int i = 0; i < 4; i++)
    rect(x + 13, y + 13 + 5 * i, 7, 4, 0, (Uint32[]){0xff7176, PEACH, MINT, VIOLET}[i]);
  label(x + 26, y + 23, "ATDT", 16, CODE, 0xffe6c6, 51);
  const char *names[] = {"PWR", "CD", "OH", "TLS", "SND"};
  const int on[] = {1, connected, connected, tls, audio};
  for (int i = 0; i < 5; i++) {
    int left = x + 92 + i * 41;
    rect(left - 7, y + 11, 14, 7, 0, on[i] ? 0x316554 : 0x403952);
    if (on[i]) rect(left - 5, y + 12, 10, 5, 0, i == 3 ? MINT : ACCENT);
    label(left - measure(names[i], 12, CODE) / 2, y + 29, names[i], 12, CODE, on[i] ? INK : SOFT, 34);
  }
}
void logo(int x, int y) {
  static const Uint32 colors[] = {0x40a2ff, 0x48deea, 0x66ffaf, 0xbaff7d};
  int i, j;
  for (i = 0; i < 4; i++)
    for (j = 0; j < 24; j++)
      rect(x + i * 8 + (23 - j) / 2, y + j, 6, 1, 0, colors[i]);
}

/* Deliberately pixel-aligned floppy labels echo the physical media. */
void disk(int x, int y, int index) {
  static const Uint32 colors[] = {ACCENT, MINT, VIOLET, 0xffb566, 0x8dbaff, 0xff92d0, 0xd7ec87};
  media_sprite(x, y, 30, 1, 0, colors[index % 7]);
}

/* Use actual C64 glyphs in the disk list. Even control bytes are drawn
 * as glyphs here, never interpreted by the connected terminal. */
int draw_disk_name(int x, int y, const unsigned char raw[16], Uint32 color) {
  const SDL_Surface *rom = gfx_petscii_rom();
  int zoom = px(306) / (18 * 8);
  if (!zoom || !rom || rom->w < 256 || rom->h < 64 || rom->format->BytesPerPixel != 1) return 0;
  int length = 16;
  while (length && raw[length - 1] == 0xa0)
    length--;
  int top = py(y) - 4 * zoom;
  for (int i = 0; i < length + 2; i++) {
    Uint8 c = screencode[i == 0 || i == length + 1 ? '"' : raw[i - 1]];
    const Uint8 *glyph = (const Uint8 *)rom->pixels + (c % 32) * 8 + (c / 32) * 8 * rom->pitch;
    for (int row = 0; row < 8; row++)
      for (int col = 0; col < 8; col++)
        if (glyph[row * rom->pitch + col]) {
          SDL_Rect box = {px(x) + (i * 8 + col) * zoom, top + row * zoom, zoom, zoom};
          SDL_FillRect(canvas, &box, color);
        }
  }
  return 1;
}

/* The dock takes height out of the desktop. Fit the original 8:5 image
 * in physical pixels so a visible player never squeezes the artwork. */
int draw_thumbnail(int x, int y, int width, int height, const Thumbnail *image) {
  int left = px(x), top = py(y), w = px(x + width) - left, h = py(y + height) - top;
  if (w * THUMB_H > h * THUMB_W) {
    int fit = h * THUMB_W / THUMB_H;
    left += (w - fit) / 2;
    w = fit;
  } else
    h = (w * THUMB_H + THUMB_W / 2) / THUMB_W;
  for (int j = 0; j < h; j++) {
    int row = j * THUMB_H / h;
    for (int i = 0; i < w; i++) {
      const Uint8 *rgb = image->rgb[row][i * THUMB_W / w];
      pixel(left + i, top + j, (rgb[0] << 16) | (rgb[1] << 8) | rgb[2], 255);
    }
  }
  return (int)ceil(h / yscale);
}

/* Each board gets a deterministic 164 x 84 pixel landscape. It is local
 * artwork, independent of the remote terminal and the network. */
static unsigned next(unsigned *s) {
  *s = *s * 1664525u + 1013904223u;
  return *s >> 16;
}
/* Shared edges keep the enlarged fallback scene free of seams. */
static void scene_block(int x, int y, int width, int height, int l, int t, int w, int h, Uint32 color) {
  int left = l * width / 164, top = t * height / 84;
  rect(x + left, y + top, (l + w) * width / 164 - left, (t + h) * height / 84 - top, 0, color);
}
/* A locally generated cover until a caller saves a real welcome screen.
 * Draw whole cells on a 142x77 grid. Only the endpoint selects the scene. */
void gallery_art(int x, int y, unsigned seed) {
  static const Uint32 hues[][4] = {
    {0x151538,0x725ec0,0xff75b9,0xffd18e}, {0x081b33,0x1e7698,0x60efcf,0xfff099},
    {0x270f39,0x8c357e,0xff7c75,0xffe6a3}, {0x111a40,0x395ace,0x9bcbff,0xd4fcff},
    {0x211237,0x6a4999,0xdba0ff,0x95f6ff}, {0x131734,0x6a4269,0xff934b,0xffe9a2}};
  const Uint32 *p = hues[next(&seed) % 6];
  int sun = 26 + next(&seed)%90, radius = 11 + next(&seed)%12;
  int phase = next(&seed)%70, mode = next(&seed)%3;
#define BAR(l,t,w,h,c) rect(x+2*(l), y+2*(t), 2*(w), 2*(h), 0, c)
  for (int j = 0; j < 56; j++) BAR(0,j,142,1,mix(p[0],p[1],j*j/13));
  for (int i = 0; i < 78; ++i) {
    int a = 1+next(&seed)%140, b = 1+next(&seed)%36;
    BAR(a,b,1,1,i%4 ? p[1] : p[3]);
    if (i%16 == 0) { BAR(a-1,b,3,1,p[3]); BAR(a,b-1,1,3,p[3]); }
  }
  for (int j = -radius; j <= radius; j++) {
    if (j > 2 && !(j%4)) continue;
    int r = (int)sqrt(radius*radius-j*j);
    BAR(sun-r,29+j,2*r+1,1,mix(p[3],p[2],(j+radius)*125/radius));
  }
  for (int i = 0; i < 142; ++i) {
    int high = 42 + (int)(6*sin((phase+i)*.12) + 2*sin(i*.36)) + next(&seed)%3;
    BAR(i, high, 1, 56-high, mix(p[0],p[1],154));
    int low = 46 + (int)(5*cos(phase+i*.1)) + next(&seed)%4;
    BAR(i, low, 1, 56-low, p[0]);
  }
  if (mode == 0) {
    for (int i=0; i<136;) {
      int w = 3+next(&seed)%4, h = 4+next(&seed)%20;
      BAR(i,56-h,w,h,0x0d0a21);
      for (int j=2; j<h; j+=3) if (next(&seed)%3) BAR(i+1,56-h+j,1,1,p[2]);
      i += w+1;
    }
  }
  BAR(0,56,142,21,0x0b0b20);
  if (mode == 1) {
    for (int j=0;j<21;j++) {
      if (j==0 || j==2 || j==5 || j==10 || j==18) BAR(0,56+j,142,1,p[1]);
      for (int a=-8;a<=8;++a) {
        int col=71+a*(7+j);
        if (col>=0 && col<142) BAR(col,56+j,1,1,p[1]);
      }
    }
  } else {
    for (int j=0;j<21;j++) {
      int width=1+next(&seed)%17;
      BAR(sun-width,56+j,width+next(&seed)%13,1,mix(p[2],p[0],j*11));
      for (int i=0;i<8;i++) {
        int a=next(&seed)%134;
        BAR(a,56+j,2+next(&seed)%7,1,mix(p[0],p[1],next(&seed)%166));
      }
    }
  }
#undef BAR
}

static void skyline(int x, int y, int width, int height, unsigned seed) {
  int i, j, k, a, b, r;
  Uint32 sky[] = {0x222046, 0x443570, 0x945383, 0xf48276, 0xffbc7c};
  int sun = 103 + (seed % 17);
#define P(i, j, w, h, c) scene_block(x, y, width, height, i, j, w, h, c)
  for (j = 0; j < 60; j++) {
    Uint32 c = mix(sky[j / 15], sky[j / 15 + 1], (j % 15) * 17);
    P(0, j, 164, 1, c);
  }
  for (i = 0; i < 60; i++) {
    a = next(&seed) % 161 + 1;
    b = next(&seed) % 31 + 1;
    P(a, b, 1, 1, i % 3 ? 0xb69bc7 : 0xfce6be);
    if (i % 13 == 0) {
      P(a - 1, b, 3, 1, 0xc0a1c9);
      P(a, b - 1, 1, 3, 0xffdbac);
    }
  }
  for (j = -20; j <= 20; j++) {
    r = (int)sqrt(420 - j * j);
    if (j > 0 && j % 4 == 0) continue;
    P(sun - r, 37 + j, 2 * r + 1, 1, mix(0xffedb5, 0xff9865, 6 * (j + 20)));
  }
  for (i = 0; i < 17; i++) {
    a = next(&seed) % 135;
    b = next(&seed) % 22 + 23;
    P(a, b, 5 + next(&seed) % 23, 1, 0xde7887);
    P(a + 8, b - 1, 5 + next(&seed) % 11, 1, 0xef8986);
  }
  for (i = 0; i < 164; i++) {
    int t = abs(i - 97);
    a = 49 - t / 10 + (int)(sin(i * .18) * 3 + sin(.4 * i) * 1.3) + next(&seed) % 2;
    b = 53 - t / 9 + (int)(sin(i * .12) * 3 + sin(.26 * i) * 2) + next(&seed) % 2;
    P(i, a, 1, 60 - a, 0x875283);
    P(i, b, 1, 60 - b, 0x4a396f);
    if (i % 3 == 0) {
      int h = 2 + next(&seed) % 6;
      P(i, 60 - h, i < 161 ? 3 : 2, h, 0x352c58);
      P(i + 1, 61 - h, 1, 1, 0xffb481);
    }
  }
  for (j = 60; j < 84; j++) {
    P(0, j, 164, 1, mix(0xad5880, 0x27254b, (j - 60) * 11));
    for (i = 0; i < 11; i++) {
      a = next(&seed) % 150;
      P(a, j, 2 + next(&seed) % 12, 1, 0x533664);
    }
    a = next(&seed) % 17;
    P(sun - a, j, 3 + next(&seed) % 19, 1, j < 68 ? 0xffb076 : 0xd57077);
    P(sun + next(&seed) % 12, j, 3, 1, 0xe9827c);
  }
  for (i = 0; i < 164; i++) {
    if (i < 79 || i > 118) {
      a = i < 79 ? 47 + i / 4 : 66 - (i - 118) / 3;
      a += (int)(sin(i * .18) * 2) + next(&seed) % 3;
      P(i, a, 1, 84 - a, 0x231f41);
    }
    if (i < 67 || i > 132) {
      b = i < 67 ? 60 + i / 3 : 82 - (i - 132) / 2;
      P(i, b, 1, 84 - b, 0x15172c);
      if (i % 4 == 0 && i >= 4 && i < 160) {
        int h = 5 + next(&seed) % 12;
        for (j = 0; j < h; j++) {
          r = j * 4 / h;
          P(i - r, b - h + j, 1 + 2 * r, 1, 0x15172c);
        }
      }
    }
  }
  /* Mast, cross bracing, warning beacon and radio waves. */
  for (j = 0; j <= 42; j++) {
    r = 1 + j * j / 220;
    P(39 - r, 20 + j, 2, 1, 0x181831);
    P(39 + r, 20 + j, 2, 1, 0x181831);
    if (!(j % 7)) P(38 - r, 20 + j, 4 + 2 * r, 1, 0x181831);
    k = (2 * r * (j % 7)) / 7;
    P(39 - r + k, 20 + j, 1, 1, 0x181831);
    P(39 + r - k, 20 + j, 1, 1, 0x181831);
  }
  P(39, 14, 2, 13, 0x181831);
  P(35, 21, 10, 2, 0x171831);
  P(38, 13, 4, 4, 0xff715d);
  P(39, 14, 2, 2, 0xffeda4);
  for (r = 7; r <= 13; r += 6)
    for (j = -r * 2 / 3; j <= r * 2 / 3; j++) {
      a = (int)(sqrt(r * r - j * j) + .5);
      P(39 - a, 15 + j, 1, 1, 0xffdaaa);
      P(40 + a, 15 + j, 1, 1, 0xffdaaa);
    }
#undef P
}

/* The desktop uses its own palette. Board pixels are copied separately. */
void copper(int x, int y, int w, Uint32 tint) {
  rect(x, y, w, 1, 0, mix(BASE, tint, 100));
  rect(x, y + 1, w, 1, 0, tint);
  rect(x, y + 2, w, 2, 0, mix(BASE, tint, 83));
}

/* Keep the starfield and perspective grid in the margins of dialogs.
 * It never covers a live terminal, media preview or thumbnail. */
void scene_backdrop(int modal) {
  rect(0, 0, 960, 672, 0, BASE);
  if (!modal) return;
  for (int j = 0; j < 20; j++) {
    Uint32 col = mix(BASE, 0x443782, (20 - j) * 5);
    rect(0, j * 6, 960, 6, 0, col);
  }
  for (unsigned i = 0; i < 204; i++) {
    int x = (i * 427 + 73 * i * i) % 954 + 3, y = (i * 257 + i * i * 11) % 517;
    int side = x < 132 || x > 826;
    Uint32 c = side ? (i % 2 ? 0x7882cc : 0x643e90) : 0x271f49;
    rect(x, y, 2, 2, 0, c);
    if (side && !(i % 7)) {
      rect(x - 3, y, 8, 1, 0, c);
      rect(x, y - 3, 1, 8, 0, c);
      rect(x, y, 2, 2, 0, 0xffd0ff);
    }
  }
  int top = 502;
  for (int j = 0; j < 18; j++) {
    int y = top + j * (j + 5) / 2;
    rect(0, y, 960, 1, 0, mix(BASE, 0x804dce, 57 - j));
  }
  for (int i = -18; i <= 18; i++) {
    int last = 480 + i * 28;
    for (int y = top; y < 672; y += 2) {
      /* Fixed-point projection keeps the horizon identical on CPUs that
       * round a multiply-add in one operation and those that round twice. */
      int x = (48000 + i * (2800 + (y - top) * 63)) / 100;
      if (x < 0 || x >= 960) break;
      rect(x < last ? x : last, y, 1 + abs(x - last), 1, 0, 0x261947);
      last = x;
    }
  }
  for (int i = 0; i < 4; i++) {
    int w = 60 - 9 * i;
    rect(0, 25 + i * 6, w, 3, 0, mix(BASE, VIOLET, 96 - i * 16));
    rect(960 - w, 25 + i * 6, w, 3, 0, mix(BASE, VIOLET, 96 - i * 16));
  }
}

/* The prompt and block cursor stay on the same baseline in every locale. */
int scene_title(int x, int y, const char *s, int width, Uint32 tint) {
  int size = 24;
  while (size > 16 && measure(s, size, BOLD) + measure(">  ", size, CODE) > width)
    --size;
  int lead = measure("> ", size, CODE), cursor = measure(" ", size, CODE) - 2;
  int room = width - lead - cursor - 4, used = measure(s, size, BOLD);
  label(x, y, ">", size, CODE, tint, lead);
  label(x + lead, y, s, size, BOLD, INK, room);
  if (used > room) return width;
  rect(x + lead + used + 4, y + size / 3 - 2, cursor, 3, 0, tint);
  return lead + used + 4 + cursor;
}

/* A night shift at the trading desk. The cabinet, drives and boot
 * display change with the selected machine, behind user captures. */
void studio(int x, int y, int width, int height, int platform, unsigned seed) {
  skyline(x, y, width, height, seed);
#define DOT(l, t, w, h, c) scene_block(x, y, width, height, l, t, w, h, c)
  int c64 = platform == PLATFORM_C64, pc = platform == PLATFORM_PC;
  Uint32 trim = platform_color(platform), dark = 0x100d2b;
  Uint32 plastic = c64 ? 0xf2bc8e : pc ? 0xd7cbac : 0xe7dfee;
  Uint32 shadow = c64 ? 0x97627a : 0x8681a3;
  Uint32 mid = mix(plastic, shadow, 120);
  /* Sunset outside the window, horizon, backlit edge of the desk. */
  for (int j = 0; j < 20; j++)
    DOT(0, 64 + j, 164, 1, mix(0x513666, dark, j * 12));
  DOT(0, 63, 164, 1, 0xfa7e9f);
  for (int i = -4; i <= 4; i++)
    for (int j = 0; j < 20; j++) {
      int pos = (7700 + i * (2000 + j * 68)) / 100;
      if (pos >= 0 && pos < 162) DOT(pos, 64 + j, 2, 1, 0x674280);
    }
  DOT(8, 76, 82, 3, dark);
  DOT(16, 54, 51, 13, dark);
  DOT(24, 56, 33, 7, shadow);
  DOT(22, 58, 37, 5, mid);
  /* CRT with a deep, stepped bezel. */
  DOT(9, 18, 59, 39, dark);
  DOT(12, 15, 53, 45, dark);
  DOT(11, 18, 55, 37, shadow);
  DOT(13, 16, 51, 41, shadow);
  DOT(11, 18, 51, 36, plastic);
  DOT(13, 16, 47, 40, plastic);
  DOT(14, 16, 45, 1, 0xffeee0);
  DOT(14, 19, 44, 32, shadow);
  DOT(15, 20, 43, 31, 0x4a365c);
  DOT(16, 21, 41, 29, dark);
  Uint32 field = c64 ? 0x4337a4 : pc ? 0x0b253a : platform == PLATFORM_AMIGA ? 0x254599 : 0x18283c;
  DOT(17, 23, 39, 25, field);
  DOT(19, 22, 35, 27, field);
  if (c64) {
    DOT(18, 23, 37, 25, 0x8274de);
    DOT(20, 25, 33, 21, field);
  }
  for (int i = 0; i < 5; i++)
    DOT(16 + i * 2, 53, 1, 2, shadow);
  DOT(53, 53, 4, 2, 0xec4347);
  DOT(54, 53, 2, 1, 0xffefd8);
  /* Little raster logo on the monitor. */
  const Uint32 ramp[] = {INK, 0xabfeff, 0x5fe2ff, 0x2791ed, 0xe29cff, 0xff80bd, 0xffd69a};
  for (int c = 0; c < 6; c++)
    for (int row = 0; row < 7; row++)
      for (int col = 0; col < 5; col++)
        if (signal_letters[c][row] & (16 >> col)) DOT(19 + c * 6 + col, 30 + row, 1, 1, ramp[row]);
  DOT(21, 40, 12, 1, trim);
  DOT(34, 39, 2, 3, INK);
  /* External drives and a modem with three tiny status lamps. */
  DOT(68, 43, 32, 24, dark);
  for (int j = 0; j < (pc ? 2 : 1); j++) {
    int top = pc ? 44 + j * 10 : 52;
    DOT(69, top, 29, 10, shadow);
    DOT(69, top, 27, 8, plastic);
    DOT(71, top + 2, 22, 4, 0x392946);
    DOT(73, top + 3, 18, 1, dark);
    DOT(83, top + 3, 3, 4, shadow);
    DOT(94, top + 4, 1, 2, RED);
  }
  if (!pc) {
    DOT(69, 44, 29, 7, shadow);
    DOT(69, 44, 28, 5, mid);
    DOT(70, 45, 26, 4, dark);
    for (int i = 0; i < 6; i++)
      DOT(73 + 3 * i, 46, 2, 1, i % 3 ? ACCENT : PEACH);
  }
  /* Keyboard deck, function keys and space bar. */
  for (int j = 0; j < 11; j++) {
    int l = 14 - j / 2, w = 46 + j / 2 * 2;
    DOT(l - 1, 64 + j, w + 2, 5, dark);
    DOT(l, 63 + j, w, 4, shadow);
    DOT(l, 62 + j, w, 3, plastic);
  }
  for (int j = 0; j < 4; j++)
    for (int i = 0; i < 14; i++) {
      int l = 16 + i * 3 - j / 2, top = 64 + 2 * j;
      DOT(l, top, 3, 2, i == 13 ? shadow : c64 ? 0x362634 : mid);
      DOT(l, top, 2, 1, i == 13 ? trim : c64 ? 0x71546a : 0xfff0de);
    }
  DOT(22, 72, 23, 2, c64 ? 0x47324c : mid);
  DOT(57, 66, 2, 1, RED);
  /* Three labelled diskettes. */
  for (int i = 0; i < 3; i++) {
    int l = 106 + 9 * i, t = 72 - i * 3;
    DOT(l, t, 19, 7, dark);
    DOT(l + 1, t, 16, 5, i == 1 ? 0x6249aa : 0x2a2355);
    DOT(l + 3, t + 1, 12, 2, i == 1 ? trim : 0xffacbf);
    DOT(l + 4, t + 1, 7, 1, dark);
  }
#undef DOT
}

/* Read-only scene previews use the original bitmap strikes. These byte
 * streams never go through the terminal or its control-sequence parser. */
void draw_scene_line(int x, int y, const unsigned char *line, int pet) {
  const SDL_Surface *rom = gfx_petscii_rom();
  if (pet && (!rom || rom->format->BytesPerPixel != 1 || rom->w < 256 || rom->h < 64)) return;
  int sx = pet ? 2 : 1;
  for (int i = 0; i < (pet ? 40 : 80) && line[i]; ++i) {
    if (line[i] == 32) continue;
    unsigned char c = pet ? screencode[line[i]] : line[i];
    const unsigned char *g =
        pet ? (const unsigned char *)rom->pixels + (c % 32) * 8 + (c / 32) * 8 * rom->pitch
            : cp437_glyph(c);
    for (int yy = 0; yy < 8; ++yy)
      for (int xx = 0; xx < 8; ++xx)
        if (pet ? g[yy * rom->pitch + xx] : (g[yy] & (0x80 >> xx)))
          rect(x + (8 * i + xx) * sx, y + yy * 2, sx, 2, 0, pet ? 0xada6ff : DIM);
  }
}
