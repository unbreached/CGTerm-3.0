#include <stdio.h>
#include <string.h>
#include <SDL.h>
#include "font.h"
#include "config.h"
#include "paths.h"
#include "gfx.h"
#include "keyboard.h"
#include "menu.h"
#include "clipboard.h"
#include <dirent.h>


MenuPainter menu_painter;
static enum MenuPage page;
static char page_title[512], page_text[256];
static int page_a, page_b;

void menu_page(enum MenuPage next, const char *title, const char *text, int a, int b) {
  page = next;
  if (title) snprintf(page_title, sizeof page_title, "%s", title);
  snprintf(page_text, sizeof page_text, "%s", text ? text : "");
  page_a = a;
  page_b = b;
  menu_dirty = SDL_TRUE;
}

SDL_bool menu_visible;
SDL_bool menu_dirty;
SDL_Surface *menu_surface;      /* fixed design size; all menu drawing goes here */
SDL_Surface *menu_composite;    /* window-sized; menu_surface scaled to fit (issue #6) */
SDL_Surface *cursorsurface;
int menu_width, menu_height;    /* == design size, so the layout never changes */

/* The menu is laid out at a fixed design size and then scaled to whatever the
 * window is, so the font grows with the window instead of staying tiny on big
 * screens (issue #6). The window menu area is always zoom*320 x zoom*200, the
 * same 1.6 aspect as this design, so the scale fills the screen with no bars. */
#define MENU_DESIGN_W 640
#define MENU_DESIGN_H 400
static int menu_comp_w, menu_comp_h;   /* window size the composite targets */

/* ------------------------------------------------------------------ *
 *  One menu colour palette, used everywhere so [D], labels and values *
 *  look the same on every screen. Pass straight to                    *
 *  font_draw_string_color (do not use inside a ?: — the commas break).  *
 * ------------------------------------------------------------------ */
#define PAL_BRACKET 0x00, 0xee, 0xff   /* the [ ] around a shortcut key */
#define PAL_KEY     0xff, 0xff, 0xff   /* the shortcut letter itself     */
#define PAL_KEY_RED 0xff, 0x40, 0x40   /* a destructive key (Quit)       */
#define PAL_LABEL   0x60, 0x80, 0xff   /* item / option text             */
#define PAL_TITLE   0xff, 0x40, 0x80   /* panel + section titles         */
#define PAL_DOT     0x30, 0x48, 0x60   /* dot leaders                    */
#define PAL_HINT    0x60, 0x80, 0xff   /* footer hints                   */

/* Value styles (right-hand side of a setting row). */
enum { OPTV_OFF, OPTV_ON, OPTV_NUM, OPTV_ACT };
static void menu_value_rgb(int vstyle, int *r, int *g, int *b) {
  switch (vstyle) {
    case OPTV_ON:  *r = 0x00; *g = 0xff; *b = 0x66; break;   /* on / active   */
    case OPTV_NUM: *r = 0xff; *g = 0xff; *b = 0x54; break;   /* number / mode */
    case OPTV_ACT: *r = 0x00; *g = 0xee; *b = 0xff; break;   /* an action     */
    default:       *r = 0x90; *g = 0x78; *b = 0x90; break;   /* off / muted   */
  }
}
static Uint32 transparent;
static Uint32 bgcolor;
static Uint32 fgcolor;
static Uint32 shadecolor;
static Uint32 hilitecolor;
static Uint32 inputbg;
static Uint32 cursorcolor;
static Uint32 selectcolor;
static Font *menu_font[6];  /* [0]=body, [1]=body(same), [2]=splash/header, [3]=rotozoom, [4]=c64pro, [5]=petscii */

/* Available splash fonts (24x32, 16x16 grid).
 * The index is what "splashfont = N" in the config file stores, so slots
 * are never renumbered. A NULL slot is a font that was removed in 3.0.8
 * because its licence does not allow redistribution (Maesto demo,
 * Blackentina 4F, Sportifity, Playful Boxes, Nano Pix demo); a config that
 * still names one gets SPLASH_FONT_DEFAULT. */
#define NUM_SPLASH_FONTS 11
#define SPLASH_FONT_DEFAULT 6
static const char *splash_font_files[NUM_SPLASH_FONTS] = {
  NULL,
  NULL,
  NULL,
  NULL,
  "fonts/youregone_grid.bmp",
  "fonts/PXFXDisco_grid.bmp",
  "fonts/c64pro_large.bmp",
  "fonts/editundo_grid.bmp",
  "fonts/edundot_grid.bmp",
  NULL,
  "fonts/Nihonium113_grid.bmp",
};
static const char *splash_font_names[NUM_SPLASH_FONTS] = {
  NULL,
  NULL,
  NULL,
  NULL,
  "Youre Gone",
  "PXFX Disco",
  "C64 Pro Mono",
  "Edit Undo",
  "Ed Undot",
  NULL,
  "Nihonium 113",
};

/* Available menu body fonts (10x12, 16x16 grid) */
#define NUM_MENU_FONTS 10
static const char *menu_font_files[NUM_MENU_FONTS] = {
  "fonts/homespun_grid.bmp",
  "fonts/welbut_grid.bmp",
  "fonts/youregone_10x12.bmp",
  "fonts/blrrpixs_grid.bmp",
  "fonts/racquetball_grid.bmp",
  "fonts/px10_grid.bmp",
  "fonts/c64pro_grid.bmp",
  "fonts/PXFXDisco_10x12.bmp",
  "fonts/editundo_10x12.bmp",
  "fonts/edundot_10x12.bmp",
};
static const char *menu_font_names[NUM_MENU_FONTS] = {
  "Homespun",
  "Welbut",
  "Youre Gone",
  "Blrrpixs",
  "Racquetball",
  "PX10",
  "C64 Pro Mono",
  "PXFX Disco",
  "Edit Undo",
  "Ed Undot",
};


#define drawpixel(X, Y, C) \
  memcpy(((Uint8 *) menu_surface->pixels) + menu_surface->pitch*(Y) + menu_surface->format->BytesPerPixel*(X), \
	 &(C), menu_surface->format->BytesPerPixel)
  /*
  ((unsigned char *)menu_surface->pixels)[menu_surface->pitch*(Y) + menu_surface->format->BytesPerPixel*(X)] = (C)
  */
#define SGN(X) ((X) > 0 ? 1 : ((X) == 0 ? 0 : -1))
#define ABS(X) ((X) > 0 ? (X) : (-X))

void menu_draw_line(int x1, int y1, int x2, int y2, Uint32 color)
{
  int lg_delta, sh_delta, cycle, lg_step, sh_step;

  SDL_LockSurface(menu_surface);

  lg_delta = x2 - x1;
  sh_delta = y2 - y1;
  lg_step = SGN(lg_delta);
  lg_delta = ABS(lg_delta);
  sh_step = SGN(sh_delta);
  sh_delta = ABS(sh_delta);

  if (sh_delta < lg_delta) {
    cycle = lg_delta / 2;
    while (x1 != x2) {
      drawpixel(x1, y1, color);
      cycle += sh_delta;
      if (cycle > lg_delta) {
	cycle -= lg_delta;
	y1 += sh_step;
      }
      x1 += lg_step;
    }
    drawpixel(x1, y1, color);
  }

  cycle = sh_delta / 2;
  while (y1 != y2) {
    drawpixel(x1, y1, color);
    cycle += lg_delta;
    if (cycle > sh_delta) {
      cycle -= sh_delta;
      x1 += lg_step;
    }
    y1 += sh_step;
  }
  drawpixel(x1, y1, color);

  SDL_UnlockSurface(menu_surface);
}


void menu_draw_box(int x1, int y1, int x2, int y2, Uint32 color) {
  menu_draw_line(x1, y1, x2, y1, color);
  menu_draw_line(x1, y1, x1, y2, color);
  menu_draw_line(x1, y2, x2, y2, color);
  menu_draw_line(x2, y1, x2, y2, color);
}


void menu_cls(void) {
  page = PAGE_LEGACY;
  SDL_FillRect(menu_surface, NULL, transparent);
  if (menu_visible) {
    menu_dirty = SDL_TRUE;
  }
}


/* Release everything menu_init() allocated. Font slots alias each other on
 * fallback (e.g. menu_font[1] == menu_font[0]), so free each distinct Font*
 * exactly once. Safe to call when nothing is allocated (all NULL). */
static void menu_free_resources(void) {
  int i, j;
  for (i = 0; i < 6; ++i) {
    if (menu_font[i] == NULL) continue;
    for (j = 0; j < i; ++j)
      if (menu_font[j] == menu_font[i]) break;   /* alias of an earlier slot */
    if (j == i) font_free(menu_font[i]);          /* distinct -> free once */
  }
  for (i = 0; i < 6; ++i) menu_font[i] = NULL;
  if (cursorsurface) { SDL_FreeSurface(cursorsurface); cursorsurface = NULL; }
  if (menu_surface) { SDL_FreeSurface(menu_surface); menu_surface = NULL; }
  if (menu_composite) { SDL_FreeSurface(menu_composite); menu_composite = NULL; }
}


int menu_init(int width, int height) {
  SDL_Surface *tempsurface;
  char fname[1024];
  /* Draw at the fixed design size; the composite is the real window, which the
   * design is scaled onto (issue #6). */
  menu_comp_w = width;
  menu_comp_h = height;
  menu_width = MENU_DESIGN_W;
  menu_height = MENU_DESIGN_H;
  menu_visible = SDL_FALSE;

  /* menu_init() is called again on every 40/80-column switch; release the
   * previous surfaces and fonts so they don't leak on each mode change. */
  menu_free_resources();

  if ((tempsurface = SDL_CreateRGBSurface(SDL_SWSURFACE|SDL_SRCALPHA, menu_width, menu_height, 32,
					   0x000000ff,
					   0x0000ff00,
					   0x00ff0000,
					   0xff000000)) == NULL) {
    return(1);
  }
  menu_surface = SDL_DisplayFormatAlpha(tempsurface);
  SDL_FreeSurface(tempsurface);
  if (menu_surface == NULL) {
    return(1);
  }
  /* Window-sized composite the design surface is scaled onto for display. */
  if ((tempsurface = SDL_CreateRGBSurface(SDL_SWSURFACE|SDL_SRCALPHA, menu_comp_w, menu_comp_h, 32,
					   0x000000ff, 0x0000ff00, 0x00ff0000, 0xff000000)) == NULL) {
    return(1);
  }
  menu_composite = SDL_DisplayFormatAlpha(tempsurface);
  SDL_FreeSurface(tempsurface);
  if (menu_composite == NULL) {
    return(1);
  }
  transparent = SDL_MapRGBA(menu_surface->format, 0, 0, 0, SDL_ALPHA_TRANSPARENT);
  bgcolor = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, 0xf0);
  fgcolor = SDL_MapRGBA(menu_surface->format, 0x40, 0x80, 0xff, SDL_ALPHA_OPAQUE);
  shadecolor = SDL_MapRGBA(menu_surface->format, 0x00, 0x00, 0x00, SDL_ALPHA_OPAQUE);
  hilitecolor = SDL_MapRGBA(menu_surface->format, 0xff, 0xff, 0xff, SDL_ALPHA_OPAQUE);
  inputbg = SDL_MapRGBA(menu_surface->format, 0x0e, 0x14, 0x28, 0xe0);
  cursorcolor = SDL_MapRGB(menu_surface->format, 0xc0, 0x80, 0xff);
  selectcolor = SDL_MapRGBA(menu_surface->format, 0x20, 0x60, 0xa0, 0xc0);

  font_init(menu_surface);

  /* Menu body font — selected by cfg_menufont */
  {
    int mfi = cfg_menufont;
    if (mfi < 0 || mfi >= NUM_MENU_FONTS) mfi = 0;
    path_build_asset(fname, sizeof(fname), menu_font_files[mfi]);
    if ((menu_font[0] = font_load_font(fname, 10, 12, 16, 16)) == NULL) {
      /* Fallback to original */
      path_build_asset(fname, sizeof(fname), "10x12yellow.bmp");
      if ((menu_font[0] = font_load_font(fname, 10, 12, 32, 4)) == NULL) {
        printf("Couldn't load menu font\n");
        menu_free_resources();   /* frees menu_surface and NULLs it */
        return(1);
      }
    }
    menu_font[1] = menu_font[0];
  }
  /* Splash/logo font — selected by cfg_splashfont (0..5) */
  {
    int fi = cfg_splashfont;
    if (fi < 0 || fi >= NUM_SPLASH_FONTS || splash_font_files[fi] == NULL) {
      fi = SPLASH_FONT_DEFAULT;
      cfg_splashfont = fi;
    }
    path_build_asset(fname, sizeof(fname), splash_font_files[fi]);
    if ((menu_font[2] = font_load_font(fname, 24, 32, 16, 16)) == NULL) {
      printf("Couldn't load %s (splash font, non-fatal)\n", fname);
      menu_font[2] = menu_font[1];
    }
  }

  /* Rotozoom effect font — PXFX Disco at 24x32 */
  path_build_asset(fname, sizeof(fname), "fonts/PXFXDisco_grid.bmp");
  if ((menu_font[3] = font_load_font(fname, 24, 32, 16, 16)) == NULL) {
    menu_font[3] = menu_font[2];
  }

  /* C64 Pro Mono font — for hex dump ASCII column and keyboard test */
  path_build_asset(fname, sizeof(fname), "fonts/c64pro_grid.bmp");
  if ((menu_font[4] = font_load_font(fname, 10, 12, 16, 16)) == NULL) {
    menu_font[4] = menu_font[0];
  }

  /* PETSCII font — 8x8 native C64 pixel size, grid position = PETSCII byte
   * Using lowercase/uppercase mode (E1xx) since most BBSes use this mode */
  path_build_asset(fname, sizeof(fname), "fonts/c64pro_petscii_lower.bmp");
  if ((menu_font[5] = font_load_font(fname, 8, 8, 16, 16)) == NULL) {
    menu_font[5] = menu_font[4];  /* fallback to regular C64 Pro */
  }

  if ((cursorsurface = SDL_CreateRGBSurface(SDL_SWSURFACE, 10, 12, 32,
					   0x000000ff,
					   0x0000ff00,
					   0x00ff0000,
					   0x00000000)) == NULL) {
    printf("Couldn't create cursor surface\n");
    /* free all distinct fonts + menu_surface (menu_font[1] aliases [0], so
     * the old two-call free here double-freed); cursorsurface is NULL. */
    menu_free_resources();
    return(1);
  }
  SDL_FillRect(cursorsurface, NULL, SDL_MapRGB(cursorsurface->format, 0xc0, 0x80, 0xff));
  SDL_SetAlpha(cursorsurface, SDL_SRCALPHA|SDL_RLEACCEL, 0x80);

  return(0);
}


/* Rebuild the window-sized composite by scaling the fixed-size menu_surface to
 * fit, nearest-neighbour, keeping the alpha channel. The window menu area has
 * the same 1.6 aspect as the design, so this fills it exactly; at the 2x zoom
 * the layout was tuned for it is a straight 1:1 copy (issue #6). */
void menu_update_composite(void) {
  int dw, dh, sw, sh, x, y;
  SDL_Surface *src = menu_surface, *dst = menu_composite;

  if (!src || !dst) return;
  if (menu_painter && page != PAGE_LEGACY) {
    menu_painter(page, page_title, page_text, page_a, page_b);
    return;
  }
  dw = src->w; dh = src->h; sw = dst->w; sh = dst->h;
  if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return;

  if (src->format->BytesPerPixel != 4 || dst->format->BytesPerPixel != 4) {
    /* Unexpected format: fall back to a centred 1:1 copy so the menu still
     * shows (just not scaled). */
    SDL_Rect d;
    SDL_FillRect(dst, NULL, SDL_MapRGBA(dst->format, 0, 0, 0, SDL_ALPHA_TRANSPARENT));
    d.x = (sw - dw) / 2; d.y = (sh - dh) / 2; d.w = dw; d.h = dh;
    SDL_SetAlpha(src, 0, 0);
    SDL_BlitSurface(src, NULL, dst, &d);
    return;
  }

  if (SDL_MUSTLOCK(src)) SDL_LockSurface(src);
  if (SDL_MUSTLOCK(dst)) SDL_LockSurface(dst);
  {
    Uint8 *sp = (Uint8 *)src->pixels;
    Uint8 *dp = (Uint8 *)dst->pixels;
    int spitch = src->pitch, dpitch = dst->pitch;
    if (sw < dw || sh < dh) {
      /* Shrinking (zoom 1 is half size): nearest neighbour drops every
       * second pixel row and column, which made all menu and help text
       * unreadable. Average the source pixels each window pixel covers. */
      for (y = 0; y < sh; y++) {
        int y0 = (y * dh) / sh, y1 = ((y + 1) * dh) / sh;
        Uint32 *drow = (Uint32 *)(dp + y * dpitch);
        if (y1 <= y0) y1 = y0 + 1;
        if (y1 > dh) y1 = dh;
        for (x = 0; x < sw; x++) {
          int x0 = (x * dw) / sw, x1 = ((x + 1) * dw) / sw;
          unsigned int c0 = 0, c1 = 0, c2 = 0, c3 = 0, n = 0;
          int xx, yy;
          if (x1 <= x0) x1 = x0 + 1;
          if (x1 > dw) x1 = dw;
          for (yy = y0; yy < y1; yy++) {
            Uint8 *px = sp + yy * spitch + x0 * 4;
            for (xx = x0; xx < x1; xx++, px += 4) {
              c0 += px[0]; c1 += px[1]; c2 += px[2]; c3 += px[3];
              n++;
            }
          }
          if (n == 0) n = 1;
          {
            Uint8 *out = (Uint8 *)&drow[x];
            out[0] = (Uint8)(c0 / n); out[1] = (Uint8)(c1 / n);
            out[2] = (Uint8)(c2 / n); out[3] = (Uint8)(c3 / n);
          }
        }
      }
    } else {
      for (y = 0; y < sh; y++) {
        int syr = (y * dh) / sh;                    /* nearest source row */
        Uint32 *drow = (Uint32 *)(dp + y * dpitch);
        Uint32 *srow = (Uint32 *)(sp + syr * spitch);
        for (x = 0; x < sw; x++) {
          drow[x] = srow[(x * dw) / sw];            /* nearest source column */
        }
      }
    }
  }
  if (SDL_MUSTLOCK(dst)) SDL_UnlockSurface(dst);
  if (SDL_MUSTLOCK(src)) SDL_UnlockSurface(src);
}


void menu_show(void) {
  menu_dirty = SDL_TRUE;
  menu_visible = SDL_TRUE;
}


void menu_hide(void) {
  page = PAGE_LEGACY;
  menu_dirty = SDL_TRUE;
  menu_visible = SDL_FALSE;
}


void menu_draw_borderbox(int x1, int y1, int x2, int y2) {
  SDL_Rect r;

  menu_draw_box(x1 - 4, y1 - 4, x2 + 4, y2 + 4, shadecolor);
  menu_draw_box(x1 - 3, y1 - 3, x2 + 3, y2 + 3, fgcolor);
  menu_draw_box(x1 - 2, y1 - 2, x2 + 2, y2 + 2, fgcolor);
  menu_draw_box(x1 - 1, y1 - 1, x2 + 1, y2 + 1, shadecolor);
  r.w = (x2 - x1) + 1;
  r.h = (y2 - y1) + 1;
  r.x = x1;
  r.y = y1;
  SDL_FillRect(menu_surface, &r, bgcolor);
}


void menu_print_key(int line, char *key, char *text) {
  int y;
  int x;

  y = menu_height / 2 - 140 + line * 12;
  x = menu_width / 2 - 135;

  if (key[0] == 0 && text[0] == '-') {
    /* Category header in hot pink */
    font_set_font(menu_font[1]);
    font_draw_string_color(x - 10, y, text, 0xff, 0x40, 0x80);
  } else if (key[0] != 0) {
    font_set_font(menu_font[1]);
    font_draw_string(x - strlen(key) * 5, y, key);
    font_set_font(menu_font[0]);
    font_draw_string(x + 26, y, text);
  }
}


static void menu_draw_item(int x, int y, const char *key, const char *text) {
  if (key[0]) {
    int klen = (int)strlen(key);
    /* "[" in cyan */
    font_set_font(menu_font[0]);
    font_draw_string_color(x, y, "[", 0x00, 0xee, 0xff);
    /* Key letter in white */
    font_set_font(menu_font[1]);
    font_draw_string_color(x + 10, y, key, 0xff, 0xff, 0xff);
    /* "]" in cyan */
    font_set_font(menu_font[0]);
    font_draw_string_color(x + 10 + klen * 10, y, "] ", 0x00, 0xee, 0xff);
    /* text in light blue (default) */
    font_draw_string_color(x + 30 + klen * 10, y, text, 0x60, 0x80, 0xff);
  } else if (key[0] == '\0' && text[0] == '\0') {
    /* empty spacer — do nothing */
  } else {
    font_set_font(menu_font[0]);
    font_draw_string(x, y, "    ");
    font_draw_string_color(x + 40, y, text, 0x60, 0x80, 0xff);
  }
}

static void menu_draw_item_redkey(int x, int y, const char *key, const char *text) {
  int klen = (int)strlen(key);
  font_set_font(menu_font[0]);
  font_draw_string_color(x, y, "[", 0x00, 0xee, 0xff);
  font_set_font(menu_font[1]);
  font_draw_string_color(x + 10, y, key, 0xff, 0x40, 0x40);
  font_set_font(menu_font[0]);
  font_draw_string_color(x + 10 + klen * 10, y, "] ", 0x00, 0xee, 0xff);
  font_draw_string_color(x + 30 + klen * 10, y, text, 0x60, 0x80, 0xff);
}

/* A setting shown as "[K] Label [value]" (used across the main menu). Same
 * palette as menu_draw_item, with the value bracketed and coloured by style.
 * valx is the x of the value's opening bracket. */
static void menu_draw_setting(int x, int y, const char *key, const char *label,
                              const char *value, int valx, int vstyle) {
  int klen = (int)strlen(key);
  int vr, vg, vb;
  menu_value_rgb(vstyle, &vr, &vg, &vb);
  font_set_font(menu_font[0]);
  font_draw_string_color(x, y, "[", PAL_BRACKET);
  font_set_font(menu_font[1]);
  font_draw_string_color(x + 10, y, key, PAL_KEY);
  font_set_font(menu_font[0]);
  font_draw_string_color(x + 10 + klen * 10, y, "] ", PAL_BRACKET);
  font_draw_string_color(x + 30 + klen * 10, y, label, PAL_LABEL);
  font_draw_string_color(valx, y, "[", PAL_BRACKET);
  font_draw_string_color(valx + 10, y, value, vr, vg, vb);
  font_draw_string_color(valx + 10 + (int)strlen(value) * 10, y, "]", PAL_BRACKET);
}

/* Draw section title centered within its quadrant, with colored brackets */
static void menu_draw_section_centered(int left, int right, int y, const char *title) {
  int title_len = (int)strlen(title);
  int total_w = (title_len + 4) * 10;  /* "[ " + title + " ]" */
  int tx = (left + right - total_w) / 2;
  font_set_font(menu_font[0]);
  font_draw_string_color(tx, y, "[ ", 0x00, 0xee, 0xff);
  font_set_font(menu_font[1]);
  font_draw_string_color(tx + 20, y, title, 0xff, 0x40, 0x80);
  font_set_font(menu_font[0]);
  font_draw_string_color(tx + 20 + title_len * 10, y, " ]", 0x00, 0xee, 0xff);
}

void menu_print_menu(struct menu *menu) {
  page = PAGE_LEGACY;
  int cx = menu_width / 2;
  int lx = 15;          /* left column x */
  int rx = cx + 10;     /* right column x */
  int ty;               /* current y */
  Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);
  Uint32 linecol = SDL_MapRGBA(menu_surface->format, 0x20, 0x40, 0x60, SDL_ALPHA_OPAQUE);

  (void)menu;  /* We draw our own layout */

  SDL_FillRect(menu_surface, NULL, solidbg);

  /* Big "CGTERM" logo — splash font at 2x scale, solid cyan */
  ty = 2;
  {
    const char *logo = "CGTERM";
    int logo_len = (int)strlen(logo);
    int logo_w = logo_len * 24 * 2;  /* 24px per char * 2x scale */
    int logo_x = (menu_width - logo_w) / 2;
    font_set_font(menu_font[2]);
    font_draw_string_color_scaled(logo_x, ty, logo, 0x00, 0xee, 0xff, 2);
  }

  /* Subtitle: "::: 3.0 - EPiC SCENE EDiTiON :::" with ::: in cyan */
  {
    const char *pre = ":::";
    const char *mid = " ELiTE C64 BBS SCENE EDiTiON ";
    const char *post = ":::";
    int mid_len = (int)strlen(mid);
    int total_w = 3 * 10 + mid_len * 10 + 3 * 10;
    int sub_x = (menu_width - total_w) / 2;
    font_set_font(menu_font[0]);
    font_draw_string_color(sub_x, ty + 68, pre, 0x00, 0xee, 0xff);
    font_draw_string_color(sub_x + 30, ty + 68, mid, 0x60, 0x80, 0xff);
    font_draw_string_color(sub_x + 30 + mid_len * 10, ty + 68, post, 0x00, 0xee, 0xff);
  }

  /* Horizontal divider */
  ty = ty + 86;
  menu_draw_line(lx, ty, menu_width - lx, ty, linecol);

  /* Vertical divider */
  menu_draw_line(cx, ty, cx, menu_height - 30, linecol);

  /* Top half — CONNECTION (left) and TRANSFERS & FiLES (right) */
  ty += 8;
  menu_draw_section_centered(lx, cx, ty, "CONNECTION");
  menu_draw_item(lx, ty + 28, "B", "Bookmarks");
  menu_draw_item(lx, ty + 42, "D", "Connect/Disconnect");
  menu_draw_item(lx, ty + 56, "R", "Reconnect");
  menu_draw_item(lx, ty + 70, "Y", "History");

  menu_draw_section_centered(rx, menu_width - lx, ty, "TRANSFERS & FiLES");
  menu_draw_item(rx, ty + 28, "T", "Transfer file");
  menu_draw_item(rx, ty + 42, "J", "Set paths");
  menu_draw_item(rx, ty + 56, "U", "Unjoin disk image");
  menu_draw_item(rx, ty + 70, "N", "New disk image");

  /* Horizontal divider — middle of screen */
  {
    int mid_y = menu_height / 2;
    menu_draw_line(lx, mid_y, menu_width - lx, mid_y, linecol);

    /* Bottom half — SCREEN & GFX (left) and SETTINGS (right) */
    ty = mid_y + 8;
    menu_draw_section_centered(lx, cx, ty, "SCREEN & GFX");
    menu_draw_item(lx, ty + 28, "L", "Load SEQ file");
    menu_draw_item(lx, ty + 42, "P", "Post SEQ to BBS");
    menu_draw_item(lx, ty + 56, "S", "Save screen");
    menu_draw_item(lx, ty + 70, "I", "Screenshot");
    menu_draw_setting(lx, ty + 84, "W", "Graphics",
                      gfx_get_font() == 0 ? "UPPER" : "lower", lx + 140, OPTV_NUM);
    menu_draw_setting(lx, ty + 98, "G", "Terminal",
                      cfg_termmode == 1 ? "ANSI" : "PETSCII", lx + 140, OPTV_NUM);

    menu_draw_item(lx, ty + 112, "C", "Record macro");
    menu_draw_item(lx, ty + 126, "V", "Play macro");
    menu_draw_item(lx, ty + 140, "A", "Abort");

    menu_draw_section_centered(rx, menu_width - lx, ty, "SETTINGS");
    /* Local echo shows its on/off state so you know the setting before you
     * connect (GitHub issue #7). */
    menu_draw_setting(rx, ty + 28, "E", "Local echo", cfg_localecho ? "ON" : "OFF",
                      rx + 200, cfg_localecho ? OPTV_ON : OPTV_OFF);
    menu_draw_item(rx, ty + 42, "F", "Fullscreen");
    menu_draw_item(rx, ty + 56, "Z", "Font settings");
    menu_draw_item(rx, ty + 70, "K", "Keyboard layout");

    {
      const char *csname = "US/UK";
      if (cfg_charset == 1) csname = "Swedish";
      else if (cfg_charset == 2) csname = "German";
      menu_draw_setting(rx, ty + 84, "H", "Charset", csname, rx + 200, OPTV_NUM);
    }
    menu_draw_setting(rx, ty + 98, "M", "Oldskool Mode", cfg_modem ? "ON" : "OFF",
                      rx + 200, cfg_modem ? OPTV_ON : OPTV_OFF);

    menu_draw_item(rx, ty + 112, "O", "Options");
    menu_draw_item(rx, ty + 126, "?", "Help");
    menu_draw_item(rx, ty + 140, "X", "Copy screen text");
    menu_draw_item_redkey(rx, ty + 154, "Q", "Quit CGTerm");
  }

  /* Transfer path at bottom */
  {
    int py = menu_height - 18;
    char truncpath[55];
    int maxchars = (menu_width - 140) / 10;

    font_set_font(menu_font[0]);
    font_draw_string_color(lx, py, "WAREZ DiR", 0xff, 0x40, 0x80);
    font_draw_string_color(lx + 90, py, ":>", 0x00, 0xff, 0x66);
    font_draw_string_color(lx + 110, py, " ", 0x00, 0xee, 0xff);
    if ((int)strlen(cfg_dldir) > maxchars) {
      snprintf(truncpath, sizeof(truncpath), "...%s", cfg_dldir + strlen(cfg_dldir) - maxchars + 3);
    } else {
      snprintf(truncpath, sizeof(truncpath), "%s", cfg_dldir);
    }
    font_draw_string_color(lx + 120, py, truncpath, 0x60, 0x80, 0xff);
  }

  /* Border */
  menu_draw_box(5, 5, menu_width - 6, menu_height - 6,
    SDL_MapRGBA(menu_surface->format, 0x40, 0x80, 0xff, SDL_ALPHA_OPAQUE));
}


void menu_update_input(const char *text, int cursorpos) {
  if (menu_painter) {
    menu_page(PAGE_INPUT, NULL, text, cursorpos, 0);
    return;
  }
  SDL_Rect r;
  int cy = menu_height / 2;

  r.w = menu_width - 40;
  r.h = 14;
  r.x = 21;
  r.y = cy + 3;
  SDL_FillRect(menu_surface, &r, inputbg);
  font_set_font(menu_font[0]);
  font_draw_string(22, cy + 4, text);
  menu_dirty = SDL_TRUE;
  r.x = cursorpos * 10 + 22;
  r.y = cy + 4;
  SDL_BlitSurface(cursorsurface, NULL, menu_surface, &r);
}


void menu_draw_input(const char *title) {
  if (menu_painter) {
    menu_page(PAGE_INPUT, title, NULL, 0, 0);
    return;
  }
  int cy = menu_height / 2;
  Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);
  SDL_FillRect(menu_surface, NULL, solidbg);
  menu_draw_borderbox(15, cy - 20, menu_width - 16, cy + 20);
  font_set_font(menu_font[0]);
  font_draw_string(22, cy - 16, title);
}


void menu_update_xfer(int direction, int protocol) {
  if (menu_painter) {
    menu_page(PAGE_TRANSFER, NULL, NULL, direction, protocol);
    return;
  }
  SDL_Rect r;

  r.x = 68;
  r.y = 8;
  r.w = menu_width - 68 * 2;
  r.h = menu_height - 8 * 2;
  SDL_FillRect(menu_surface, &r, bgcolor);

  r.x = 80;
  r.w = 160;
  r.h = 13;

  if (direction) {
    r.y = 37 - 12 + direction * 12;
    SDL_FillRect(menu_surface, &r, cursorcolor);
    menu_dirty = SDL_TRUE;
  }

  if (protocol) {
    r.y = 101 - 12 + protocol * 12;
    SDL_FillRect(menu_surface, &r, cursorcolor);
    menu_dirty = SDL_TRUE;
  }

  font_set_font(menu_font[1]);
  font_draw_string(70, 19, "    Direction");
  font_draw_string(80, 38, " S  ");
  font_draw_string(80, 50, " R  ");
  font_set_font(menu_font[0]);
  font_draw_string(112, 38, "Send file");
  font_draw_string(112, 50, "Receive file");

  font_set_font(menu_font[1]);
  font_draw_string(70, 83, "    Protocol");
  font_draw_string(80, 102, " X  ");
  font_draw_string(80, 114, " C  ");
  font_draw_string(80, 126, " 1  ");
  font_draw_string(80, 138, " P  ");
  font_draw_string(80, 150, " W  ");
  font_draw_string(80, 162, " M  ");
  font_draw_string(80, 174, " Z  ");
  font_set_font(menu_font[0]);
  font_draw_string(112, 102, "Xmodem");
  font_draw_string(112, 114, "Xmodem/CRC");
  font_draw_string(112, 126, "Xmodem-1k");
  font_draw_string(112, 138, "Punter");
  font_draw_string(112, 150, "Rainbow");
  font_draw_string(112, 162, "Multi Punter");
  font_draw_string(112, 174, "Zmodem (batch)");

  font_set_font(menu_font[1]);
  font_draw_string(84, 195, "Return");
  font_set_font(menu_font[0]);
  font_draw_string(154, 195, "to start (last choice preselected)");
}


void menu_draw_xfer(void) {
  menu_cls();
  menu_draw_borderbox(67, 7, menu_width - 68, menu_height - 8);
  menu_update_xfer(0, 0);
}


char *proto[] = {
  "",
  "Xmodem",
  "Xmodem/CRC",
  "Xmodem-1k",
  "Punter",
  "Rainbow",
  "Multi Punter",
  "Zmodem"
};

char *dir[] = {
  "",
  "send",
  "receive"
};


/* Stored state for the transfer progress display. A C*Base multi-punter
 * announcement can carry more than a bare 16-char C64 name, so keep enough
 * room that the shown name is not clipped mid-filename. */
static char xfer_disp_filename[64];
static char xfer_disp_direction[16];
static char xfer_disp_protocol[16];

/* PETSCII preview mode for SEQ posting */
static int xfer_seq_preview_mode = 0;
static int seq_cx = 0, seq_cy = 0;  /* cursor position */
static int seq_color = 1;  /* current C64 color (default white) */
static int seq_reverse = 0;

/* Raw data ring buffer for hex dump display */
#define XFER_HEXDUMP_SIZE 256
static unsigned char xfer_hexbuf[XFER_HEXDUMP_SIZE];
static int xfer_hexpos = 0;
static int xfer_hexcount = 0;

static int xfer_anim_direction = 0;
static int xfer_anim_frame = 0;

void menu_xfer_set_seq_preview(int enabled) {
  xfer_seq_preview_mode = enabled;
  seq_cx = 0; seq_cy = 0;
  seq_color = 1; seq_reverse = 0;
}

void menu_xfer_feed_byte(unsigned char b) {
  xfer_hexbuf[xfer_hexpos] = b;
  xfer_hexpos = (xfer_hexpos + 1) % XFER_HEXDUMP_SIZE;
  if (xfer_hexcount < XFER_HEXDUMP_SIZE) xfer_hexcount++;

  /* In SEQ preview mode, render each byte immediately */
  if (xfer_seq_preview_mode) {
    static const int c64_r[] = {0x00,0xff,0x88,0x70,0x88,0x35,0x20,0xcf,0x88,0x55,0xbb,0x55,0x77,0x70,0x58,0x99};
    static const int c64_g[] = {0x00,0xff,0x00,0xa4,0x00,0xa8,0x00,0xd8,0x54,0x43,0x44,0x55,0x77,0xff,0x6f,0x99};
    static const int c64_b[] = {0x00,0xff,0x00,0xb7,0xa8,0x00,0xcc,0x00,0x1e,0x00,0x44,0x55,0x77,0x78,0xff,0x99};
    int lx = 15;
    int cols = 40;
    int max_rows = (menu_height - 210) / 8;

    /* Color control codes */
    switch (b) {
      case 0x05: seq_color = 1; return;
      case 0x1c: seq_color = 2; return;
      case 0x1e: seq_color = 5; return;
      case 0x1f: seq_color = 6; return;
      case 0x81: seq_color = 8; return;
      case 0x90: seq_color = 0; return;
      case 0x95: seq_color = 9; return;
      case 0x96: seq_color = 10; return;
      case 0x97: seq_color = 11; return;
      case 0x98: seq_color = 12; return;
      case 0x99: seq_color = 13; return;
      case 0x9a: seq_color = 14; return;
      case 0x9b: seq_color = 15; return;
      case 0x9c: seq_color = 4; return;
      case 0x9e: seq_color = 7; return;
      case 0x9f: seq_color = 3; return;
      case 0x12: seq_reverse = 1; return;
      case 0x92: seq_reverse = 0; return;
      case 0x0d: seq_cx = 0; seq_cy++; return;
      case 0x11: seq_cy++; return;
      case 0x91: if (seq_cy > 0) seq_cy--; return;
      case 0x1d: seq_cx++; return;
      case 0x9d: if (seq_cx > 0) seq_cx--; return;
      case 0x13: seq_cx = 0; seq_cy = 0; return;
      case 0x14: if (seq_cx > 0) seq_cx--; return;
      default: break;
    }

    if (b < 0x20) return;  /* skip other control chars */

    /* Scroll if past bottom */
    if (seq_cy >= max_rows) {
      /* TODO: could scroll the surface, for now just wrap */
      seq_cy = 0;
      /* Clear preview area */
      SDL_Rect clr;
      clr.x = lx; clr.y = 154; clr.w = menu_width - lx * 2; clr.h = max_rows * 8;
      SDL_FillRect(menu_surface, &clr, bgcolor);
    }

    /* Draw the character using PETSCII font (grid position = byte value) */
    if (seq_cx < cols && seq_cy < max_rows) {
      int px = lx + seq_cx * 8;
      int py = 154 + seq_cy * 8;
      int r = c64_r[seq_color], g = c64_g[seq_color], bl = c64_b[seq_color];
      char ch[2];
      ch[1] = 0;
      ch[0] = (char)b;  /* byte value = grid position in PETSCII font */

      font_set_font(menu_font[5]);  /* PETSCII font */
      if (seq_reverse) {
        SDL_Rect rbg;
        rbg.x = px; rbg.y = py; rbg.w = 8; rbg.h = 8;
        SDL_FillRect(menu_surface, &rbg,
          SDL_MapRGBA(menu_surface->format, r, g, bl, SDL_ALPHA_OPAQUE));
        font_draw_string_color(px, py, ch, 0x00, 0x00, 0x00);
      } else {
        font_draw_string_color(px, py, ch, r, g, bl);
      }

      seq_cx++;
      if (seq_cx >= cols) {
        seq_cx = 0;
        seq_cy++;
      }
      menu_dirty = SDL_TRUE;
    }
  }
}

TransferView menu_transfer;
static char xfer_last_message[64] = "";

/* The last status text a transfer protocol reported. */
const char *menu_xfer_last_message(void) { return xfer_last_message; }

void menu_update_xfer_progress(const char *message, int bytes, int total) {
  page = PAGE_LEGACY;
  SDL_Rect r;
  char line[80];
  int size;
  int blocks;
  static Uint32 xfer_start_ticks = 0;
  static int xfer_started = 0;
  Uint32 now;
  int speed_bps = 0;
  int lx = 15;
  int bar_w = menu_width - 30;
  Uint32 linecol = SDL_MapRGBA(menu_surface->format, 0x20, 0x40, 0x60, SDL_ALPHA_OPAQUE);

  if (bytes < 0) bytes = 0;
  if (total < 0) total = 0;
  if (total > 0 && bytes > total) bytes = total;

  now = SDL_GetTicks();
  if (!xfer_started || bytes == 0) {
    xfer_start_ticks = now;
    xfer_started = 1;
    xfer_hexcount = 0;
    xfer_hexpos = 0;
  }
  {
    Uint32 elapsed = now - xfer_start_ticks;
    if (elapsed > 500 && bytes > 0) {
      speed_bps = (int)((long long)bytes * 1000 / elapsed);
    }
  }

  if (menu_painter) {
    if (message && message[0])
      snprintf(xfer_last_message, sizeof xfer_last_message, "%s", message);
    menu_transfer.bytes_per_sec = speed_bps;
    menu_transfer.count = xfer_hexcount;
    int start = xfer_hexpos + XFER_HEXDUMP_SIZE - xfer_hexcount;
    for (int i = 0; i < xfer_hexcount; ++i)
      menu_transfer.data[i] = xfer_hexbuf[(start + i) % XFER_HEXDUMP_SIZE];
    menu_page(PAGE_PROGRESS, xfer_disp_filename, xfer_disp_protocol, bytes, total);
    return;
  }
  /* Clear dynamic area — only clear above preview in SEQ mode */
  r.x = 8; r.y = 70; r.w = menu_width - 16;
  r.h = xfer_seq_preview_mode ? 66 : (menu_height - 110);
  SDL_FillRect(menu_surface, &r, bgcolor);

  font_set_font(menu_font[0]);

  /* Filename — cyan label, white value */
  font_draw_string_color(lx, 74, "FiLE:", 0x00, 0xee, 0xff);
  font_draw_string_color(lx + 60, 74, xfer_disp_filename, 0xff, 0xff, 0xff);

  /* Block count — cyan label, neon green value */
  blocks = (int)((bytes + 253LL) / 254);
  if (total > 0) {
    int total_blocks = (int)((total + 253LL) / 254);
    snprintf(line, sizeof(line), "%d / %d", blocks, total_blocks);
  } else {
    snprintf(line, sizeof(line), "%d", blocks);
  }
  font_draw_string_color(lx, 88, "BLOCKS:", 0x00, 0xee, 0xff);
  font_draw_string_color(lx + 80, 88, line, 0x00, 0xff, 0x66);

  /* Bytes + speed — cyan label, values in different colors */
  if (speed_bps > 0 && total > 0) {
    /* known size (uploads, ZMODEM, Rainbow): percentage and time left */
    int pct = (int)((long long)bytes * 100 / total);
    int eta = (total - bytes) / speed_bps;
    snprintf(line, sizeof(line), "%d bytes  (%d B/s)  %d%%  %d:%02d left",
             bytes, speed_bps, pct, eta / 60, eta % 60);
  } else if (speed_bps > 0) {
    snprintf(line, sizeof(line), "%d bytes  (%d B/s)", bytes, speed_bps);
  } else {
    snprintf(line, sizeof(line), "%d bytes", bytes);
  }
  font_draw_string_color(lx, 102, "DATA:", 0x00, 0xee, 0xff);
  font_draw_string_color(lx + 60, 102, line, 0xff, 0xff, 0xff);

  /* Progress bar — full width */
  r.x = lx; r.y = 118; r.w = bar_w; r.h = 12;
  SDL_FillRect(menu_surface, &r, inputbg);

  if (total > 0) {
    size = (int)(((long long)bar_w * bytes) / total);
  } else {
    size = bytes % bar_w;
  }
  if (size < 0) size = 0;
  if (size > bar_w) size = bar_w;
  if (size > 0) {
    r.w = size;
    SDL_FillRect(menu_surface, &r,
      SDL_MapRGBA(menu_surface->format, 0x00, 0xcc, 0xff, SDL_ALPHA_OPAQUE));
  }

  /* Percentage text on the bar */
  if (total > 0) {
    int pct = (int)((long long)bytes * 100 / total);
    snprintf(line, sizeof(line), "%d%%", pct);
    font_draw_string_color(lx + bar_w / 2 - 15, 119, line, 0xff, 0xff, 0xff);
  }

  /* Transfer animation — pixel art C64 + floppy with animated data flow */
  {
    int ax = menu_width - 185;
    int ay = 52;
    int f = xfer_anim_frame % 12;
    SDL_Rect icon;
    Uint32 c64col = SDL_MapRGBA(menu_surface->format, 0x60, 0x80, 0xff, SDL_ALPHA_OPAQUE);
    Uint32 floppycol = SDL_MapRGBA(menu_surface->format, 0xff, 0x40, 0x80, SDL_ALPHA_OPAQUE);
    Uint32 datacol = SDL_MapRGBA(menu_surface->format, 0x00, 0xff, 0x66, SDL_ALPHA_OPAQUE);
    Uint32 darkcol = SDL_MapRGBA(menu_surface->format, 0x20, 0x30, 0x50, SDL_ALPHA_OPAQUE);
    int left_x, right_x;

    /* Draw C64 computer icon (left or right depending on direction) */
    /* Simple: monitor shape = rectangle with screen inside */
    if (xfer_anim_direction == 0) {
      /* Download: modem on left, floppy on right */
      left_x = ax; right_x = ax + 130;
    } else {
      /* Upload: floppy on left, modem on right */
      left_x = ax; right_x = ax + 130;
    }

    /* Left icon: modem/PC (download) or floppy (upload) */
    if (xfer_anim_direction == 0) {
      /* PC/Modem: monitor shape */
      icon.x = left_x; icon.y = ay; icon.w = 30; icon.h = 20;
      SDL_FillRect(menu_surface, &icon, c64col);
      icon.x = left_x+2; icon.y = ay+2; icon.w = 26; icon.h = 14;
      SDL_FillRect(menu_surface, &icon, darkcol);
      icon.x = left_x+5; icon.y = ay+20; icon.w = 20; icon.h = 3;
      SDL_FillRect(menu_surface, &icon, c64col);
      font_set_font(menu_font[0]);
      font_draw_string_color(left_x+1, ay+22, "PC", 0x60, 0x80, 0xff);
    } else {
      /* 1541 floppy: box with slot */
      icon.x = left_x; icon.y = ay; icon.w = 35; icon.h = 22;
      SDL_FillRect(menu_surface, &icon, floppycol);
      icon.x = left_x+3; icon.y = ay+3; icon.w = 29; icon.h = 8;
      SDL_FillRect(menu_surface, &icon, darkcol);
      icon.x = left_x+12; icon.y = ay+15; icon.w = 6; icon.h = 4;
      SDL_FillRect(menu_surface, &icon, datacol); /* LED */
      font_set_font(menu_font[0]);
      font_draw_string_color(left_x-2, ay+22, "1541", 0xff, 0x40, 0x80);
    }

    /* Right icon: floppy (download) or PC (upload) */
    if (xfer_anim_direction == 0) {
      /* 1541 floppy */
      icon.x = right_x; icon.y = ay; icon.w = 35; icon.h = 22;
      SDL_FillRect(menu_surface, &icon, floppycol);
      icon.x = right_x+3; icon.y = ay+3; icon.w = 29; icon.h = 8;
      SDL_FillRect(menu_surface, &icon, darkcol);
      icon.x = right_x+12; icon.y = ay+15; icon.w = 6; icon.h = 4;
      SDL_FillRect(menu_surface, &icon, datacol);
      font_set_font(menu_font[0]);
      font_draw_string_color(right_x-2, ay+22, "1541", 0xff, 0x40, 0x80);
    } else {
      /* PC/Modem */
      icon.x = right_x; icon.y = ay; icon.w = 30; icon.h = 20;
      SDL_FillRect(menu_surface, &icon, c64col);
      icon.x = right_x+2; icon.y = ay+2; icon.w = 26; icon.h = 14;
      SDL_FillRect(menu_surface, &icon, darkcol);
      icon.x = right_x+5; icon.y = ay+20; icon.w = 20; icon.h = 3;
      SDL_FillRect(menu_surface, &icon, c64col);
      font_set_font(menu_font[0]);
      font_draw_string_color(right_x+1, ay+22, "PC", 0x60, 0x80, 0xff);
    }

    /* Animated data packets flowing between the icons */
    {
      int pi, packet_x;
      int gap = right_x - left_x - 35;
      for (pi = 0; pi < 3; pi++) {
        int phase = (f + pi * 4) % 12;
        packet_x = left_x + 35 + (gap * phase) / 12;
        if (xfer_anim_direction == 1) {
          /* Upload: reverse direction */
          packet_x = right_x - (gap * phase) / 12;
        }
        icon.x = packet_x; icon.y = ay + 8; icon.w = 6; icon.h = 4;
        SDL_FillRect(menu_surface, &icon, datacol);
      }
    }

    xfer_anim_frame++;
  }

  /* Horizontal divider */
  menu_draw_line(lx, 136, menu_width - lx, 136, linecol);

  if (xfer_seq_preview_mode) {
    /* PETSCII preview — characters drawn in real-time by menu_xfer_feed_byte.
     * Only draw the title, don't touch the preview area below. */
    font_draw_string_color(lx, 140, "PETSCii PREViEW:", 0xff, 0x40, 0x80);
  } else {

  /* Raw hex dump title */
  font_draw_string_color(lx, 140, "RAW DATA:", 0xff, 0x40, 0x80);

  /* Hex dump — body font for hex, C64 Pro for ASCII column */
  font_set_font(menu_font[0]);
  if (xfer_hexcount > 0) {
    int row, col;
    int max_rows = (menu_height - 210) / 12;
    /* 30px per hex byte + 10px per ascii char + offset(55) + margins */
    int bytes_per_row = (menu_width - 85) / 40;
    int shown = 0;
    int total_to_show = xfer_hexcount;
    int start_idx;

    if (bytes_per_row > 16) bytes_per_row = 16;
    if (bytes_per_row < 4) bytes_per_row = 4;
    if (max_rows < 1) max_rows = 1;
    if (total_to_show > max_rows * bytes_per_row)
      total_to_show = max_rows * bytes_per_row;

    start_idx = (xfer_hexpos - total_to_show + XFER_HEXDUMP_SIZE) % XFER_HEXDUMP_SIZE;

    for (row = 0; row < max_rows && shown < total_to_show; row++) {
      int hy = 154 + row * 12;
      char hex_part[80];
      char asc_part[20];
      int hp = 0, ap = 0;

      memset(hex_part, 0, sizeof(hex_part));
      memset(asc_part, 0, sizeof(asc_part));

      /* Offset */
      snprintf(line, sizeof(line), "%04X:", (bytes - total_to_show + shown) & 0xFFFF);
      font_draw_string_color(lx, hy, line, 0x60, 0x60, 0x80);

      for (col = 0; col < bytes_per_row && shown < total_to_show; col++) {
        unsigned char b = xfer_hexbuf[(start_idx + shown) % XFER_HEXDUMP_SIZE];
        hp += snprintf(hex_part + hp, sizeof(hex_part) - hp, "%02X ", b);
        if (ap < 17) asc_part[ap++] = (b >= 0x20 && b < 0x7f) ? (char)b : '.';
        shown++;
      }
      asc_part[ap] = 0;

      font_set_font(menu_font[0]);
      font_draw_string_color(lx + 55, hy, hex_part, 0x60, 0x80, 0xff);
      /* ASCII column in C64 Pro font */
      {
        int asc_x = menu_width - (bytes_per_row * 10) - 15;
        font_set_font(menu_font[4]);
        font_draw_string_color(asc_x, hy, asc_part, 0x00, 0xff, 0x66);
        font_set_font(menu_font[0]);
      }
    }
  }
  } /* end else (hex dump mode) */

  /* Restore body font for hints */
  font_set_font(menu_font[0]);

  /* ESC hint — inside the frame */
  font_draw_string_color(lx, menu_height - 54, "Esc ", 0xff, 0x40, 0x80);
  font_draw_string_color(lx + 40, menu_height - 54, "cancel transfer", 0x60, 0x80, 0xff);

  /* What the protocol is doing right now (retries, timeouts, the reason
   * for a failure), to the right of the hint. */
  if (message && message[0]) {
    snprintf(xfer_last_message, sizeof(xfer_last_message), "%s", message);
  }
  r.x = lx + 200; r.y = menu_height - 56; r.w = menu_width - lx - 200 - 10; r.h = 14;
  SDL_FillRect(menu_surface, &r, bgcolor);
  if (xfer_last_message[0]) {
    char shown[40];
    snprintf(shown, sizeof(shown), "%.*s", (int)sizeof(shown) - 1, xfer_last_message);
    font_draw_string_color(lx + 200, menu_height - 54, shown, 0xff, 0xdd, 0x44);
  }

  menu_dirty = SDL_TRUE;
}



/* Redirect block-based progress to the unified progress display */
void menu_update_xfer_block_progress(const char *status, const char *protocol, int current_blocks, int total_blocks) {
  int current_bytes = current_blocks * 254;
  int total_bytes = total_blocks > 0 ? total_blocks * 254 : 0;
  (void)status;
  (void)protocol;
  menu_update_xfer_progress("Transferring...", current_bytes, total_bytes);
}

void menu_draw_xfer_progress(const char *filename, int direction, int protocol) {
  char s[64];

  /* Store state for update calls */
  snprintf(xfer_disp_filename, sizeof(xfer_disp_filename), "%s", filename);
  snprintf(xfer_disp_direction, sizeof(xfer_disp_direction), "%s", dir[direction]);
  snprintf(xfer_disp_protocol, sizeof(xfer_disp_protocol), "%s", proto[protocol]);
  xfer_anim_direction = direction;
  xfer_anim_frame = 0;
  xfer_last_message[0] = 0;

  menu_cls();
  if (menu_painter) {
    menu_transfer.sending = direction == 1;
    menu_transfer.seq = xfer_seq_preview_mode;
    SDL_FillRect(menu_surface, NULL, SDL_MapRGBA(menu_surface->format, 0, 0, 0, 255));
    menu_update_xfer_progress("", 0, 0);
    return;
  }
  menu_draw_borderbox(7, 47, menu_width - 8, menu_height - 38);

  /* [protocol]: uploading/downloading — colored */
  font_set_font(menu_font[0]);
  font_draw_string_color(15, 52, "[", 0x00, 0xee, 0xff);
  font_draw_string_color(25, 52, proto[protocol], 0xff, 0x40, 0x80);
  snprintf(s, sizeof(s), "]: %sing",
    direction == 1 ? "upload" : "download");
  font_draw_string_color(25 + (int)strlen(proto[protocol]) * 10, 52, s, 0x00, 0xee, 0xff);
}


void menu_draw_rectangle(void) {
  menu_cls();
  menu_draw_borderbox(67, 57, menu_width - 68, menu_height - 48);
  font_set_font(menu_font[1]);
  font_draw_string(108, 70, "Rectangle");
  font_draw_string(80, 90, " S  ");
  font_draw_string(80, 102, " X  ");
  font_draw_string(80, 114, " C  ");
  font_draw_string(80, 126, " V  ");
  font_set_font(menu_font[0]);
  font_draw_string(112, 90, "Set corner");
  font_draw_string(112, 102, "Cut");
  font_draw_string(112, 114, "Copy");
  font_draw_string(112, 126, "Paste");
}


#include <math.h>

/* ------------------------------------------------------------------ */
/*  Demo-style splash screen                                          */
/* ------------------------------------------------------------------ */

#define SPLASH_NUM_STARS 60

static struct { float x, y, z; } splash_stars[SPLASH_NUM_STARS];
static int splash_stars_inited = 0;

static unsigned int splash_rng_state = 12345;
static unsigned int splash_rand(void) {
  splash_rng_state ^= splash_rng_state << 13;
  splash_rng_state ^= splash_rng_state >> 17;
  splash_rng_state ^= splash_rng_state << 5;
  return splash_rng_state;
}

static void splash_init_stars(void) {
  int i;
  for (i = 0; i < SPLASH_NUM_STARS; i++) {
    splash_stars[i].x = (float)((int)(splash_rand() % 320) - 160);
    splash_stars[i].y = (float)((int)(splash_rand() % 200) - 100);
    splash_stars[i].z = (float)(splash_rand() % 256 + 1);
  }
  splash_stars_inited = 1;
}

void menu_draw_splash_frame(int frame, const char *dlpath, const char *ulpath) {
  SDL_Rect r;
  int i, sx, sy;
  float t = frame * 0.02f;
  int w = menu_width;
  int h = menu_height;
  Uint32 black = SDL_MapRGBA(menu_surface->format, 0x05, 0x08, 0x15, 0xf0);

  if (!splash_stars_inited) splash_init_stars();

  /* Dark blue background */
  {
    Uint32 bg = SDL_MapRGBA(menu_surface->format, 0x08, 0x08, 0x30, SDL_ALPHA_OPAQUE);
    SDL_FillRect(menu_surface, NULL, bg);
  }

  /* Raster bars */
  SDL_LockSurface(menu_surface);
  for (i = 0; i < h; i++) {
    float wave = sinf(t * 3.0f + i * 0.04f) * 0.5f + 0.5f;
    int rr = (int)(wave * 40);
    int gg = (int)(wave * 20);
    int bb = (int)(60 + wave * 40);
    Uint32 col = SDL_MapRGBA(menu_surface->format, rr, gg, bb, SDL_ALPHA_OPAQUE);
    r.x = 0; r.y = i; r.w = w; r.h = 1;
    SDL_FillRect(menu_surface, &r, col);
  }
  SDL_UnlockSurface(menu_surface);

  /* Starfield */
  SDL_LockSurface(menu_surface);
  for (i = 0; i < SPLASH_NUM_STARS; i++) {
    int bright;
    Uint32 scol;
    splash_stars[i].z -= 1.2f;
    if (splash_stars[i].z <= 0) {
      splash_stars[i].x = (float)((int)(splash_rand() % 320) - 160);
      splash_stars[i].y = (float)((int)(splash_rand() % 200) - 100);
      splash_stars[i].z = 256.0f;
    }
    sx = (int)(splash_stars[i].x * 256.0f / splash_stars[i].z) + w / 2;
    sy = (int)(splash_stars[i].y * 256.0f / splash_stars[i].z) + h / 2;
    if (sx < 0 || sx >= w || sy < 0 || sy >= h) continue;
    bright = (int)(255 - splash_stars[i].z);
    if (bright < 40) bright = 40;
    if (bright > 255) bright = 255;
    scol = SDL_MapRGBA(menu_surface->format, bright, bright, bright, SDL_ALPHA_OPAQUE);
    drawpixel(sx, sy, scol);
  }
  SDL_UnlockSurface(menu_surface);

  /* ---- Cycling demo effects in center area ---- */
  {
    /* Effect area: below title, above scroller */
    int ey_top = 55;
    int ey_bot = h - 102;
    int eh = ey_bot - ey_top;
    int ecx = w / 2;
    int ecy = ey_top + eh / 2;

    /* 5 effects, ~300 frames (~6 sec) each, last 40 frames = transition */
    #define NUM_DEMO_FX 4
    #define FX_PERIOD 300
    #define FX_TRANS 40
    int fx_idx = (frame / FX_PERIOD) % NUM_DEMO_FX;
    int fx_local = frame % FX_PERIOD;
    int fx_next = (fx_idx + 1) % NUM_DEMO_FX;
    int in_transition = (fx_local >= FX_PERIOD - FX_TRANS);
    float trans_alpha = in_transition ? (float)(fx_local - (FX_PERIOD - FX_TRANS)) / (float)FX_TRANS : 0.0f;

    /* Helper: render one effect into the effect area.
     * We call this once for the current effect, and during transitions
     * we darken/brighten to create a crossfade. */
    int fx_pass;
    for (fx_pass = 0; fx_pass < (in_transition ? 2 : 1); fx_pass++) {
      int cur_fx = (fx_pass == 0) ? fx_idx : fx_next;
      float fade = 1.0f;
      if (in_transition) {
        fade = (fx_pass == 0) ? (1.0f - trans_alpha) : trans_alpha;
      }

    switch (cur_fx) {

    /* --- Effect 0: Vectorballs (3D rotating sphere of dots) — BIG --- */
    case 0: {
      #define VBALL_COUNT 80
      float ca = cosf(t * 0.8f), sa = sinf(t * 0.8f);
      float cb = cosf(t * 0.5f), sb = sinf(t * 0.5f);
      int bi;

      SDL_LockSurface(menu_surface);
      for (bi = 0; bi < VBALL_COUNT; bi++) {
        /* Fibonacci sphere distribution */
        float phi_fib = acosf(1.0f - 2.0f * (bi + 0.5f) / VBALL_COUNT);
        float theta = 3.14159f * (1.0f + sqrtf(5.0f)) * bi;
        float bx = sinf(phi_fib) * cosf(theta) * 4.5f;
        float by = sinf(phi_fib) * sinf(theta) * 4.5f;
        float bz = cosf(phi_fib) * 4.5f;
        float rx, rz, ry, rz2;
        float scale;
        int spx, spy, bsize, bright;
        float hue;
        int rr, gg, bb;

        /* Rotate Y then X */
        rx = bx * ca - bz * sa; rz = bx * sa + bz * ca;
        ry = by * cb - rz * sb; rz2 = by * sb + rz * cb;

        scale = 90.0f / (rz2 + 8.0f);
        spx = (int)(rx * scale) + ecx;
        spy = (int)(ry * scale) + ecy;
        if (spx < 8 || spx >= w - 8 || spy < ey_top || spy >= ey_bot) continue;

        /* Size by depth — 3x bigger */
        bsize = (rz2 > 0) ? 8 : 5;
        bright = (int)(200 + rz2 * 20);
        if (bright < 80) bright = 80;
        if (bright > 255) bright = 255;

        hue = fmodf(t * 0.3f + (float)bi * 0.02f, 1.0f);
        rr = (int)((sinf(hue * 6.28f) * 0.5f * bright + bright * 0.5f) * fade);
        gg = (int)((sinf(hue * 6.28f + 2.09f) * 0.5f * bright + bright * 0.5f) * fade);
        bb = (int)((sinf(hue * 6.28f + 4.19f) * 0.5f * bright + bright * 0.5f) * fade);
        if (rr < 0) rr = 0; else if (rr > 255) rr = 255;
        if (gg < 0) gg = 0; else if (gg > 255) gg = 255;
        if (bb < 0) bb = 0; else if (bb > 255) bb = 255;

        /* Draw a filled circle — shaded sphere-like ball */
        { int dx, dy;
          for (dy = -bsize; dy <= bsize; dy++)
            for (dx = -bsize; dx <= bsize; dx++) {
              float dist2 = (float)(dx*dx + dy*dy);
              float rad2 = (float)(bsize*bsize);
              if (dist2 <= rad2) {
                /* Shading: brighter toward top-left (light source) */
                float shade = 1.0f - 0.4f * (dist2 / rad2)
                             + 0.2f * (float)(-dx - dy) / (float)bsize;
                if (shade < 0.3f) shade = 0.3f;
                if (shade > 1.0f) shade = 1.0f;
                int sr = (int)(rr * shade);
                int sg = (int)(gg * shade);
                int sb2 = (int)(bb * shade);
                Uint32 scol = SDL_MapRGBA(menu_surface->format,
                  sr > 255 ? 255 : sr, sg > 255 ? 255 : sg, sb2 > 255 ? 255 : sb2,
                  SDL_ALPHA_OPAQUE);
                int ppx = spx + dx, ppy = spy + dy;
                if (ppx >= 0 && ppx < w && ppy >= ey_top && ppy < ey_bot)
                  drawpixel(ppx, ppy, scol);
              }
            }
        }
      }
      SDL_UnlockSurface(menu_surface);
      break;
    }

    /* --- Effect 1: Full-screen plasma --- */
    case 1: {
      int px, py;
      SDL_LockSurface(menu_surface);
      for (py = ey_top; py < ey_bot; py += 4) {
        for (px = 0; px < w; px += 4) {
          float fx2 = (float)px / (float)w;
          float fy = (float)(py - ey_top) / (float)eh;
          float v1 = sinf(fx2 * 10.0f + t * 1.2f);
          float v2 = sinf(fy * 8.0f + t * 0.9f);
          float v3 = sinf((fx2 + fy) * 6.0f + t * 1.5f);
          float v4 = sinf(sqrtf((fx2 - 0.5f) * (fx2 - 0.5f) + (fy - 0.5f) * (fy - 0.5f)) * 12.0f - t * 2.0f);
          float pval = (v1 + v2 + v3 + v4) * 0.25f * 0.5f + 0.5f;
          int rr = (int)(sinf(pval * 6.28f) * 127 * fade + 128 * fade);
          int gg = (int)(sinf(pval * 6.28f + 2.09f) * 127 * fade + 128 * fade);
          int bb = (int)(sinf(pval * 6.28f + 4.19f) * 127 * fade + 128 * fade);
          Uint32 pcol;
          SDL_Rect pr;
          if (rr < 0) rr = 0; else if (rr > 255) rr = 255;
          if (gg < 0) gg = 0; else if (gg > 255) gg = 255;
          if (bb < 0) bb = 0; else if (bb > 255) bb = 255;
          pcol = SDL_MapRGBA(menu_surface->format, rr, gg, bb, SDL_ALPHA_OPAQUE);
          pr.x = px; pr.y = py; pr.w = 4; pr.h = 4;
          SDL_FillRect(menu_surface, &pr, pcol);
        }
      }
      SDL_UnlockSurface(menu_surface);
      break;
    }

    /* --- Effect 2: Wireframe "CGTERM" morphing into 3D shapes --- */
    case 2: {
      /*
       * 24 vertices define the letters C-G-T-E-R-M as 2D wireframe.
       * These morph into cube, diamond, star shapes.
       * Each shape has 24 verts + edges connecting them.
       */
      #define WF_NVERTS 24
      #define WF_NEDGES 30

      static const float shape_text[WF_NVERTS][3] = {
        /* C (0-3): top-left, top-right, bot-left, bot-right-open */
        {-5.0f,-1.0f, 0}, {-4.0f,-1.0f, 0}, {-5.0f, 1.0f, 0}, {-4.0f, 1.0f, 0},
        /* G (4-7): top-left, top-right, bot-left, mid-right */
        {-3.4f,-1.0f, 0}, {-2.4f,-1.0f, 0}, {-3.4f, 1.0f, 0}, {-2.4f, 1.0f, 0},
        /* T (8-11): top-left, top-right, mid-top, stem-bot */
        {-1.8f,-1.0f, 0}, {-0.8f,-1.0f, 0}, {-1.3f,-1.0f, 0}, {-1.3f, 1.0f, 0},
        /* E (12-15): top-left, top-right, bot-left, bot-right */
        {-0.2f,-1.0f, 0}, { 0.8f,-1.0f, 0}, {-0.2f, 1.0f, 0}, { 0.8f, 1.0f, 0},
        /* R (16-19): top-left, top-right, bot-left, knee */
        { 1.4f,-1.0f, 0}, { 2.4f,-1.0f, 0}, { 1.4f, 1.0f, 0}, { 2.4f, 1.0f, 0},
        /* M (20-23): bot-left, top-left, peak, top-right */
        { 3.0f, 1.0f, 0}, { 3.0f,-1.0f, 0}, { 3.75f, 0.0f, 0}, { 4.5f,-1.0f, 0}
      };

      static const float shape_cube[WF_NVERTS][3] = {
        /* 8 cube verts repeated 3x to fill 24 — scaled 2x */
        {-2,-2,-2},{2,-2,-2},{2,2,-2},{-2,2,-2},
        {-2,-2, 2},{2,-2, 2},{2,2, 2},{-2,2, 2},
        {-1,-1,-3},{1,-1,-3},{1,1,-3},{-1,1,-3},
        {-1,-1, 3},{1,-1, 3},{1,1, 3},{-1,1, 3},
        {-0.6f,-2.6f,0},{0.6f,-2.6f,0},{-0.6f,2.6f,0},{0.6f,2.6f,0},
        {0,-2,0},{0,2,0},{-2,0,0},{2,0,0}
      };

      static const float shape_sphere[WF_NVERTS][3] = {
        /* Evenly distributed points on a sphere — scaled 2x */
        { 0.0f, 3.0f, 0.0f}, { 0.0f,-3.0f, 0.0f},
        { 3.0f, 0.0f, 0.0f}, {-3.0f, 0.0f, 0.0f},
        { 0.0f, 0.0f, 3.0f}, { 0.0f, 0.0f,-3.0f},
        { 2.1f, 2.1f, 0.0f}, {-2.1f, 2.1f, 0.0f},
        { 2.1f,-2.1f, 0.0f}, {-2.1f,-2.1f, 0.0f},
        { 0.0f, 2.1f, 2.1f}, { 0.0f, 2.1f,-2.1f},
        { 0.0f,-2.1f, 2.1f}, { 0.0f,-2.1f,-2.1f},
        { 2.1f, 0.0f, 2.1f}, {-2.1f, 0.0f, 2.1f},
        { 2.1f, 0.0f,-2.1f}, {-2.1f, 0.0f,-2.1f},
        { 1.7f, 1.7f, 1.7f},{-1.7f, 1.7f, 1.7f},
        { 1.7f,-1.7f, 1.7f},{-1.7f,-1.7f, 1.7f},
        { 1.7f, 1.7f,-1.7f},{-1.7f,-1.7f,-1.7f}
      };

      static const float shape_star[WF_NVERTS][3] = {
        /* 6-pointed star — scaled 2x */
        { 0, 4.0f, 0}, { 0,-4.0f, 0}, { 4.0f, 0, 0}, {-4.0f, 0, 0},
        { 0, 0, 4.0f}, { 0, 0,-4.0f},
        { 2, 2, 0}, {-2, 2, 0}, { 2,-2, 0}, {-2,-2, 0},
        { 0, 2, 2}, { 0, 2,-2}, { 0,-2, 2}, { 0,-2,-2},
        { 2, 0, 2}, {-2, 0, 2}, { 2, 0,-2}, {-2, 0,-2},
        { 1.0f, 3.0f, 1.0f}, {-1.0f,-3.0f,-1.0f},
        { 3.0f, 1.0f,-1.0f}, {-3.0f,-1.0f, 1.0f},
        { 1.0f,-1.0f, 3.0f}, {-1.0f, 1.0f,-3.0f}
      };

      /* Edges — connect adjacent vertices */
      static const int wf_edges[WF_NEDGES][2] = {
        /* C */ {0,1},{0,2},{2,3},
        /* G */ {4,5},{4,6},{6,7},{5,7},
        /* T */ {8,9},{10,11},
        /* E */ {12,13},{12,14},{14,15},
        /* R */ {16,17},{16,18},{17,16+3},{18,19},
        /* M */ {20,21},{21,22},{22,23},{23,20+3+1},
        /* cross-links for 3D shapes */
        {0,4},{4,8},{8,12},{12,16},{16,20},
        {1,5},{3,7},{11,15},{19,23},{2,6}
      };

      /* 4 shapes to morph between: text -> cube -> sphere -> star -> text ... */
      #define WF_NSHAPES 4
      static const float (*wf_shapes[WF_NSHAPES])[3] = {
        shape_text, shape_cube, shape_sphere, shape_star
      };

      float morph_time = fmodf(t * 0.2f, (float)WF_NSHAPES);
      int shape_from = (int)morph_time % WF_NSHAPES;
      int shape_to = (shape_from + 1) % WF_NSHAPES;
      float mt = morph_time - (int)morph_time;
      /* Smooth easing */
      mt = mt * mt * (3.0f - 2.0f * mt);

      float wf_ca = cosf(t * 0.6f), wf_sa = sinf(t * 0.6f);
      float wf_cb = cosf(t * 0.4f), wf_sb = sinf(t * 0.4f);
      int scr_x[WF_NVERTS], scr_y[WF_NVERTS];

      for (i = 0; i < WF_NVERTS; i++) {
        float vx = wf_shapes[shape_from][i][0] + (wf_shapes[shape_to][i][0] - wf_shapes[shape_from][i][0]) * mt;
        float vy = wf_shapes[shape_from][i][1] + (wf_shapes[shape_to][i][1] - wf_shapes[shape_from][i][1]) * mt;
        float vz = wf_shapes[shape_from][i][2] + (wf_shapes[shape_to][i][2] - wf_shapes[shape_from][i][2]) * mt;
        float rx, rz, ry, rz2, scale;
        /* Rotate Y */
        rx = vx * wf_ca - vz * wf_sa; rz = vx * wf_sa + vz * wf_ca;
        /* Rotate X */
        ry = vy * wf_cb - rz * wf_sb; rz2 = vy * wf_sb + rz * wf_cb;
        scale = 200.0f / (rz2 + 6.0f);
        scr_x[i] = (int)(rx * scale) + ecx;
        scr_y[i] = (int)(ry * scale) + ecy;
      }

      /* Draw edges */
      for (i = 0; i < WF_NEDGES; i++) {
        int v0 = wf_edges[i][0], v1 = wf_edges[i][1];
        float hue = fmodf(t * 0.4f + (float)i * 0.05f, 1.0f);
        int rr, gg, bb;
        Uint32 ecol;
        float h6 = hue * 6.0f;
        float ff = h6 - (int)h6;
        switch ((int)h6 % 6) {
          case 0: rr=255; gg=(int)(255*ff);  bb=0;   break;
          case 1: rr=(int)(255*(1-ff)); gg=255; bb=0;   break;
          case 2: rr=0;   gg=255; bb=(int)(255*ff);  break;
          case 3: rr=0;   gg=(int)(255*(1-ff)); bb=255; break;
          case 4: rr=(int)(255*ff);  gg=0;   bb=255; break;
          default:rr=255; gg=0;   bb=(int)(255*(1-ff));  break;
        }
        rr = (int)(rr * fade); gg = (int)(gg * fade); bb = (int)(bb * fade);
        ecol = SDL_MapRGBA(menu_surface->format, rr, gg, bb, SDL_ALPHA_OPAQUE);
        if (scr_x[v0] >= 0 && scr_x[v0] < w && scr_y[v0] >= ey_top && scr_y[v0] < ey_bot &&
            scr_x[v1] >= 0 && scr_x[v1] < w && scr_y[v1] >= ey_top && scr_y[v1] < ey_bot)
          menu_draw_line(scr_x[v0], scr_y[v0], scr_x[v1], scr_y[v1], ecol);
      }

      /* Draw dots at vertices */
      SDL_LockSurface(menu_surface);
      for (i = 0; i < WF_NVERTS; i++) {
        int dx, dy;
        Uint32 dcol = SDL_MapRGBA(menu_surface->format,
          (int)(255 * fade), (int)(255 * fade), (int)(255 * fade), SDL_ALPHA_OPAQUE);
        for (dy = -2; dy <= 2; dy++)
          for (dx = -2; dx <= 2; dx++)
            if (dx*dx + dy*dy <= 4) {
              int ppx = scr_x[i] + dx, ppy = scr_y[i] + dy;
              if (ppx >= 0 && ppx < w && ppy >= ey_top && ppy < ey_bot)
                drawpixel(ppx, ppy, dcol);
            }
      }
      SDL_UnlockSurface(menu_surface);
      break;
    }

    /* --- Effect 3: Rotozoom with spinning "CGTERM" text --- */
    case 3: {
      int px, py;
      float rz_ca = cosf(t * 0.7f), rz_sa = sinf(t * 0.7f);
      float zoom = 1.5f + sinf(t * 0.4f) * 0.8f;

      SDL_LockSurface(menu_surface);
      for (py = ey_top; py < ey_bot; py += 2) {
        for (px = 0; px < w; px += 2) {
          float u = (float)(px - ecx) / zoom;
          float v = (float)(py - ecy) / zoom;
          float ru = u * rz_ca - v * rz_sa;
          float rv = u * rz_sa + v * rz_ca;
          int tu = ((int)(ru * 0.1f)) & 1;
          int tv = ((int)(rv * 0.1f)) & 1;
          int pat = tu ^ tv;
          int rr, gg, bb;
          Uint32 rcol;
          SDL_Rect rr2;
          if (pat) {
            float hue = fmodf(t * 0.2f + ru * 0.005f, 1.0f);
            if (hue < 0) hue += 1.0f;
            rr = (int)(sinf(hue * 6.28f) * 100 + 155);
            gg = (int)(sinf(hue * 6.28f + 2.09f) * 100 + 155);
            bb = (int)(sinf(hue * 6.28f + 4.19f) * 100 + 155);
          } else {
            rr = 15; gg = 10; bb = 30;
          }
          rr = (int)(rr * fade); gg = (int)(gg * fade); bb = (int)(bb * fade);
          if (rr < 0) rr = 0; else if (rr > 255) rr = 255;
          if (gg < 0) gg = 0; else if (gg > 255) gg = 255;
          if (bb < 0) bb = 0; else if (bb > 255) bb = 255;
          rcol = SDL_MapRGBA(menu_surface->format, rr, gg, bb, SDL_ALPHA_OPAQUE);
          rr2.x = px; rr2.y = py; rr2.w = 2; rr2.h = 2;
          SDL_FillRect(menu_surface, &rr2, rcol);
        }
      }
      SDL_UnlockSurface(menu_surface);

      /* Zooming "CGTERM" — PXFX Disco, truly smooth zoom with wobble & outline */
      {
        const char *rz_text = "CGTERM";
        int rz_len = 6;
        /* Smooth zoom: continuous float scale 1.0..4.0 */
        float zoom_z = sinf(t * 0.5f);
        float fscale = 2.5f + zoom_z * 1.5f;  /* 1.0 to 4.0 */
        /* Vertical bob */
        float bob_y = sinf(t * 1.1f) * 12.0f;
        float char_fw = 24.0f * fscale;
        float total_fw = rz_len * char_fw;
        float tx_base = (float)ecx - total_fw * 0.5f;
        float ty_base = (float)ecy - 16.0f * fscale + bob_y;
        float bright = 0.3f + (zoom_z + 1.0f) * 0.35f;
        int ci;
        int outline = (int)(fscale + 0.5f);

        if (bright > 1.0f) bright = 1.0f;
        if (outline < 1) outline = 1;

        font_set_font(menu_font[3]);
        for (ci = 0; ci < rz_len; ci++) {
          /* Per-character wobble: each letter has its own sine offset */
          float wobble_x = sinf(t * 2.5f + ci * 1.2f) * 3.0f * fscale * 0.3f;
          float wobble_y = cosf(t * 2.0f + ci * 0.9f) * 4.0f * fscale * 0.3f;
          int cx2 = (int)(tx_base + ci * char_fw + wobble_x);
          int cy2 = (int)(ty_base + wobble_y);
          int ch_code = (unsigned char)rz_text[ci];
          int cr, cg2, cb2;

          /* Black outline: render at offsets */
          { int ox, oy;
            for (oy = -outline; oy <= outline; oy += outline) {
              for (ox = -outline; ox <= outline; ox += outline) {
                if (ox == 0 && oy == 0) continue;
                font_draw_char_color_fscale(ch_code, cx2 + ox, cy2 + oy,
                  0, 0, 0, fscale);
              }
            }
          }

          /* Foreground: white-cyan glow */
          cr = (int)(180 * bright * fade);
          cg2 = (int)(255 * bright * fade);
          cb2 = (int)(255 * bright * fade);
          if (cr > 255) cr = 255;
          if (cg2 > 255) cg2 = 255;
          if (cb2 > 255) cb2 = 255;
          font_draw_char_color_fscale(ch_code, cx2, cy2, cr, cg2, cb2, fscale);
        }
      }
      break;
    }

    } /* end switch */
    } /* end fx_pass loop */
  }

  /* Top black bar — covers effects that bleed into title area */
  r.x = 0; r.y = 0; r.w = w; r.h = 54;
  SDL_FillRect(menu_surface, &r, black);

  /* Top separator line */
  menu_draw_line(0, 54, w - 1, 54,
    SDL_MapRGBA(menu_surface->format, 0x00, 0xcc, 0xff, 0xff));

  /* "GENESIS PROJECT" — big plasma text using splash font */
  {
    const char *gp = "GENESIS PROJECT";
    int gplen = (int)strlen(gp);
    int gpx = w / 2 - gplen * 12;  /* 24px per char at 1x */
    char ch[2] = {0, 0};

    font_set_font(menu_font[2]);
    for (i = 0; i < gplen; i++) {
      int rr, gg, bb;
      int cy = 4 + (int)(sinf(t * 2.5f + i * 0.4f) * 4.0f);

      float px = (float)i * 0.8f + t * 2.0f;
      float py = t * 1.5f;
      float v1 = sinf(px * 0.5f);
      float v2 = sinf(py * 0.7f + px * 0.3f);
      float v3 = sinf((px + py) * 0.4f);
      float plasma = (v1 + v2 + v3) / 3.0f * 0.5f + 0.5f;

      rr = (int)(sinf(plasma * 6.28f) * 127 + 128);
      gg = (int)(sinf(plasma * 6.28f + 2.09f) * 127 + 128);
      bb = (int)(sinf(plasma * 6.28f + 4.19f) * 127 + 128);

      if (rr < 0) rr = 0; else if (rr > 255) rr = 255;
      if (gg < 0) gg = 0; else if (gg > 255) gg = 255;
      if (bb < 0) bb = 0; else if (bb > 255) bb = 255;

      ch[0] = gp[i];
      font_draw_string_color(gpx + i * 24, cy, ch, rr, gg, bb);
    }
  }

  /* "CGTerm 3.0 - SCENE EDiTiON" — centered below in light blue */
  {
    const char *title = "CGTERM 3.0 - ULTiMATE C64 BBS WAREZ SCENE EDiTiON";
    int tlen = (int)strlen(title);
    int tx = w / 2 - tlen * 5;
    int ty = 38;
    font_set_font(menu_font[0]);
    font_draw_string_color(tx, ty, title, 0x60, 0x80, 0xff);
  }

  /* Sine scroller — smooth sub-pixel scrolling */
  {
    static const char *scroll = "  "
      "GREETZ FLY OUT TO ALL ELiTE BBS SYSOPS, PETSCII ARTiSTS AND RETRO HACKERS WORLDWIDE! "
      "--- TRIAD - FAiRLiGHT - CENSOR - ONSLAUGHT - SHARKS - F4CG - ROLE - CAMELOT - EXCESS "
      "- BOOZE DESiGN - CREST - HOKUTO FORCE - LAXITY - NOSTALGIA - REMEMBER --- "
      "CALL SLiME CiTY BBS! THE OLDEST AND GOOZiEST BBS ON THE PLANET! "
      "CALL FROZEN FLOPPY BBS! YOUR FRiENDLY NEiGHBOURHOOD WAREZ BOARD! "
      "--- SUPPORT YOUR LOCAL BBS - KEEP THE SCENE ALiVE - SPREAD THE WAREZ ---    ";
    static int slen = 0;
    int nchars;
    float foffset;
    int ioffset;
    if (!slen) slen = (int)strlen(scroll);
    /* Smooth scroll: 2 pixels per frame */
    foffset = (float)(frame * 2);
    ioffset = (int)foffset % (slen * 10);
    nchars = w / 10 + 2;
    font_set_font(menu_font[1]);
    for (i = 0; i < nchars; i++) {
      int ci = (ioffset / 10 + i) % slen;
      int spx = i * 10 - (ioffset % 10);
      float wave = sinf(t * 3.0f + (float)spx * 0.02f);
      int spy = h - 92 + (int)(wave * 10.0f);
      char ch[2];
      ch[0] = scroll[ci];
      ch[1] = 0;
      if (spx >= 0 && spx < w && spy >= 40 && spy < h - 64)
        font_draw_string(spx, spy, ch);
    }
  }

  /* Bottom black bar — 62px tall for 4 lines */
  r.x = 0; r.y = h - 62; r.w = w; r.h = 62;
  SDL_FillRect(menu_surface, &r, black);

  /* Yellow separator line */
  menu_draw_line(0, h - 62, w - 1, h - 62,
    SDL_MapRGBA(menu_surface->format, 0x00, 0xcc, 0xff, 0xff));

  /* Credits — colorful */
  font_set_font(menu_font[0]);
  {
    int cx2 = w / 2;
    /* All three credit lines left-aligned to same position */
    int clx = cx2 - 130;
    /* "Modification by" in light blue, "m00p" in neon green */
    font_draw_string_color(clx, h - 60, "Modification by ", 0x60, 0x80, 0xff);
    font_draw_string_color(clx + 170, h - 60, "m00p", 0x00, 0xff, 0x66);
    /* "Music by" in light blue, "Mr.Death" in hot pink */
    font_draw_string_color(clx, h - 48, "Music by ", 0x60, 0x80, 0xff);
    font_draw_string_color(clx + 170, h - 48, "Mr.Death", 0xff, 0x40, 0x80);
    /* "ANSI logo by" in light blue, "nail / fire" in orange */
    font_draw_string_color(clx, h - 36, "ANSI logo by ", 0x60, 0x80, 0xff);
    font_draw_string_color(clx + 170, h - 36, "nail / fire", 0xff, 0x90, 0x30);
    /* "Original code by" in light blue, "MagerValp" in cyan */
    font_draw_string_color(clx, h - 24, "Original code by ", 0x60, 0x80, 0xff);
    font_draw_string_color(clx + 170, h - 24, "MagerValp", 0x00, 0xee, 0xff);
  }

  /* ESC/X hint — keys in hot pink, actions in light blue */
  font_set_font(menu_font[0]);
  font_draw_string_color(8, h - 16, "ESC ", 0xff, 0x40, 0x80);
  font_draw_string_color(48, h - 16, "continue", 0x60, 0x80, 0xff);
  font_draw_string_color(w - 150, h - 16, "X ", 0xff, 0x40, 0x80);
  font_draw_string_color(w - 130, h - 16, "skip forever", 0x60, 0x80, 0xff);

  menu_dirty = SDL_TRUE;
}


/* Blocking disk format selector. Returns 0=D64, 1=D71, 2=D81, -1=cancelled */
int menu_select_disk_format(void) {
  SDL_Event ev;
  int selection = 0;
  const char *formats[] = {"D64 (170K - 35 tracks)", "D71 (340K - 70 tracks)", "D81 (800K - 80 tracks)"};

  for (;;) {
    int i;
    int cx = menu_width / 2;
    int cy = menu_height / 2;
    menu_cls();
    menu_draw_borderbox(cx - 200, cy - 65, cx + 200, cy + 65);

    font_set_font(menu_font[1]);
    font_draw_string_color(cx - 100, cy - 52, "Select disk format:", 0xff, 0x40, 0x80);

    for (i = 0; i < 3; i++) {
      if (i == selection) {
        SDL_Rect r;
        Uint32 sel = SDL_MapRGBA(menu_surface->format, 0x30, 0x50, 0xa0, 0xc0);
        r.x = cx - 185; r.y = cy - 26 + i * 22; r.w = 370; r.h = 20;
        SDL_FillRect(menu_surface, &r, sel);
      }
      font_set_font(i == selection ? menu_font[1] : menu_font[0]);
      if (i == selection)
        font_draw_string_color(cx - 180, cy - 24 + i * 22, formats[i], 0xff, 0xff, 0xff);
      else
        font_draw_string_color(cx - 180, cy - 24 + i * 22, formats[i], 0x60, 0x80, 0xff);
    }

    font_set_font(menu_font[0]);
    {
      int hx = cx - 180;
      int hy = cy + 48;
      font_draw_string_color(hx, hy, "Up/Down ", 0x00, 0xee, 0xff);
      font_draw_string_color(hx + 80, hy, "select  ", 0x00, 0xff, 0x66);
      font_draw_string_color(hx + 160, hy, "Enter ", 0x00, 0xee, 0xff);
      font_draw_string_color(hx + 210, hy, "OK  ", 0x00, 0xff, 0x66);
      font_draw_string_color(hx + 250, hy, "Esc ", 0x00, 0xee, 0xff);
      font_draw_string_color(hx + 290, hy, "cancel", 0x00, 0xff, 0x66);
    }

    menu_dirty = SDL_TRUE;
    menu_show();
    gfx_vbl();

    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN) {
        switch (ev.key.keysym.sym) {
        case SDLK_UP: if (selection > 0) selection--; break;
        case SDLK_DOWN: if (selection < 2) selection++; break;
        case SDLK_SPACE:
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
          return selection;
        case SDLK_ESCAPE:
          return -1;
        default: break;
        }
      }
    }
    SDL_Delay(20);
  }
}


const char *menu_get_splash_font_name(int idx) {
  if (idx < 0 || idx >= NUM_SPLASH_FONTS || splash_font_names[idx] == NULL)
    idx = SPLASH_FONT_DEFAULT;
  return splash_font_names[idx];
}


/* Blocking splash font selector. Returns font index or -1 if cancelled. */
/* Generic scrolling font selector.
 * Returns selected index or -1 if cancelled. */
static int font_selector(const char *title,
                          const char **font_files, const char **font_names,
                          int num_fonts, int current,
                          int cell_w, int cell_h, int grid_w, int grid_h) {
  SDL_Event ev;
  int selection = current;
  char fname[1024];
  int max_visible = (menu_height - 80) / 20;  /* how many fit on screen */
  int scroll_top = 0;

  if (selection < 0 || selection >= num_fonts) selection = 0;

  for (;;) {
    int i;
    int lx = 20, rx = menu_width - 20;
    int ty = 30;
    Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);

    /* Keep selection visible */
    if (selection < scroll_top) scroll_top = selection;
    if (selection >= scroll_top + max_visible) scroll_top = selection - max_visible + 1;

    SDL_FillRect(menu_surface, NULL, solidbg);
    menu_draw_borderbox(10, 10, menu_width - 11, menu_height - 11);

    /* Title */
    font_set_font(menu_font[0]);
    font_draw_string_color(lx, 16, title, 0xff, 0x40, 0x80);

    /* Scroll indicator */
    if (scroll_top > 0) {
      font_draw_string_color(rx - 20, ty - 2, "^", 0x00, 0xee, 0xff);
    }

    /* Draw visible fonts */
    for (i = scroll_top; i < num_fonts && i < scroll_top + max_visible; i++) {
      int iy = ty + (i - scroll_top) * 20;

      if (i == selection) {
        SDL_Rect r;
        Uint32 sel = SDL_MapRGBA(menu_surface->format, 0x30, 0x50, 0xa0, 0xc0);
        r.x = lx; r.y = iy; r.w = menu_width - 40; r.h = 18;
        SDL_FillRect(menu_surface, &r, sel);
      }

      /* Font name */
      font_set_font(menu_font[0]);
      if (i == selection)
        font_draw_string_color(lx + 5, iy + 3, font_names[i], 0xff, 0xff, 0xff);
      else
        font_draw_string_color(lx + 5, iy + 3, font_names[i], 0x60, 0x80, 0xff);

      /* Preview using that font */
      {
        Font *preview;
        path_build_asset(fname, sizeof(fname), font_files[i]);
        preview = font_load_font(fname, cell_w, cell_h, grid_w, grid_h);
        if (preview) {
          Font *saved = font_set_font(preview);
          if (i == selection)
            font_draw_string_color(lx + 160, iy + 3, "AaBbCc 123", 0x00, 0xee, 0xff);
          else
            font_draw_string_color(lx + 160, iy + 3, "AaBbCc 123", 0x40, 0x60, 0x90);
          font_set_font(saved);
          font_free(preview);
        }
      }
    }

    /* Scroll down indicator */
    if (scroll_top + max_visible < num_fonts) {
      font_set_font(menu_font[0]);
      font_draw_string_color(rx - 20, ty + max_visible * 20 - 2, "v", 0x00, 0xee, 0xff);
    }

    /* Hints at bottom */
    font_set_font(menu_font[0]);
    {
      int hx = lx;
      int hy = menu_height - 26;
      font_draw_string_color(hx, hy, "Up/Down ", 0x00, 0xee, 0xff);
      font_draw_string_color(hx + 80, hy, "select  ", 0x00, 0xff, 0x66);
      font_draw_string_color(hx + 160, hy, "Enter ", 0x00, 0xee, 0xff);
      font_draw_string_color(hx + 210, hy, "OK  ", 0x00, 0xff, 0x66);
      font_draw_string_color(hx + 250, hy, "Esc ", 0x00, 0xee, 0xff);
      font_draw_string_color(hx + 290, hy, "cancel", 0x00, 0xff, 0x66);
    }

    menu_dirty = SDL_TRUE;
    menu_show();
    gfx_vbl();

    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN) {
        switch (ev.key.keysym.sym) {
        case SDLK_UP: if (selection > 0) selection--; break;
        case SDLK_DOWN: if (selection < num_fonts - 1) selection++; break;
        case SDLK_SPACE:
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
          return selection;
        case SDLK_ESCAPE:
          return -1;
        default: break;
        }
      }
    }
    SDL_Delay(20);
  }
}


static void apply_intro_font(int sel);
static void apply_body_font(int sel);
int menu_select_splash_font(void) {
  /* the selector gets only the slots that still hold a font */
  const char *files[NUM_SPLASH_FONTS], *names[NUM_SPLASH_FONTS];
  int slot[NUM_SPLASH_FONTS];
  int n = 0, cur = 0, i2, sel;
  for (i2 = 0; i2 < NUM_SPLASH_FONTS; i2++) {
    if (splash_font_files[i2] == NULL) continue;
    if (i2 == cfg_splashfont) cur = n;
    files[n] = splash_font_files[i2];
    names[n] = splash_font_names[i2];
    slot[n++] = i2;
  }
  sel = font_selector("Select header font:", files, names, n, cur, 24, 32, 16, 16);
  if (sel >= 0) sel = slot[sel];
  apply_intro_font(sel);
  return sel;
}
static void apply_intro_font(int sel) {
  if (sel >= 0) {
    Font *newf;
    char fname[1024];
    path_build_asset(fname, sizeof(fname), splash_font_files[sel]);
    newf = font_load_font(fname, 24, 32, 16, 16);
    if (newf) {
      Font *old = menu_font[2];
      int i;
      /* Repoint every slot that aliased the old header font to the new one
       * first, then free the old font exactly once. This order avoids both
       * the alias leak (old left referenced nowhere yet never freed) and
       * reading an already-freed pointer in the compare. */
      for (i = 0; i < (int)(sizeof(menu_font) / sizeof(menu_font[0])); i++) {
        if (old != NULL && menu_font[i] == old) menu_font[i] = newf;
      }
      menu_font[2] = newf;
      if (old != NULL && old != newf) font_free(old);
      cfg_splashfont = sel;
    }
  }
}


int menu_select_menu_font(void) {
  int sel = font_selector("Select menu font:",
    menu_font_files, menu_font_names, NUM_MENU_FONTS,
    cfg_menufont, 10, 12, 16, 16);
  apply_body_font(sel);
  return sel;
}
static void apply_body_font(int sel) {
  if (sel >= 0) {
    Font *newf;
    char fname[1024];
    path_build_asset(fname, sizeof(fname), menu_font_files[sel]);
    newf = font_load_font(fname, 10, 12, 16, 16);
    if (newf) {
      Font *old = menu_font[0];
      int i;
      /* Redirect every alias of the old body font (slots [1],[4],[5] may
       * point at it) to the new one, then free it exactly once. */
      for (i = 0; i < (int)(sizeof(menu_font) / sizeof(menu_font[0])); i++) {
        if (old != NULL && menu_font[i] == old) menu_font[i] = newf;
      }
      menu_font[0] = newf;
      menu_font[1] = newf;
      if (old != NULL && old != newf) font_free(old);
      cfg_menufont = sel;
    }
  }
}

const char *menu_body_name(void) {
  return menu_font_names[cfg_menufont>=0 && cfg_menufont<NUM_MENU_FONTS ? cfg_menufont : 0];
}
void menu_step_font(int intro,int delta) {
  if (!intro) {
    apply_body_font((cfg_menufont+NUM_MENU_FONTS+delta)%NUM_MENU_FONTS);
    return;
  }
  int i=cfg_splashfont;
  do { i=(i+NUM_SPLASH_FONTS+delta)%NUM_SPLASH_FONTS; } while (!splash_font_files[i]);
  apply_intro_font(i);
}

void menu_draw_message(const char *message) {
  if (menu_painter) {
    menu_page(PAGE_MESSAGE, message, NULL, 0, 0);
    return;
  }
  int cx = menu_width / 2;
  int cy = menu_height / 2;
  Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);
  SDL_FillRect(menu_surface, NULL, solidbg);
  menu_draw_borderbox(15, cy - 15, menu_width - 16, cy + 15);
  font_set_font(menu_font[0]);
  font_draw_string(cx - (int)strlen(message) * 5, cy - 6, message);
}


/* Only an explicit Y permits the operation. */
int menu_confirm(const char *message) {
  SDL_Event ev;
  int yes = 0;
  menu_draw_message(message);
  menu_show();
  gfx_vbl();
  while (SDL_WaitEvent(&ev)) {
    if (ev.type == SDL_QUIT) exit(0);
    if (ev.type != SDL_KEYDOWN) continue;
    if (ev.key.keysym.sym == SDLK_y) { yes = 1; break; }
    if (ev.key.keysym.sym == SDLK_n || ev.key.keysym.sym == SDLK_ESCAPE ||
        ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_KP_ENTER) break;
  }
  menu_hide();
  return yes;
}

/* Show a message that auto-dismisses after timeout_ms, or on keypress */
/* Keyboard layout selector and test mode */
/* Blocking bookmark editor — shows all 3 fields, Tab to switch, Enter to save.
 * Returns 1 if saved, 0 if cancelled. */
/* Ctrl+V or Cmd+V in one of the menu's own text editors. */
static int menu_is_paste_key(const SDL_Event *ev) {
  return (ev->key.keysym.mod & (KMOD_CTRL | KMOD_META)) && ev->key.keysym.sym == SDLK_v;
}

int menu_edit_bookmark(char *name, int namesz, char *host, int hostsz, char *port, int portsz, int *mode) {
  SDL_Event ev;
  int field = 0;  /* 0=name, 1=host, 2=port, 3=mode */
  int cursor[3];
  char *bufs[3];
  int maxlen[3];
  const char *labels[] = {"BBS Name:", "Hostname:", "Port:"};
  int done = 0, saved = 0;
  int bm_mode = mode ? *mode : 0;

  bufs[0] = name; bufs[1] = host; bufs[2] = port;
  maxlen[0] = namesz - 1; maxlen[1] = hostsz - 1; maxlen[2] = portsz - 1;
  cursor[0] = (int)strlen(name);
  cursor[1] = (int)strlen(host);
  cursor[2] = (int)strlen(port);

  while (!done) {
    int i;
    int cx = menu_width / 2;
    int cy = menu_height / 2;
    int bx = cx - 200, by = cy - 60;
    Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);

    SDL_FillRect(menu_surface, NULL, solidbg);
    menu_draw_borderbox(bx, by, cx + 200, cy + 70);

    font_set_font(menu_font[0]);
    font_draw_string_color(bx + 10, by + 8, "[ ", 0x00, 0xee, 0xff);
    font_draw_string_color(bx + 30, by + 8, "EDiT BOOKMARK", 0xff, 0x40, 0x80);
    font_draw_string_color(bx + 170, by + 8, " ]", 0x00, 0xee, 0xff);

    for (i = 0; i < 3; i++) {
      int fy = by + 30 + i * 24;
      SDL_Rect r;

      /* Label */
      font_draw_string_color(bx + 10, fy, labels[i], 0x00, 0xee, 0xff);

      /* Input field background */
      r.x = bx + 110; r.y = fy - 2; r.w = 280; r.h = 16;
      SDL_FillRect(menu_surface, &r,
        (i == field) ? SDL_MapRGBA(menu_surface->format, 0x20, 0x30, 0x60, SDL_ALPHA_OPAQUE)
                     : SDL_MapRGBA(menu_surface->format, 0x10, 0x15, 0x30, SDL_ALPHA_OPAQUE));

      /* Value */
      if (i == field) {
        font_draw_string_color(bx + 112, fy, bufs[i], 0xff, 0xff, 0xff);
        /* Cursor */
        {
          SDL_Rect cr;
          cr.x = bx + 112 + cursor[i] * 10; cr.y = fy; cr.w = 8; cr.h = 12;
          SDL_FillRect(menu_surface, &cr,
            SDL_MapRGBA(menu_surface->format, 0xc0, 0x80, 0xff, 0x80));
        }
      } else {
        font_draw_string_color(bx + 112, fy, bufs[i], 0x60, 0x80, 0xff);
      }
    }

    /* Mode field (field 3) */
    {
      int fy = by + 30 + 3 * 24;
      SDL_Rect r;
      font_draw_string_color(bx + 10, fy, "Mode:", 0x00, 0xee, 0xff);
      r.x = bx + 110; r.y = fy - 2; r.w = 280; r.h = 16;
      SDL_FillRect(menu_surface, &r,
        (field == 3) ? SDL_MapRGBA(menu_surface->format, 0x20, 0x30, 0x60, SDL_ALPHA_OPAQUE)
                     : SDL_MapRGBA(menu_surface->format, 0x10, 0x15, 0x30, SDL_ALPHA_OPAQUE));
      if (field == 3) {
        font_draw_string_color(bx + 112, fy, bm_mode ? "ANSI" : "PETSCII", 0xff, 0xff, 0xff);
      } else {
        font_draw_string_color(bx + 112, fy, bm_mode ? "ANSI" : "PETSCII", 0x60, 0x80, 0xff);
      }
    }

    /* Hints */
    font_draw_string_color(bx + 10, cy + 58, "Tab ", 0x00, 0xee, 0xff);
    font_draw_string_color(bx + 50, cy + 58, "next  ", 0x00, 0xff, 0x66);
    font_draw_string_color(bx + 110, cy + 58, "Enter ", 0x00, 0xee, 0xff);
    font_draw_string_color(bx + 170, cy + 58, "save  ", 0x00, 0xff, 0x66);
    font_draw_string_color(bx + 230, cy + 58, "Esc ", 0x00, 0xee, 0xff);
    font_draw_string_color(bx + 270, cy + 58, "cancel", 0x00, 0xff, 0x66);

    menu_dirty = SDL_TRUE;
    menu_show();
    gfx_vbl();

    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN) {
        int len = (field < 3) ? (int)strlen(bufs[field]) : 0;
        switch (ev.key.keysym.sym) {
        case SDLK_ESCAPE:
          done = 1; saved = 0;
          break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
          done = 1; saved = 1;
          break;
        case SDLK_TAB:
          field = (field + 1) % 4;
          break;
        case SDLK_SPACE:
          if (field == 3) {
            bm_mode ^= 1;
            break;
          }
          /* For text fields, fall through to default to type space */
          goto bm_default_key;
        case SDLK_BACKSPACE:
          if (field < 3 && cursor[field] > 0) {
            memmove(bufs[field] + cursor[field] - 1,
                    bufs[field] + cursor[field],
                    len - cursor[field] + 1);
            cursor[field]--;
          }
          break;
        case SDLK_DELETE:
          if (field < 3 && cursor[field] < len) {
            memmove(bufs[field] + cursor[field],
                    bufs[field] + cursor[field] + 1,
                    len - cursor[field]);
          }
          break;
        case SDLK_LEFT:
          if (field < 3 && cursor[field] > 0) cursor[field]--;
          if (field == 3) bm_mode ^= 1;
          break;
        case SDLK_RIGHT:
          if (field < 3 && cursor[field] < len) cursor[field]++;
          if (field == 3) bm_mode ^= 1;
          break;
        case SDLK_HOME:
          if (field < 3) cursor[field] = 0;
          break;
        case SDLK_END:
          if (field < 3) cursor[field] = len;
          break;
        default:
          if (field == 3) {
            break;
          }
        bm_default_key:
          {
            int uc = ev.key.keysym.unicode;
            if (menu_is_paste_key(&ev)) {
              /* Ctrl+V / Cmd+V: the first line of the clipboard */
              char clip[256];
              int ci, cn = clipboard_get_line(clip, sizeof(clip));
              for (ci = 0; ci < cn; ci++) {
                int l = (int)strlen(bufs[field]);
                if (l >= maxlen[field]) break;
                memmove(bufs[field] + cursor[field] + 1, bufs[field] + cursor[field],
                        l - cursor[field] + 1);
                bufs[field][cursor[field]] = clip[ci];
                cursor[field]++;
              }
              break;
            }
            if (ev.key.keysym.mod & (KMOD_CTRL | KMOD_META)) {
              break;   /* a shortcut, not a character */
            }
            /* Fallback: if unicode is missing or out of range, try sym */
            if ((uc < 32 || uc >= 127) && ev.key.keysym.sym >= 32 && ev.key.keysym.sym < 127)
              uc = ev.key.keysym.sym;
            if (uc >= 32 && uc < 127 && len < maxlen[field]) {
              memmove(bufs[field] + cursor[field] + 1,
                      bufs[field] + cursor[field],
                      len - cursor[field] + 1);
              bufs[field][cursor[field]] = (char)uc;
              cursor[field]++;
            }
          }
          break;
        }
      }
    }
    SDL_Delay(20);
  }
  if (saved && mode) {
    *mode = bm_mode;
  }
  return saved;
}


/* Blocking speed selector for SEQ posting. Returns 0-4 or -1 if cancelled. */
int menu_select_post_speed(void) {
  SDL_Event ev;
  int selection = 0;
  const char *speeds[] = {"300 bps (safest)", "1200 bps", "2400 bps", "4800 bps", "9600 bps (fast)"};

  for (;;) {
    int i;
    int cx = menu_width / 2;
    int cy = menu_height / 2;
    menu_cls();
    menu_draw_borderbox(cx - 170, cy - 70, cx + 170, cy + 80);

    font_set_font(menu_font[0]);
    font_draw_string_color(cx - 100, cy - 52, "Select posting speed:", 0xff, 0x40, 0x80);

    for (i = 0; i < 5; i++) {
      int iy = cy - 26 + i * 20;
      if (i == selection) {
        SDL_Rect r;
        Uint32 sel = SDL_MapRGBA(menu_surface->format, 0x30, 0x50, 0xa0, 0xc0);
        r.x = cx - 155; r.y = iy; r.w = 310; r.h = 18;
        SDL_FillRect(menu_surface, &r, sel);
        font_draw_string_color(cx - 150, iy + 2, speeds[i], 0xff, 0xff, 0xff);
      } else {
        font_draw_string_color(cx - 150, iy + 2, speeds[i], 0x60, 0x80, 0xff);
      }
    }

    font_draw_string_color(cx - 150, cy + 62, "Enter ", 0x00, 0xee, 0xff);
    font_draw_string_color(cx - 90, cy + 62, "select  ", 0x00, 0xff, 0x66);
    font_draw_string_color(cx + 10, cy + 62, "Esc ", 0x00, 0xee, 0xff);
    font_draw_string_color(cx + 50, cy + 62, "cancel", 0x00, 0xff, 0x66);

    menu_dirty = SDL_TRUE;
    menu_show();
    gfx_vbl();

    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN) {
        switch (ev.key.keysym.sym) {
        case SDLK_UP: if (selection > 0) selection--; break;
        case SDLK_DOWN: if (selection < 4) selection++; break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
          return selection;
        case SDLK_ESCAPE:
          return -1;
        default: break;
        }
      }
    }
    SDL_Delay(20);
  }
}


void menu_keyboard_test(void) {
  SDL_Event ev;
  int done = 0;
  int mode = 0;  /* 0=selector, 1=test */
  int selection = 0;
  char fname[1024];

  /* Find .kbd files */
  #define MAX_KBD_FILES 40
  char kbd_files[MAX_KBD_FILES][64];
  char kbd_names[MAX_KBD_FILES][64];
  int kbd_user[MAX_KBD_FILES];   /* 1 = from the per-user folder */
  char kbd_userdir[512];
  int num_kbd = 0;

  /* Selectable layouts: every *.kbd shipped in the asset directory, then
   * every *.kbd in the per-user folder (~/.cgterm-kbd, or
   * %APPDATA%\CGTerm\cgterm-kbd on Windows). The asset directory sits
   * inside the .app bundle or Program Files, where users cannot add their
   * own; the per-user folder is where a copied and edited profile goes.
   * The display name is the file name without extension. */
  cfg_user_file(kbd_userdir, sizeof(kbd_userdir), "cgterm-kbd");
  {
    int pass;
    strncpy(kbd_files[0], "default.kbd", 63);
    strncpy(kbd_names[0], "Default (Unicode)", 63);
    kbd_user[0] = 0;
    num_kbd = 1;
    for (pass = 0; pass < 2; pass++) {
      DIR *d = opendir(pass == 0 ? path_asset_root() : kbd_userdir);
      struct dirent *de;
      if (!d) continue;
      while ((de = readdir(d)) != NULL && num_kbd < MAX_KBD_FILES) {
        size_t l = strlen(de->d_name);
        if (l > 4 && l < 56 && strcmp(de->d_name + l - 4, ".kbd") == 0 &&
            (pass == 1 || strcmp(de->d_name, "default.kbd") != 0)) {
          strncpy(kbd_files[num_kbd], de->d_name, 63);
          kbd_files[num_kbd][63] = 0;
          snprintf(kbd_names[num_kbd], 64, "%.*s%s", (int)(l - 4), de->d_name, pass ? " (mine)" : "");
          kbd_user[num_kbd] = pass;
          num_kbd++;
        }
      }
      closedir(d);
    }
  }

  /* Keyboard test state */
  char last_key_name[64] = "";
  int last_petscii[4] = {0, 0, 0, 0};  /* normal, shift, cbm, ctrl */
  char last_sdl_name[32] = "";
  int last_mod = 0;  /* which modifier was active: 0=none, 1=shift, 2=cbm, 3=ctrl */
  int last_actual = 0;  /* the actual PETSCII value that would be sent */
  int last_sym = 0;  /* SDL keycode number */

  while (!done) {
    int lx = 20;
    int ty = 20;
    Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);

    SDL_FillRect(menu_surface, NULL, solidbg);
    menu_draw_borderbox(10, 10, menu_width - 11, menu_height - 11);

    if (mode == 0) {
      /* Layout selector */
      int i;
      int max_visible = (menu_height - 100) / 18;
      int scroll = 0;
      if (selection >= max_visible) scroll = selection - max_visible + 1;

      font_set_font(menu_font[0]);
      font_draw_string_color(lx, ty, "[ ", 0x00, 0xee, 0xff);
      font_draw_string_color(lx + 20, ty, "SELECT KEYBOARD LAYOUT", 0xff, 0x40, 0x80);
      font_draw_string_color(lx + 240, ty, " ]", 0x00, 0xee, 0xff);

      for (i = scroll; i < num_kbd && i < scroll + max_visible; i++) {
        int iy = 44 + (i - scroll) * 18;
        if (i == selection) {
          SDL_Rect r;
          Uint32 sel = SDL_MapRGBA(menu_surface->format, 0x30, 0x50, 0xa0, 0xc0);
          r.x = lx; r.y = iy; r.w = menu_width - 40; r.h = 16;
          SDL_FillRect(menu_surface, &r, sel);
          font_draw_string_color(lx + 5, iy + 2, kbd_names[i], 0xff, 0xff, 0xff);
          font_draw_string_color(lx + 250, iy + 2, kbd_files[i], 0x00, 0xee, 0xff);
        } else {
          font_draw_string_color(lx + 5, iy + 2, kbd_names[i], 0x60, 0x80, 0xff);
          font_draw_string_color(lx + 250, iy + 2, kbd_files[i], 0x40, 0x60, 0x90);
        }
      }

      font_draw_string_color(lx, menu_height - 40, "Enter ", 0x00, 0xee, 0xff);
      font_draw_string_color(lx + 60, menu_height - 40, "select  ", 0x00, 0xff, 0x66);
      font_draw_string_color(lx + 140, menu_height - 40, "T ", 0x00, 0xee, 0xff);
      font_draw_string_color(lx + 160, menu_height - 40, "test keys  ", 0x00, 0xff, 0x66);
      font_draw_string_color(lx + 270, menu_height - 40, "Esc ", 0x00, 0xee, 0xff);
      font_draw_string_color(lx + 310, menu_height - 40, "back", 0x00, 0xff, 0x66);

    } else {
      /* Keyboard test mode */
      font_set_font(menu_font[0]);
      font_draw_string_color(lx, ty, "[ ", 0x00, 0xee, 0xff);
      font_draw_string_color(lx + 20, ty, "KEYBOARD TEST MODE", 0xff, 0x40, 0x80);
      font_draw_string_color(lx + 210, ty, " ]", 0x00, 0xee, 0xff);

      font_draw_string_color(lx, ty + 24, "Press any key to see its C64 mapping.", 0x60, 0x80, 0xff);
      font_draw_string_color(lx, ty + 38, "Try with Shift, Ctrl, and C= (Alt).", 0x60, 0x80, 0xff);

      /* Current layout — show just the filename, not the full path */
      {
        const char *kbdname = cfg_keyboard ? cfg_keyboard : "(default)";
        const char *slash = strrchr(kbdname, '/');
        if (!slash) slash = strrchr(kbdname, '\\');
        if (slash) kbdname = slash + 1;
        font_draw_string_color(lx, ty + 62, "Layout:", 0x00, 0xee, 0xff);
        font_draw_string_color(lx + 80, ty + 62, kbdname, 0x00, 0xff, 0x66);
      }

      if (last_key_name[0]) {
        char buf[80];
        const char *pc_mod_names[] = {"(none)", "Shift", "Alt (C=)", "Ctrl"};

        /* --- PC side --- */
        font_draw_string_color(lx, ty + 80, "PC Key:", 0x00, 0xee, 0xff);
        snprintf(buf, sizeof(buf), "%s  (SDL: %d  Mod: %s)", last_sdl_name, last_sym, pc_mod_names[last_mod]);
        font_draw_string_color(lx + 80, ty + 80, buf, 0xff, 0xff, 0xff);

        snprintf(buf, sizeof(buf), "PETSCii: $%02X (%d)", last_actual, last_actual);
        font_draw_string_color(lx, ty + 96, buf, 0x00, 0xff, 0x66);

        /* Divider line */
        {
          Uint32 divcol = SDL_MapRGBA(menu_surface->format, 0x20, 0x40, 0x60, SDL_ALPHA_OPAQUE);
          menu_draw_line(lx, ty + 124, menu_width - lx, ty + 124, divcol);
        }

        /* All 4 C64 modifier mappings */
        font_draw_string_color(lx, ty + 132, "C64 KEY MAPPiNG FOR THiS KEY:", 0xff, 0x40, 0x80);
        { int mi;
          int row_colors[4][3] = {{0x60,0x80,0xff}, {0x60,0x80,0xff}, {0x60,0x80,0xff}, {0x60,0x80,0xff}};
          row_colors[last_mod][0] = 0x00;
          row_colors[last_mod][1] = 0xff;
          row_colors[last_mod][2] = 0x66;

          for (mi = 0; mi < 4; mi++) {
            int ry = ty + 150 + mi * 16;
            const char *labels[] = {"Normal:     ", "SHiFT:      ", "C= (Alt):   ", "CTRL:       "};
            if (last_petscii[mi] == 0) {
              snprintf(buf, sizeof(buf), "(unmapped)");
            } else {
              snprintf(buf, sizeof(buf), "$%02X (%3d)", last_petscii[mi], last_petscii[mi]);
            }
            /* Active row gets arrow indicator */
            if (mi == last_mod) {
              font_draw_string_color(lx, ry, ">>", 0xff, 0xff, 0xff);
            }
            font_draw_string_color(lx + 25, ry, labels[mi], 0x00, 0xee, 0xff);
            font_draw_string_color(lx + 155, ry, buf,
              row_colors[mi][0], row_colors[mi][1], row_colors[mi][2]);
          }
        }

        /* Show the actual C64 character large on the right */
        if (last_actual >= 32 && last_actual < 128) {
          char ch[2];
          ch[0] = (char)last_actual; ch[1] = 0;
          font_set_font(menu_font[4]);  /* C64 Pro font */
          font_draw_string_color_scaled(menu_width - 100, ty + 140, ch, 0x00, 0xee, 0xff, 4);
        }
      } else {
        font_draw_string_color(lx, ty + 100, "Press a key...", 0x60, 0x60, 0x80);
      }

      font_set_font(menu_font[0]);
      font_draw_string_color(lx, menu_height - 40, "Esc ", 0x00, 0xee, 0xff);
      font_draw_string_color(lx + 40, menu_height - 40, "back to layout selector", 0x00, 0xff, 0x66);
    }

    menu_dirty = SDL_TRUE;
    menu_show();
    gfx_vbl();

    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN) {
        if (mode == 0) {
          /* Selector mode */
          switch (ev.key.keysym.sym) {
          case SDLK_ESCAPE:
            done = 1;
            break;
          case SDLK_UP:
            if (selection > 0) selection--;
            break;
          case SDLK_DOWN:
            if (selection < num_kbd - 1) selection++;
            break;
          case SDLK_t:
            mode = 1;
            last_key_name[0] = 0;
            break;
          case SDLK_RETURN:
          case SDLK_KP_ENTER:
            /* Load selected layout */
            if (kbd_user[selection]) {
#ifdef WINDOWS
              snprintf(fname, sizeof(fname), "%s\\%s", kbd_userdir, kbd_files[selection]);
#else
              snprintf(fname, sizeof(fname), "%s/%s", kbd_userdir, kbd_files[selection]);
#endif
            } else {
              path_build_asset(fname, sizeof(fname), kbd_files[selection]);
            }
            if (kbd_reload(fname) == 0) {
              /* kbd_files[] is a stack array of this function: keep the
               * name in config.c's persistent buffer instead of dangling */
              extern char keyboard[256];
              snprintf(keyboard, sizeof(keyboard), "%.255s", fname);
              cfg_keyboard = keyboard;
              /* a shipped profile is saved by name (the asset folder moves
               * with the install); one of the user's own by its full path */
              cfg_save_setting("keyboard", kbd_user[selection] ? fname : kbd_files[selection]);
              menu_draw_message_timed("Keyboard layout loaded!", 2000);
            } else {
              menu_draw_message_timed("Failed to load layout!", 2000);
            }
            break;
          default:
            break;
          }
        } else {
          /* Test mode */
          if (ev.key.keysym.sym == SDLK_ESCAPE) {
            mode = 0;
          } else if (ev.key.keysym.sym != SDLK_LSHIFT && ev.key.keysym.sym != SDLK_RSHIFT &&
                     ev.key.keysym.sym != SDLK_LCTRL && ev.key.keysym.sym != SDLK_RCTRL &&
                     ev.key.keysym.sym != SDLK_LALT && ev.key.keysym.sym != SDLK_RALT) {
            /* Look up the PETSCII values for this key */
            int sym = ev.key.keysym.sym;
            if (sym >= 0 && sym < SDLK_LAST) {
              extern unsigned char keytable[][5];
              int mod = ev.key.keysym.mod;
              last_petscii[0] = keytable[sym][0];
              last_petscii[1] = keytable[sym][1];
              last_petscii[2] = keytable[sym][2];
              last_petscii[3] = keytable[sym][3];

              /* Determine which modifier is active */
              if (mod & KMOD_CTRL) {
                last_mod = 3;
                last_actual = keytable[sym][3];
              } else if (mod & KMOD_ALT) {
                last_mod = 2;  /* Alt = C= key */
                last_actual = keytable[sym][2];
              } else if (mod & (KMOD_SHIFT | KMOD_CAPS)) {
                last_mod = 1;
                last_actual = keytable[sym][1];
              } else {
                last_mod = 0;
                last_actual = keytable[sym][0];
              }

              /* Unicode-first override: show what kbd_getkey() would actually send */
              if (last_mod < 2) {  /* no Ctrl/Alt modifier */
                unsigned int uc = ev.key.keysym.unicode;
                if (uc >= 'a' && uc <= 'z') last_actual = uc - 32;
                else if (uc >= 'A' && uc <= 'Z') last_actual = uc + 128;
                else if (uc >= 32 && uc < 127) last_actual = (unsigned char)uc;
                else if (uc == 0x00E5) last_actual = 0x5D;  /* å → sc29 = Å */
                else if (uc == 0x00C5) last_actual = 0xDD;  /* Å shifted */
                else if (uc == 0x00F6) last_actual = 0x5C;  /* ö */
                else if (uc == 0x00D6) last_actual = 0xDC;  /* Ö */
                else if (uc == 0x00E4) last_actual = 0x5B;  /* ä → sc27 = Ä */
                else if (uc == 0x00C4) last_actual = 0xDB;  /* Ä shifted */
              }

              last_sym = sym;
              snprintf(last_sdl_name, sizeof(last_sdl_name), "%s",
                       SDL_GetKeyName(ev.key.keysym.sym));
              snprintf(last_key_name, sizeof(last_key_name), "%s", last_sdl_name);
            }
          }
        }
      }
    }
    SDL_Delay(20);
  }
}


void menu_draw_message_timed(const char *message, int timeout_ms) {
  SDL_Event ev;
  unsigned int deadline;

  menu_draw_message(message);
  menu_show();
  gfx_vbl();

  deadline = SDL_GetTicks() + timeout_ms;
  while (SDL_GetTicks() < deadline) {
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN) {
        menu_hide();
        return;
      }
    }
    SDL_Delay(20);
  }
  menu_hide();
  /* Flush stale keypresses so they don't leak into the terminal */
  {
    SDL_Event flush_ev;
    while (SDL_PollEvent(&flush_ev)) {
      if (flush_ev.type == SDL_QUIT) exit(0);
    }
  }
}


/* Blocking SET PATHS submenu.
 * Returns 'u' / 'd' / 's' / 'p' to indicate which path to change, or 0 to cancel. */
int menu_set_paths(void) {
  SDL_Event ev;
  int result = 0;
  int redraw = 1;
  int maxchars;

  while (!result) {
    if (redraw) {
      int lx = 30;
      int ty = 30;
      int line_h = 24;
      Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);

      SDL_FillRect(menu_surface, NULL, solidbg);
      menu_draw_borderbox(10, 10, menu_width - 11, menu_height - 11);

      font_set_font(menu_font[1]);
      font_draw_string_color(lx, ty, "[ ", 0x00, 0xee, 0xff);
      font_draw_string_color(lx + 20, ty, "SET PATHS", 0xff, 0x40, 0x80);
      font_draw_string_color(lx + 110, ty, " ]", 0x00, 0xee, 0xff);

      maxchars = (menu_width - lx - 160) / 10;
      if (maxchars < 16) maxchars = 16;
      if (maxchars > 60) maxchars = 60;

      {
        const char *labels[] = {
          "[U] Upload path:",
          "[D] Download path:",
          "[S] SEQ save path:",
          "[P] Screenshot path:",
        };
        const char *paths[] = { cfg_xferdir, cfg_dldir, cfg_seqdir, cfg_screendir };
        int i;
        char trunc[80];
        for (i = 0; i < 4; ++i) {
          int y = ty + 40 + i * line_h;
          font_set_font(menu_font[0]);
          font_draw_string_color(lx, y, labels[i], 0x00, 0xee, 0xff);
          if ((int)strlen(paths[i]) > maxchars) {
            snprintf(trunc, sizeof(trunc), "...%s", paths[i] + strlen(paths[i]) - maxchars + 3);
          } else {
            snprintf(trunc, sizeof(trunc), "%s", paths[i]);
          }
          font_draw_string_color(lx + 200, y, trunc, 0x00, 0xff, 0x66);
        }
      }

      font_set_font(menu_font[0]);
      font_draw_string_color(lx, menu_height - 30,
        "Press U/D/S/P to change a path, Esc to go back", 0x60, 0x80, 0xff);

      menu_dirty = SDL_TRUE;
      menu_show();
      redraw = 0;
    }

    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN) {
        int uc = ev.key.keysym.unicode;
        if ((uc < 32 || uc >= 127) && ev.key.keysym.sym >= 32 && ev.key.keysym.sym < 127)
          uc = ev.key.keysym.sym;
        if (ev.key.keysym.sym == SDLK_ESCAPE || ev.key.keysym.sym == SDLK_q) {
          result = -1;
        } else if (uc == 'u' || uc == 'U') {
          result = 'u';
        } else if (uc == 'd' || uc == 'D') {
          result = 'd';
        } else if (uc == 's' || uc == 'S') {
          result = 's';
        } else if (uc == 'p' || uc == 'P') {
          result = 'p';
        }
      }
    }
    SDL_Delay(20);
  }
  return (result == -1) ? 0 : result;
}


/* Blocking bookmark info viewer/editor.
 * Shows note text with option to edit. */
void menu_show_bookmark_info(const char *alias, const char *host, int port) {
  const char *note;
  SDL_Event ev;
  int editing = 0;
  char editbuf[2048] = {0};
  int state = cfg_login_state(host, port);
  int editlen = 0;
  int editpos = 0;   /* insertion point within editbuf (issue #5) */
  int done = 0;

  note = cfg_get_bookmark_note(host, port);

  while (!done) {
    int lx = 20, rx = menu_width - 20;
    int ty = 20;
    int y;
    const char *p;
    Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);

    SDL_FillRect(menu_surface, NULL, solidbg);
    menu_draw_borderbox(10, 10, menu_width - 11, menu_height - 11);

    /* Title */
    font_set_font(menu_font[1]);
    font_draw_string_color(lx, ty, alias, 0x00, 0xee, 0xff);
    ty += 16;

    /* Host:port */
    font_set_font(menu_font[0]);
    {
      char hostline[128];
      snprintf(hostline, sizeof(hostline), "%s:%d", host, port);
      font_draw_string_color(lx, ty, hostline, 0x60, 0x80, 0xff);
    }
    ty += 20;

    /* Divider */
    menu_draw_line(lx, ty, rx, ty,
      SDL_MapRGBA(menu_surface->format, 0x20, 0x40, 0x60, SDL_ALPHA_OPAQUE));
    ty += 8;

    const char *status = state == LOGIN_LEGACY ? "Legacy login disabled. M to protect, F to forget." :
        state == LOGIN_HELD ? "Old login disabled. M to enable, F to forget." :
        state == LOGIN_SAVED ? "Saved login  /  OS keyring" :
        state == LOGIN_ERROR ? "Cannot read notes. Check file or permissions." : "No saved login";
    if (editing == 2) status = "Login script  e.g. w:Name;s:USER;cr;w:Pass;s:PASS;cr";
    font_draw_string_color(lx, ty, status, 0xff, 0xc0, 0x80);
    ty += 18;
    if (editing) {
      /* Show edit buffer with cursor */
      font_set_font(menu_font[0]);
      font_draw_string_color(lx, ty, "Arrows move, Enter saves, Esc cancels", 0xff, 0x40, 0x80);
      ty += 16;

      /* Render edit buffer line by line, placing the cursor at editpos. The
       * line breaking here (on '\n' or at 60 chars) must match the walk used
       * to locate the cursor so the "_" lands under the right character. */
      {
        int ei = 0;
        int mask = editing == 2 || strstr(editbuf, "login=") || strstr(editbuf, "login:");
        int cursor_x = lx, cursor_y = ty;
        int found = 0;
        y = ty;
        while (ei <= editlen && y < menu_height - 40) {
          char line[80];
          int li = 0;
          while (ei < editlen && editbuf[ei] != '\n' && li < 60) {
            if (ei == editpos) { cursor_x = lx + li * 10; cursor_y = y; found = 1; }
            line[li++] = mask ? '*' : editbuf[ei];
            ei++;
          }
          line[li] = 0;
          if (!found && ei == editpos) { cursor_x = lx + li * 10; cursor_y = y; found = 1; }
          if (ei < editlen && editbuf[ei] == '\n') ei++;
          font_draw_string_color(lx, y, line, 0x00, 0xff, 0x66);
          y += 14;
          if (ei >= editlen) break;
        }
        font_draw_string_color(cursor_x, cursor_y, "_", 0xff, 0xff, 0xff);
      }
    } else {
      /* Display note */
      font_set_font(menu_font[0]);
      if (!note || !note[0]) {
        font_draw_string_color(lx, ty, "(No notes yet)", 0x60, 0x60, 0x80);
      } else {
        p = note;
        y = ty;
        while (*p && y < menu_height - 40) {
          char line[80];
          int li = 0;
          while (*p && *p != '\n' && li < 60) {
            line[li++] = *p++;
          }
          line[li] = 0;
          if (*p == '\n') p++;
          font_draw_string_color(lx, y, line, 0x00, 0xff, 0x66);
          y += 14;
        }
      }
    }

    /* Hints at bottom */
    font_set_font(menu_font[0]);
    if (!editing) {
      font_draw_string_color(lx, menu_height - 26, state == LOGIN_SAVED ?
          "E Notes    L Replace login    F Forget    Esc Back" :
          "E Notes    L Save login    Esc Back", 0x00, 0xee, 0xff);
    }

    menu_dirty = SDL_TRUE;
    menu_show();
    gfx_vbl();

    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN) {
        if (editing) {
          if (editpos > editlen) editpos = editlen;
          if (editpos < 0) editpos = 0;
          switch (ev.key.keysym.sym) {
          case SDLK_ESCAPE:
            secret_clear(editbuf, sizeof editbuf);
            editing = 0;
            break;
          case SDLK_RETURN:
          case SDLK_KP_ENTER:
            editbuf[editlen] = 0;
            const char *script = !strncmp(editbuf, "login=", 6) ? editbuf + 6 : editbuf;
            if (!(editing == 2 ? cfg_store_login(host, port, script)
                               : cfg_set_bookmark_note(host, port, editbuf))) {
              menu_draw_message_timed("Save failed. Check entry and OS keyring.", 2500);
              break;
            }
            secret_clear(editbuf, sizeof editbuf);
            note = cfg_get_bookmark_note(host, port);
            state = cfg_login_state(host, port);
            editing = 0;
            break;
          case SDLK_LEFT:
            if (editpos > 0) editpos--;
            break;
          case SDLK_RIGHT:
            if (editpos < editlen) editpos++;
            break;
          case SDLK_HOME:
            /* start of the current line */
            while (editpos > 0 && editbuf[editpos - 1] != '\n') editpos--;
            break;
          case SDLK_END:
            /* end of the current line */
            while (editpos < editlen && editbuf[editpos] != '\n') editpos++;
            break;
          case SDLK_BACKSPACE:
            /* delete the character before the cursor */
            if (editpos > 0) {
              memmove(editbuf + editpos - 1, editbuf + editpos, editlen - editpos);
              editpos--;
              editlen--;
              editbuf[editlen] = 0;
            }
            break;
          case SDLK_DELETE:
            /* delete the character under the cursor */
            if (editpos < editlen) {
              memmove(editbuf + editpos, editbuf + editpos + 1, editlen - editpos - 1);
              editlen--;
              editbuf[editlen] = 0;
            }
            break;
          default:
            {
              int uc = ev.key.keysym.unicode;
              int limit = editing == 2 ? LOGIN_SIZE - 1 : (int)sizeof editbuf - 1;
              if (menu_is_paste_key(&ev)) {
                char clip[sizeof editbuf + 1];
                int ci, cn = editing == 2 ? clipboard_get_field(clip, sizeof clip) : clipboard_get_line(clip, sizeof clip);
                if (cn < 0 || cn > limit - editlen) {
                  secret_clear(clip, sizeof clip);
                  menu_draw_message_timed("Paste a shorter ASCII line.", 2000);
                  break;
                }
                for (ci = 0; ci < cn; ci++) {
                  memmove(editbuf + editpos + 1, editbuf + editpos, editlen - editpos);
                  editbuf[editpos] = clip[ci];
                  editpos++;
                  editlen++;
                  editbuf[editlen] = 0;
                }
                secret_clear(clip, sizeof clip);
                break;
              }
              if (ev.key.keysym.mod & (KMOD_CTRL | KMOD_META)) {
                break;   /* a shortcut, not a character */
              }
              if ((uc < 32 || uc >= 127) && ev.key.keysym.sym >= 32 && ev.key.keysym.sym < 127)
                uc = ev.key.keysym.sym;
              if (uc >= 32 && uc < 127 && editlen < limit) {
                /* insert at the cursor, pushing the rest of the text right */
                memmove(editbuf + editpos + 1, editbuf + editpos, editlen - editpos);
                editbuf[editpos] = (char)uc;
                editpos++;
                editlen++;
                editbuf[editlen] = 0;
              }
            }
            break;
          }
        } else {
          switch (ev.key.keysym.sym) {
          case SDLK_ESCAPE:
          case SDLK_n:
          case SDLK_q:
            done = 1;
            break;
          case SDLK_f:
          case SDLK_m:
            if (ev.key.keysym.sym == SDLK_f) {
              if (state > LOGIN_NONE && menu_confirm("Forget this board's saved login? (Y/N)") &&
                  !cfg_forget_login(host, port))
                menu_draw_message_timed("Could not forget login. Check OS keyring.", 2500);
            } else if (state == LOGIN_HELD) {
              if (menu_confirm("Enable this old login for the selected board? (Y/N)") &&
                  !cfg_migrate_login(host, port))
                menu_draw_message_timed("Could not enable login.", 2200);
            } else if (state == LOGIN_LEGACY && !cfg_migrate_login(host, port)) {
              menu_draw_message_timed("Login disabled. Plaintext remains in notes.", 3000);
            }
            state = cfg_login_state(host, port);
            note = cfg_get_bookmark_note(host, port);
            break;
          case SDLK_l:
            if (state == LOGIN_ERROR) break;
            editing = 2;
            editbuf[0] = 0;
            editlen = editpos = 0;
            break;
          case SDLK_e:
            if (state == LOGIN_ERROR) break;
            /* Start editing */
            editing = 1;
            if (note && note[0]) {
              strncpy(editbuf, note, sizeof(editbuf) - 1);
              editbuf[sizeof(editbuf) - 1] = 0;
              editlen = (int)strlen(editbuf);
            } else {
              editbuf[0] = 0;
              editlen = 0;
            }
            editpos = editlen;   /* start at the end of the existing text */
            break;
          default:
            break;
          }
        }
      }
    }
    SDL_Delay(20);
  }
  secret_clear(editbuf, sizeof editbuf);
}


/* Text-macro manager (issue #8). Lists the 10 macros, lets you edit each one
 * as a single line of text, and send one. Returns the slot to send (0..9) when
 * the user picks one with Return, or -1 when they just back out. Macros are
 * also fired straight from the terminal with Cmd/Win + 0..9. */
int menu_macros(void) {
  SDL_Event ev;
  int sel = 0;
  int editing = 0;
  char editbuf[256];
  int editlen = 0, editpos = 0;
  int result = -1;
  int done = 0;
  int i;

  while (!done) {
    int lx = 20;
    int ty = 20;
    Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);
    int line_h = 16;

    SDL_FillRect(menu_surface, NULL, solidbg);
    menu_draw_borderbox(10, 10, menu_width - 11, menu_height - 11);

    font_set_font(menu_font[1]);
    font_draw_string_color(lx, ty, "MACROS", PAL_TITLE);
    ty += 18;
    font_set_font(menu_font[0]);
    font_draw_string_color(lx, ty, "Cmd/Win + 0-9 sends a macro from the terminal.", PAL_HINT);
    ty += 18;

    for (i = 0; i < 10; i++) {
      const char *txt = (editing && i == sel) ? editbuf : cfg_macros[i];
      int y = ty + i * line_h;
      int filled = (txt && txt[0]);
      char keystr[2], body[96];
      int vr, vg, vb;
      keystr[0] = (char)('0' + i); keystr[1] = 0;
      if (i == sel)    { vr = 0xff; vg = 0xff; vb = 0xff; }                 /* selected */
      else if (filled) { menu_value_rgb(OPTV_ON, &vr, &vg, &vb); }          /* has text */
      else             { menu_value_rgb(OPTV_OFF, &vr, &vg, &vb); }         /* empty    */
      /* "[n]" key like a menu shortcut; the selected slot's digit is yellow */
      font_set_font(menu_font[0]);
      font_draw_string_color(lx, y, "[", PAL_BRACKET);
      font_set_font(menu_font[1]);
      font_draw_string_color(lx + 10, y, keystr, 0xff, 0xff, (i == sel) ? 0x54 : 0xff);
      font_set_font(menu_font[0]);
      font_draw_string_color(lx + 20, y, "]", PAL_BRACKET);
      snprintf(body, sizeof(body), "%.*s", (int)sizeof(body) - 1, filled ? txt : "(empty)");
      font_draw_string_color(lx + 40, y, body, vr, vg, vb);
      if (editing && i == sel) {
        /* caret under the insertion point ("[n] " prefix is 4 cells) */
        font_draw_string_color(lx + 40 + editpos * 10, y, "_", 0xff, 0xff, 0xff);
      }
    }

    font_set_font(menu_font[0]);
    if (editing) {
      font_draw_string_color(lx, menu_height - 26,
        "Arrows move, Enter saves, Esc cancels  (\\r = Return)", PAL_HINT);
    } else {
      font_draw_string_color(lx, menu_height - 26,
        "Up/Down select, E edit, Enter send, Esc back", PAL_HINT);
    }

    menu_dirty = SDL_TRUE;
    menu_show();
    gfx_vbl();

    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type != SDL_KEYDOWN) continue;
      if (editing) {
        if (editpos > editlen) editpos = editlen;
        if (editpos < 0) editpos = 0;
        switch (ev.key.keysym.sym) {
        case SDLK_ESCAPE:
          editing = 0;
          break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: {
          char key[20];
          editbuf[editlen] = 0;
          snprintf(cfg_macros[sel], sizeof(cfg_macros[sel]), "%s", editbuf);
          snprintf(key, sizeof(key), "macro%d", sel);
          cfg_save_setting(key, editbuf);
          editing = 0;
          break;
        }
        case SDLK_LEFT:  if (editpos > 0) editpos--; break;
        case SDLK_RIGHT: if (editpos < editlen) editpos++; break;
        case SDLK_HOME:  editpos = 0; break;
        case SDLK_END:   editpos = editlen; break;
        case SDLK_BACKSPACE:
          if (editpos > 0) {
            memmove(editbuf + editpos - 1, editbuf + editpos, editlen - editpos);
            editpos--; editlen--; editbuf[editlen] = 0;
          }
          break;
        case SDLK_DELETE:
          if (editpos < editlen) {
            memmove(editbuf + editpos, editbuf + editpos + 1, editlen - editpos - 1);
            editlen--; editbuf[editlen] = 0;
          }
          break;
        default: {
          int uc = ev.key.keysym.unicode;
          if (menu_is_paste_key(&ev)) {
            char clip[256];
            int ci, cn = clipboard_get_line(clip, sizeof(clip));
            for (ci = 0; ci < cn && editlen < (int)sizeof(editbuf) - 2; ci++) {
              memmove(editbuf + editpos + 1, editbuf + editpos, editlen - editpos);
              editbuf[editpos] = clip[ci];
              editpos++;
              editlen++;
              editbuf[editlen] = 0;
            }
            break;
          }
          if (ev.key.keysym.mod & (KMOD_CTRL | KMOD_META)) {
            break;   /* a shortcut, not a character */
          }
          if ((uc < 32 || uc >= 127) && ev.key.keysym.sym >= 32 && ev.key.keysym.sym < 127)
            uc = ev.key.keysym.sym;
          if (uc >= 32 && uc < 127 && editlen < (int)sizeof(editbuf) - 2) {
            memmove(editbuf + editpos + 1, editbuf + editpos, editlen - editpos);
            editbuf[editpos] = (char)uc;
            editpos++; editlen++; editbuf[editlen] = 0;
          }
          break;
        }
        }
      } else {
        switch (ev.key.keysym.sym) {
        case SDLK_ESCAPE:
        case SDLK_q:
          done = 1;
          break;
        case SDLK_UP:    if (sel > 0) sel--; break;
        case SDLK_DOWN:  if (sel < 9) sel++; break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
          if (cfg_macros[sel][0]) { result = sel; done = 1; }
          break;
        case SDLK_e:
          editing = 1;
          snprintf(editbuf, sizeof(editbuf), "%s", cfg_macros[sel]);
          editlen = (int)strlen(editbuf);
          editpos = editlen;
          break;
        default:
          if (ev.key.keysym.sym >= SDLK_0 && ev.key.keysym.sym <= SDLK_9) {
            sel = ev.key.keysym.sym - SDLK_0;
          }
          break;
        }
      }
    }
    SDL_Delay(20);
  }
  return result;
}


void menu_print_bookmark(int slot, int col, char *text) {
  int y, x;
  char label[12];
  int cx = menu_width / 2;

  y = 32 + slot * 17;
  x = (col == 0) ? 15 : cx + 10;

  /* Slot label */
  if (col == 0) {
    snprintf(label, sizeof(label), "%d", slot);
  } else {
    snprintf(label, sizeof(label), "%d", slot + 20);
  }

  font_set_font(menu_font[1]);
  font_draw_string_color(x, y, label, 0x00, 0xff, 0x66);
  font_set_font(menu_font[0]);
  if (text && text[0]) {
    font_draw_string_color(x + 20, y, text, 0x00, 0xee, 0xff);
  } else {
    /* Empty slot */
    font_draw_string_color(x + 20, y, "Add your BBS here", 0x50, 0x40, 0x70);
  }
}


void menu_draw_bookmarks_sel(int selected) {
  int base = selected / 40 * 40;
  selected -= base;
  int i;
  int cx = menu_width / 2;
  Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);

  SDL_FillRect(menu_surface, NULL, solidbg);
  menu_draw_borderbox(7, 7, menu_width - 8, menu_height - 8);

  /* Title */
  {
    const char *bm_title = "ELiTE BULLETiN BOARD SYSTEMS";
    font_set_font(menu_font[1]);
    font_draw_string_color(cx - (int)strlen(bm_title) * 5, 12, bm_title, 0xff, 0x40, 0x80);
  }

  /* Divider line */
  menu_draw_line(cx, 32, cx, menu_height - 32,
    SDL_MapRGBA(menu_surface->format, 0x20, 0x40, 0x60, SDL_ALPHA_OPAQUE));

  /* Left column: slots 0-19 */
  for (i = 0; i < 20; ++i) {
    /* Highlight selected entry */
    if (i == selected) {
      SDL_Rect r;
      r.x = 12; r.y = 32 + i * 17 - 1; r.w = cx - 14; r.h = 15;
      SDL_FillRect(menu_surface, &r, selectcolor);
    }
    menu_print_bookmark(i, 0,
      (base + i < cfg_numbookmarks) ? cfg_bookmark_alias[base + i] : NULL);
  }

  /* Right column: slots 20-39 */
  for (i = 0; i < 20; ++i) {
    if (i + 20 == selected) {
      SDL_Rect r;
      r.x = cx + 8; r.y = 32 + i * 17 - 1; r.w = cx - 14; r.h = 15;
      SDL_FillRect(menu_surface, &r, selectcolor);
    }
    menu_print_bookmark(i, 1,
      (base + i + 20 < cfg_numbookmarks) ? cfg_bookmark_alias[base + i + 20] : NULL);
  }

  /* Hint */
  font_set_font(menu_font[0]);
  {
    int hx = 15;
    int hy = menu_height - 20;
    font_set_font(menu_font[0]);
    font_draw_string_color(hx, hy, "Enter/0-9=", 0x00, 0xee, 0xff);   /* a digit dials 0-9 at once */
    font_set_font(menu_font[1]);
    font_draw_string_color(hx + 100, hy, "dial", 0x00, 0xff, 0x66);
    {
      /* key, label, x of the key; the label follows 20 px (40 for Esc) later */
      static const struct { const char *key, *label; int x, gap; } hints[] = {
        { "A=", "add", 150, 20 }, { "E=", "edit", 205, 20 }, { "D=", "del", 270, 20 },
        { "N=", "notes", 325, 20 }, { "+=", "add last", 400, 20 }, { "Esc=", "back", 515, 40 },
      };
      unsigned int h;
      for (h = 0; h < sizeof(hints) / sizeof(hints[0]); h++) {
        font_set_font(menu_font[0]);
        font_draw_string_color(hx + hints[h].x, hy, hints[h].key, 0x00, 0xee, 0xff);
        font_set_font(menu_font[1]);
        font_draw_string_color(hx + hints[h].x + hints[h].gap, hy, hints[h].label, 0x00, 0xff, 0x66);
      }
    }
  }

  menu_dirty = SDL_TRUE;
}

void menu_draw_bookmarks(void) {
  menu_draw_bookmarks_sel(-1);
}


void menu_fs_draw(const char *title) {
  Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);
  SDL_FillRect(menu_surface, NULL, solidbg);

  /* Border */
  menu_draw_box(5, 5, menu_width - 6, menu_height - 6,
    SDL_MapRGBA(menu_surface->format, 0x40, 0x80, 0xff, SDL_ALPHA_OPAQUE));

  /* Title with brackets */
  font_set_font(menu_font[0]);
  font_draw_string_color(12, 10, "[ ", 0x00, 0xee, 0xff);
  font_draw_string_color(32, 10, title, 0xff, 0x40, 0x80);
  font_draw_string_color(32 + (int)strlen(title) * 10, 10, " ]", 0x00, 0xee, 0xff);
}


void menu_fs_draw_path(const char *path) {
  SDL_Rect r;
  char truncpath[60];
  int pathlen = (int)strlen(path);
  int maxchars = (menu_width - 24) / 10;

  /* Clear path area */
  r.x = 12; r.y = 24; r.w = menu_width - 24; r.h = 14;
  SDL_FillRect(menu_surface, &r, bgcolor);

  /* Truncate from the left if too long */
  if (pathlen > maxchars - 1) {
    snprintf(truncpath, sizeof(truncpath), "...%s", path + pathlen - maxchars + 4);
  } else {
    snprintf(truncpath, sizeof(truncpath), "%s", path);
  }
  /* Replace backslashes with forward slashes for display
   * (C64 font maps 0x5C to pound sign) */
  {
    char *bp;
    for (bp = truncpath; *bp; bp++) {
      if (*bp == '\\') *bp = '/';
    }
  }

  font_set_font(menu_font[0]);
  font_draw_string_color(12, 26, "PATH", 0xff, 0x40, 0x80);
  font_draw_string_color(52, 26, ":>", 0x00, 0xff, 0x66);
  font_draw_string_color(72, 26, " ", 0x00, 0xee, 0xff);
  font_draw_string_color(82, 26, truncpath, 0xc0, 0x80, 0xff);

  /* Divider line below path */
  {
    Uint32 divcol = SDL_MapRGBA(menu_surface->format, 0x20, 0x40, 0x60, SDL_ALPHA_OPAQUE);
    menu_draw_line(12, 39, menu_width - 12, 39, divcol);
  }

  /* Divider above hints */
  {
    Uint32 divcol = SDL_MapRGBA(menu_surface->format, 0x20, 0x40, 0x60, SDL_ALPHA_OPAQUE);
    menu_draw_line(12, menu_height - 32, menu_width - 12, menu_height - 32, divcol);
  }

  /* Navigation hints — bracketed keys, consistent with main menu */
  {
    int hx = 12;
    int hy = menu_height - 20;
    font_set_font(menu_font[0]);
    font_draw_string_color(hx, hy, "[", 0x00, 0xee, 0xff);
    font_draw_string_color(hx + 10, hy, "C", 0xff, 0xff, 0xff);
    font_draw_string_color(hx + 20, hy, "]", 0x00, 0xee, 0xff);
    font_draw_string_color(hx + 30, hy, "Create ", 0x60, 0x80, 0xff);

    font_draw_string_color(hx + 100, hy, "[", 0x00, 0xee, 0xff);
    font_draw_string_color(hx + 110, hy, "R", 0xff, 0xff, 0xff);
    font_draw_string_color(hx + 120, hy, "]", 0x00, 0xee, 0xff);
    font_draw_string_color(hx + 130, hy, "Rename ", 0x60, 0x80, 0xff);

    font_draw_string_color(hx + 200, hy, "[", 0x00, 0xee, 0xff);
    font_draw_string_color(hx + 210, hy, "D", 0xff, 0xff, 0xff);
    font_draw_string_color(hx + 220, hy, "]", 0x00, 0xee, 0xff);
    font_draw_string_color(hx + 230, hy, "Delete ", 0x60, 0x80, 0xff);

    font_draw_string_color(hx + 300, hy, "[", 0x00, 0xee, 0xff);
    font_draw_string_color(hx + 310, hy, "F2", 0xff, 0xff, 0xff);
    font_draw_string_color(hx + 330, hy, "]", 0x00, 0xee, 0xff);
    font_draw_string_color(hx + 340, hy, "Save ", 0x60, 0x80, 0xff);

    font_draw_string_color(hx + 390, hy, "[", 0x00, 0xee, 0xff);
    font_draw_string_color(hx + 400, hy, "Esc", 0xff, 0xff, 0xff);
    font_draw_string_color(hx + 430, hy, "]", 0x00, 0xee, 0xff);
    font_draw_string_color(hx + 440, hy, "Back", 0x60, 0x80, 0xff);
  }

  menu_dirty = 1;
}


/* Scrollable text viewer for help file */
void menu_show_help(const char *filename) {
  FILE *f;
  char lines[500][80];
  int num_lines = 0;
  int scroll = 0;
  int visible;
  SDL_Event ev;
  int done = 0;

  f = fopen(filename, "r");
  if (!f) {
    menu_draw_message("Help file not found!");
    menu_show();
    gfx_vbl();
    SDL_Delay(2000);
    return;
  }

  while (num_lines < 500 && fgets(lines[num_lines], 79, f)) {
    /* Strip newline */
    int len = (int)strlen(lines[num_lines]);
    if (len > 0 && lines[num_lines][len-1] == '\n') lines[num_lines][len-1] = 0;
    num_lines++;
  }
  fclose(f);

  visible = (menu_height - 60) / 14;

  while (!done) {
    int i;
    int lx = 20, ty = 30;
    Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);

    SDL_FillRect(menu_surface, NULL, solidbg);
    menu_draw_box(5, 5, menu_width - 6, menu_height - 6,
      SDL_MapRGBA(menu_surface->format, 0x40, 0x80, 0xff, SDL_ALPHA_OPAQUE));

    font_set_font(menu_font[0]);
    font_draw_string_color(lx, 10, "[ ", 0x00, 0xee, 0xff);
    font_draw_string_color(lx + 20, 10, "HELP", 0xff, 0x40, 0x80);
    font_draw_string_color(lx + 60, 10, " ]", 0x00, 0xee, 0xff);

    /* Scroll indicator */
    {
      char scrollinfo[32];
      snprintf(scrollinfo, sizeof(scrollinfo), "%d/%d", scroll + 1, num_lines);
      font_draw_string_color(menu_width - 100, 10, scrollinfo, 0x60, 0x80, 0xff);
    }

    /* Draw visible lines */
    for (i = 0; i < visible && scroll + i < num_lines; i++) {
      /* Color section headers differently */
      char *line = lines[scroll + i];
      if (strstr(line, "===") || strstr(line, "---")) {
        font_draw_string_color(lx, ty + i * 14, line, 0x00, 0xee, 0xff);
      } else if (scroll + i + 1 < num_lines &&
                 (strncmp(lines[scroll + i + 1], "  ---", 5) == 0 ||
                  strncmp(lines[scroll + i + 1], "  ===", 5) == 0)) {
        /* a heading is the line above an underline, whatever it says */
        font_draw_string_color(lx, ty + i * 14, line, 0xff, 0x40, 0x80);
      } else {
        font_draw_string_color(lx, ty + i * 14, line, 0x60, 0x80, 0xff);
      }
    }

    /* Hints at bottom */
    font_draw_string_color(lx, menu_height - 18, "Up/Down ", 0x00, 0xee, 0xff);
    font_draw_string_color(lx + 80, menu_height - 18, "scroll  ", 0x00, 0xff, 0x66);
    font_draw_string_color(lx + 160, menu_height - 18, "PgUp/PgDn ", 0x00, 0xee, 0xff);
    font_draw_string_color(lx + 270, menu_height - 18, "page  ", 0x00, 0xff, 0x66);
    font_draw_string_color(lx + 320, menu_height - 18, "Esc ", 0x00, 0xee, 0xff);
    font_draw_string_color(lx + 360, menu_height - 18, "back", 0x00, 0xff, 0x66);

    menu_dirty = SDL_TRUE;
    menu_show();
    gfx_vbl();

    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN) {
        switch (ev.key.keysym.sym) {
        case SDLK_ESCAPE: done = 1; break;
        case SDLK_UP: if (scroll > 0) scroll--; break;
        case SDLK_DOWN: if (scroll < num_lines - visible) scroll++; break;
        case SDLK_PAGEUP: scroll -= visible; if (scroll < 0) scroll = 0; break;
        case SDLK_PAGEDOWN: scroll += visible; if (scroll > num_lines - visible) scroll = num_lines - visible; if (scroll < 0) scroll = 0; break;
        case SDLK_HOME: scroll = 0; break;
        case SDLK_END: scroll = num_lines - visible; if (scroll < 0) scroll = 0; break;
        default: break;
        }
      }
    }
    SDL_Delay(20);
  }
}


void menu_fs_clear(void) {
  SDL_Rect r;

  r.w = menu_width - 24;
  r.h = menu_height - 60;
  r.x = 12;
  r.y = 40;
  SDL_FillRect(menu_surface, &r, bgcolor);
  menu_dirty = 1;
}


/* entrytype: 0=file, 1=dir, 2=disk image, 3=special (Use this folder, <- Back),
 *            4=CBM directory entry, 5=CBM directory header (both inside a
 *            disk image; fileselector.c lays the text out in fixed columns,
 *            see fs_format_entry / fs_format_header there) */
void menu_fs_draw_blocks_free(const char *text) {
  int len = (int)strlen(text);
  font_set_font(menu_font[0]);
  font_draw_string_color(menu_width - len * 10 - 15, 14, text, 0x00, 0xff, 0x66);
}


/* Draw columns [from, from+len) of a fixed-layout line at character column
 * `from` (10 px per character); stops early at the end of the text. */
static void menu_fs_draw_cols(int x, int y, const char *text, int from, int len, int r, int g, int b) {
  char buf[32];
  int tl = (int)strlen(text), i;

  if (from >= tl || len <= 0) {
    return;
  }
  if (len > (int)sizeof(buf) - 1) len = (int)sizeof(buf) - 1;
  for (i = 0; i < len && from + i < tl; i++) {
    buf[i] = text[from + i];
  }
  buf[i] = 0;
  font_draw_string_color(x + from * 10, y, buf, r, g, b);
}


/* The 3-letter CBM file type at columns 24-26 of a directory entry line,
 * in the same colours the extension-based host listing uses. */
static void menu_fs_draw_cbm_type(int x, int y, const char *text) {
  const char *t = strlen(text) >= 27 ? text + 24 : "";

  if (strncmp(t, "PRG", 3) == 0) {
    menu_fs_draw_cols(x, y, text, 24, 3, 0x60, 0xff, 0x60);
  } else if (strncmp(t, "SEQ", 3) == 0) {
    menu_fs_draw_cols(x, y, text, 24, 3, 0xff, 0xcc, 0x60);
  } else if (strncmp(t, "USR", 3) == 0) {
    menu_fs_draw_cols(x, y, text, 24, 3, 0xff, 0x60, 0xff);
  } else if (strncmp(t, "REL", 3) == 0) {
    menu_fs_draw_cols(x, y, text, 24, 3, 0x00, 0xee, 0xff);
  } else if (strncmp(t, "DEL", 3) == 0) {
    menu_fs_draw_cols(x, y, text, 24, 3, 0xa0, 0xa0, 0xa0);
  } else {
    menu_fs_draw_cols(x, y, text, 24, 3, 0x60, 0x80, 0xff);
  }
}


void menu_fs_draw_line(int line, const char *text, int selected, int entrytype, unsigned int filesize) {
  SDL_Rect r;
  int x, y;
  int maxname = (menu_width - 100) / 10;  /* leave room for size on right */
  char namebuf[64];
  char sizebuf[12];

  y = 42 + line * 14;
  x = 12;

  /* Only highlight the cursor row, not tagged rows */
  r.w = menu_width - 24;
  r.h = 14;
  r.x = x;
  r.y = y;
  SDL_FillRect(menu_surface, &r, selected ? selectcolor : bgcolor);

  /* Draw tag star in bright green if tagged (text starts with '*') */
  if (text[0] == '*') {
    font_set_font(menu_font[0]);
    font_draw_string_color(x, y + 1, "*", 0x00, 0xff, 0x66);
    text++;
    x += 10;
  } else if (text[0] == ' ') {
    text++;
    x += 10;
  }

  if (maxname > 50) maxname = 50;

  /* Format size string for files */
  sizebuf[0] = 0;
  if (entrytype == 0 && filesize > 0) {
    if (filesize >= 1048576) {
      snprintf(sizebuf, sizeof(sizebuf), "%dM", (int)(filesize / 1048576));
    } else if (filesize >= 1024) {
      snprintf(sizebuf, sizeof(sizebuf), "%dK", (int)(filesize / 1024));
    } else {
      snprintf(sizebuf, sizeof(sizebuf), "%d", filesize);
    }
  } else if (entrytype == 2 && filesize > 0) {
    if (filesize >= 1024) {
      snprintf(sizebuf, sizeof(sizebuf), "%dK", (int)(filesize / 1024));
    } else {
      snprintf(sizebuf, sizeof(sizebuf), "%d", filesize);
    }
  }

  /* Format name with type prefix */
  switch (entrytype) {
  case 1: /* directory */
    snprintf(namebuf, sizeof(namebuf), "%s", text);
    break;
  case 2: /* disk image */
    snprintf(namebuf, sizeof(namebuf), "%s", text);
    break;
  default:
    snprintf(namebuf, sizeof(namebuf), "%s", text);
    break;
  }

  /* Draw name */
  font_set_font(menu_font[0]);
  switch (entrytype) {
  case 1:
    /* Directory: folder icon + name in green */
    font_draw_string_color(x, y + 1, "DIR:", 0x00, 0xee, 0xff);
    font_draw_string_color(x + 40, y + 1, text, 0x00, 0xff, 0x66);
    break;
  case 2:
    /* Disk image: disk icon + name in orange */
    font_draw_string_color(x, y + 1, "IMG:", 0xff, 0x88, 0x00);
    font_draw_string_color(x + 40, y + 1, text, 0xff, 0xaa, 0x44);
    break;
  case 4:
    /* CBM directory entry:  BBBB "NAME"             *PRG<
     * blocks muted, name light blue, '*' (splat) red, type by kind,
     * '<' (locked) yellow */
    menu_fs_draw_cols(x, y + 1, text, 0, 4, 0x40, 0x80, 0x90);
    menu_fs_draw_cols(x, y + 1, text, 4, 18, 0x60, 0x80, 0xff);
    if (strlen(text) > 23 && text[23] == '*') {
      menu_fs_draw_cols(x, y + 1, text, 23, 1, 0xff, 0x40, 0x40);
    }
    menu_fs_draw_cbm_type(x, y + 1, text);
    if (strlen(text) > 27 && text[27] == '<') {
      menu_fs_draw_cols(x, y + 1, text, 27, 1, 0xff, 0xff, 0x54);
    }
    break;
  case 5:
    /* CBM directory header:  0 "DISK NAME       " ID 2A  — drawn in
     * reverse video like the C64 does, name white, the rest cyan */
    {
      SDL_Rect hr;
      int hl = (int)strlen(text);
      hr.x = x; hr.y = y; hr.w = hl * 10 + 4; hr.h = 14;
      SDL_FillRect(menu_surface, &hr, SDL_MapRGBA(menu_surface->format, 0x20, 0x30, 0x70, 0xf0));
    }
    menu_fs_draw_cols(x, y + 1, text, 0, 2, 0x00, 0xee, 0xff);
    menu_fs_draw_cols(x, y + 1, text, 2, 18, 0xff, 0xff, 0xff);
    menu_fs_draw_cols(x, y + 1, text, 20, 8, 0x00, 0xee, 0xff);
    break;
  case 3:
    /* Special entries */
    font_set_font(menu_font[0]);
    if (strstr(namebuf, "SELECT")) {
      /* SELECT THIS PATH — brackets cyan, text green */
      font_draw_string_color(x, y + 1, "[", 0x00, 0xee, 0xff);
      font_draw_string_color(x + 10, y + 1, " SELECT THIS PATH ", 0xff, 0xff, 0xff);
      font_draw_string_color(x + 200, y + 1, "]", 0x00, 0xee, 0xff);
    } else if (strstr(namebuf, "Back")) {
      /* <- Back — arrow cyan, text light blue */
      font_draw_string_color(x, y + 1, "<-", 0x00, 0xee, 0xff);
      font_draw_string_color(x + 24, y + 1, "Back", 0x60, 0x80, 0xff);
    } else {
      font_draw_string_color(x, y + 1, namebuf, 0x00, 0xee, 0xff);
    }
    break;
  default:
    /* Regular files: color-coded by extension */
    {
      char *ext = strrchr(namebuf, '.');
      if (ext) {
        if (strcasecmp(ext, ".prg") == 0) {
          font_draw_string_color(x, y + 1, "PRG:", 0x80, 0xff, 0x80);
          font_draw_string_color(x + 40, y + 1, namebuf, 0x60, 0xff, 0x60);
        } else if (strcasecmp(ext, ".seq") == 0) {
          font_draw_string_color(x, y + 1, "SEQ:", 0xff, 0xaa, 0x80);
          font_draw_string_color(x + 40, y + 1, namebuf, 0xff, 0xcc, 0x60);
        } else if (strcasecmp(ext, ".usr") == 0) {
          font_draw_string_color(x, y + 1, "USR:", 0xff, 0x80, 0xff);
          font_draw_string_color(x + 40, y + 1, namebuf, 0xff, 0x60, 0xff);
        } else if (strcasecmp(ext, ".del") == 0) {
          font_draw_string_color(x, y + 1, "DEL:", 0x80, 0x80, 0x80);
          font_draw_string_color(x + 40, y + 1, namebuf, 0xa0, 0xa0, 0xa0);
        } else {
          font_draw_string_color(x, y + 1, namebuf, 0x60, 0x80, 0xff);
        }
      } else {
        font_draw_string_color(x, y + 1, namebuf, 0x60, 0x80, 0xff);
      }
    }
    break;
  }

  /* Draw size on the right */
  if (sizebuf[0]) {
    int sw = (int)strlen(sizebuf) * 10;
    font_set_font(menu_font[0]);
    font_draw_string_color(menu_width - 16 - sw, y + 1, sizebuf, 0x40, 0x80, 0x90);
  }

  menu_dirty = 1;
}


/* ---- generic list chooser ----
 * Draws a titled list with a cursor; Up/Down, PgUp/PgDn, Enter selects,
 * Esc returns -1. Blocks like the other panels. */
int menu_choose_list(const char *title, const char **items, int count, int initial) {
  SDL_Event ev;
  int cursor = (initial >= 0 && initial < count) ? initial : 0;
  int top = 0;
  int result = -2;
  int redraw = 1;
  int rows;

  if (count <= 0) {
    menu_draw_message("Nothing to show");
    menu_show();
    gfx_vbl();
    return -1;
  }
  rows = (menu_height - 90) / 16;
  if (rows < 4) rows = 4;

  while (result == -2) {
    if (redraw) {
      int lx = 30, ty = 30, i;
      Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);

      if (cursor < top) top = cursor;
      if (cursor >= top + rows) top = cursor - rows + 1;

      SDL_FillRect(menu_surface, NULL, solidbg);
      menu_draw_borderbox(10, 10, menu_width - 11, menu_height - 11);
      font_set_font(menu_font[1]);
      font_draw_string_color(lx, ty, "[ ", 0x00, 0xee, 0xff);
      font_draw_string_color(lx + 20, ty, title, 0xff, 0x40, 0x80);
      font_draw_string_color(lx + 20 + (int)strlen(title) * 10, ty, " ]", 0x00, 0xee, 0xff);
      font_set_font(menu_font[0]);
      for (i = 0; i < rows && top + i < count; i++) {
        int y = ty + 32 + i * 16;
        char line[96];
        snprintf(line, sizeof(line), "%c %.*s", top + i == cursor ? '>' : ' ',
                 (menu_width - lx - 40) / 10, items[top + i]);
        if (top + i == cursor) {
          font_draw_string_color(lx, y, line, 0xff, 0xff, 0xff);
        } else {
          font_draw_string_color(lx, y, line, 0x00, 0xff, 0x66);
        }
      }
      font_draw_string_color(lx, menu_height - 30, "Up/Down move, Enter selects, Esc goes back", 0x60, 0x80, 0xff);
      menu_dirty = SDL_TRUE;
      menu_show();
      gfx_vbl();
      redraw = 0;
    }
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN) {
        switch (ev.key.keysym.sym) {
        case SDLK_ESCAPE: case SDLK_q: result = -1; break;
        case SDLK_RETURN: case SDLK_KP_ENTER: result = cursor; break;
        case SDLK_UP: if (cursor > 0) cursor--; redraw = 1; break;
        case SDLK_DOWN: if (cursor < count - 1) cursor++; redraw = 1; break;
        case SDLK_PAGEUP: cursor -= rows; if (cursor < 0) cursor = 0; redraw = 1; break;
        case SDLK_PAGEDOWN: cursor += rows; if (cursor >= count) cursor = count - 1; redraw = 1; break;
        case SDLK_HOME: cursor = 0; redraw = 1; break;
        case SDLK_END: cursor = count - 1; redraw = 1; break;
        default: break;
        }
      }
    }
    SDL_Delay(20);
    gfx_vbl();
  }
  return result;
}


/* Value styles for an Options row. */
/* One Options row in the shared palette: cyan brackets, white key, light-blue
 * label, dim dot leaders, and a value coloured by style (on=green, off=muted,
 * number=yellow, action=cyan). Same look as the main menu's setting rows. */
static void menu_opt_row(int x, int y, const char *keys, const char *label,
                         const char *value, int vstyle) {
  int klen = (int)strlen(keys);
  int lx2, dotx, vcol = x + 310;
  int vr, vg, vb;

  menu_value_rgb(vstyle, &vr, &vg, &vb);

  font_set_font(menu_font[0]);
  font_draw_string_color(x, y, "[", PAL_BRACKET);
  font_set_font(menu_font[1]);
  font_draw_string_color(x + 10, y, keys, PAL_KEY);
  font_set_font(menu_font[0]);
  font_draw_string_color(x + 10 + klen * 10, y, "]", PAL_BRACKET);
  lx2 = x + 10 + klen * 10 + 20;
  font_draw_string_color(lx2, y, label, PAL_LABEL);
  dotx = lx2 + (int)strlen(label) * 10 + 10;
  while (dotx + 6 <= vcol) { font_draw_string_color(dotx, y, ".", PAL_DOT); dotx += 20; }
  font_draw_string_color(vcol, y, value, vr, vg, vb);
}


/* ---- options panel ----
 * Shows the live values and returns the key the user pressed (lower case)
 * so ui_term.c can apply and persist the change, then calls again. 0 = Esc. */
int menu_options(const char *capture_state) {
  SDL_Event ev;
  int result = 0;
  int redraw = 1;

  while (!result) {
    if (redraw) {
      int lx = 30, ty = 30, line_h = 20, yy;
      char v[64];
      int capoff = (capture_state[0] == 'o' && capture_state[1] == 'f');
      Uint32 solidbg = SDL_MapRGBA(menu_surface->format, 0x0a, 0x0a, 0x1e, SDL_ALPHA_OPAQUE);

      SDL_FillRect(menu_surface, NULL, solidbg);
      menu_draw_borderbox(10, 10, menu_width - 11, menu_height - 11);
      font_set_font(menu_font[1]);
      font_draw_string_color(lx, ty, "[ ", 0x00, 0xee, 0xff);
      font_draw_string_color(lx + 20, ty, "OPTIONS", 0xff, 0x40, 0x80);
      font_draw_string_color(lx + 110, ty, " ]", 0x00, 0xee, 0xff);

      yy = ty + 40;
      menu_opt_row(lx, yy, "S", "Sound effects", cfg_sound ? "on" : "off", cfg_sound ? OPTV_ON : OPTV_OFF); yy += line_h;
      snprintf(v, sizeof(v), "%d/128", cfg_musicvolume);
      menu_opt_row(lx, yy, "+/-", "Music volume", v, OPTV_NUM); yy += line_h;
      snprintf(v, sizeof(v), "%d ms/char", cfg_senddelay);
      menu_opt_row(lx, yy, "D", "Send delay", v, OPTV_NUM); yy += line_h;
      menu_opt_row(lx, yy, "R", "Receive speed", cfg_recvspeed_label(cfg_recvdelay), OPTV_NUM); yy += line_h;
      snprintf(v, sizeof(v), "%dx", cfg_zoom);
      menu_opt_row(lx, yy, "Z", "Zoom", v, OPTV_NUM); yy += line_h;
      menu_opt_row(lx, yy, "L", "Status line", cfg_statusline ? "on" : "off", cfg_statusline ? OPTV_ON : OPTV_OFF); yy += line_h;
      menu_opt_row(lx, yy, "A", "Auto-start ZMODEM", cfg_autozmodem ? "on" : "off", cfg_autozmodem ? OPTV_ON : OPTV_OFF); yy += line_h;
      menu_opt_row(lx, yy, "T", "Transfer log", cfg_transferlog ? "on" : "off", cfg_transferlog ? OPTV_ON : OPTV_OFF); yy += line_h;
      menu_opt_row(lx, yy, "C", "Capture to file", capture_state, capoff ? OPTV_OFF : OPTV_ON); yy += line_h;
      menu_opt_row(lx, yy, "E", "Local echo", cfg_localecho ? "on" : "off", cfg_localecho ? OPTV_ON : OPTV_OFF); yy += line_h;
      menu_opt_row(lx, yy, "8", "Columns", cfg_columns == 80 ? "80" : "40", OPTV_NUM); yy += line_h;
      menu_opt_row(lx, yy, "W", "Window scaling", cfg_smoothscale ? "smooth (fill)" : "crisp (zoom)", OPTV_NUM); yy += line_h;
      menu_opt_row(lx, yy, "M", "Macros", "edit / send", OPTV_ACT); yy += line_h;
      font_set_font(menu_font[0]);
      font_draw_string_color(lx, menu_height - 30, "Press a key to change, Esc to go back", 0x60, 0x80, 0xff);
      menu_dirty = SDL_TRUE;
      menu_show();
      gfx_vbl();
      redraw = 0;
    }
    /* Apply each key in order. A queued Escape must not discard a change. */
    while (!result && SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN) {
        int uc = ev.key.keysym.unicode;
        if ((uc < 32 || uc >= 127) && ev.key.keysym.sym >= 32 && ev.key.keysym.sym < 127)
          uc = ev.key.keysym.sym;
        if (ev.key.keysym.sym == SDLK_ESCAPE) {
          result = -1;
        } else if (ev.key.keysym.sym == SDLK_KP_PLUS || uc == '+' || uc == '=') {
          result = '+';
        } else if (ev.key.keysym.sym == SDLK_KP_MINUS || uc == '-') {
          result = '-';
        } else if (uc >= 'a' && uc <= 'z') {
          result = uc;
        } else if (uc >= 'A' && uc <= 'Z') {
          result = uc + 32;
        } else if (uc == '8' || uc == '4') {
          result = '8';
        }
      }
    }
    SDL_Delay(20);
    gfx_vbl();
  }
  return (result == -1) ? 0 : result;
}
