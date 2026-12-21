#include <SDL.h>
#define GFX_WIDTH 320
#define GFX_HEIGHT 200
#define GFX_HISTORY_LIMIT 20000
void gfx_set_top_provider(int (*provider)(void));
int gfx_terminal_top(void);
void gfx_scroll_view(int rows);
/* Newest nonempty rows first, with their distance from the live top. */
typedef struct {
  char text[81];
  int back;
} GfxTextRow;
int gfx_history_snapshot(GfxTextRow *out, int capacity);

extern unsigned char *gfx_0400;
extern unsigned char *gfx_d800;
extern signed int gfx_cursx, gfx_cursy;
extern int gfx_offset, gfx_maxoffset;
extern int gfx_history_rows;
extern int gfx_cursdirection;


int gfx_init(int fullscreen, char *appname);
const SDL_Surface *gfx_petscii_rom(void);
void gfx_setfont(int f);
void gfx_toggle_font(void);
int gfx_get_font(void);
void gfx_bgcolor(int c);
void gfx_fgcolor(int c);
int gfx_get_fgcolor(void);
void gfx_set_cell_bg(int c);
void gfx_draw_char(int c);
void gfx_clear_line(int line, int color);
void gfx_copy_line(unsigned char *line, unsigned char *color, int y);
void gfx_scroll_line(int srcline, int dstline);
void gfx_cls(void);
void gfx_scrollup(void);
void gfx_vbl(void);
int gfx_getkey(unsigned char *shift, unsigned char *ctrl, unsigned char *alt);
void gfx_setcursxy(int x, int y);
void gfx_cursor_show(int show);   /* 0 hides the blinking cursor, 1 shows it */
void gfx_set_zoom(int zoom);     /* runtime zoom change (re-creates the window) */
int gfx_max_zoom(void);          /* largest zoom whose window fits the desktop */
void gfx_handle_resize(int w, int h);   /* SDL_VIDEORESIZE: snap to the nearest zoom */
void gfx_force_redraw(void);     /* re-present the whole surface (expose/focus regain) */
void gfx_status_enable(int on);   /* call before gfx_init(): adds a status row under the screen */
int gfx_status_enabled(void);
void gfx_status_refresh(void);
void gfx_status_set(const char *text, unsigned char fg, unsigned char bg);
int gfx_screen_to_text(char *out, size_t outsz);
#define gfx_setcursx(X) gfx_setcursxy((X), gfx_cursy)
void gfx_cursleft(void);
void gfx_cursright(void);
void gfx_cursup(void);
void gfx_cursdown(void);
void gfx_cursadvance(void);
void gfx_togglerev(void);
void gfx_updatecolor(void);
void gfx_delete(void);
void gfx_insert(void);
void gfx_conv_screen_to_pet(unsigned char *chars, unsigned char *colors, unsigned char *petsciibuf, int *lastcolor, int *reverse, int addcr, int width);
void gfx_savescreen(char *filename);
extern int gfx_savescreen_failed;
void gfx_set_title(const char *title);
void gfx_toggle_fullscreen(void);
void gfx_reload_charset(void);
void gfx_set_columns(int cols);
int gfx_select_tab(int slot, int fresh, int cols, int profile);
void gfx_set_offset(int offset);
void gfx_copy_rect(int rect_x, int rect_y, int rect_w, int rect_h, unsigned char *rect_0400, unsigned char *rect_d800);
void gfx_clear_rect(int rect_x, int rect_y, int rect_w, int rect_h);
void gfx_paste_rect(int rect_x, int rect_y, int rect_w, int rect_h, unsigned char *rect_0400, unsigned char *rect_d800);
int gfx_save_screenshot(const char *filename);
void gfx_crt_shutdown(void);
void gfx_show_startup_bg(void);
int gfx_show_startup_art(void);
void gfx_show_background(const char *bmpfile);

/* ---- ANSI terminal helpers (appended; used by ansi.c) ---- */
extern unsigned char *gfx_bg;   /* per-cell background plane, parallel to gfx_0400/gfx_d800 */
void gfx_fill_cells(int x, int y, int count, int fg, int bg);
void gfx_scroll_region(int top, int bottom, int n, int fg, int bg);
void gfx_insert_cells(int x, int y, int n, int fg, int bg);
void gfx_delete_cells(int x, int y, int n, int fg, int bg);

/* Optional application chrome, kept outside the 25-row terminal grid. */
void gfx_set_status_renderer(void (*renderer)(SDL_Surface *, int, int, int), int rows);
int gfx_has_status_renderer(void);
