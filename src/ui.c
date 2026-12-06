#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "gfx.h"
#include "menu.h"
#include "config.h"
#include "keyboard.h"
#include "net.h"
#include "login.h"
#include <ctype.h>
#include "kernal.h"
#include "modem.h"
#include "xfer.h"
#include "macro.h"
#include "clipboard.h"
#include "ui.h"
#include "ansi.h"
#include "paths.h"


int input_maxlen = 256;
int input_width;
int input_offset;
int input_pos;
int input_len;
Focus input_focus;
void (*input_done_call)(char *);
char input_buffer[256];
char input_display_buffer[100];

void inputupdate(void) {
  strncpy(input_display_buffer, input_buffer + input_offset, input_width);
  input_display_buffer[input_width] = 0;
  menu_update_input(input_display_buffer, input_pos);
}


static void (*input_cancel_call)(void) = NULL;

/* Register a callback for the current input prompt being abandoned (ESC or
 * an empty answer). Cleared automatically by the next ui_inputcall(). */
void ui_inputcall_on_cancel(void (*cancelcall)(void)) {
  input_cancel_call = cancelcall;
}

void ui_inputcall(int width, char *title, char *text, void (*donecall)(char *), Focus focus) {
  input_done_call = donecall;
  input_cancel_call = NULL;
  input_focus = focus;
  if (text) {
    strncpy(input_buffer, text, sizeof(input_buffer) - 1);
    input_buffer[sizeof(input_buffer) - 1] = 0;
  } else {
    input_buffer[0] = 0;
  }
  input_width = width;
  if (text) {
    input_pos = input_len = strlen(text);
  } else {
    input_pos = input_len = 0;
  }
  if (input_len >= input_width) {
    input_offset = input_len - input_width + 1;
    input_pos -= input_offset;
  } else {
    input_offset = 0;
  }
  menu_draw_input(title);
  inputupdate();
  menu_show();
  kbd_focus = FOCUS_INPUTCALL;
}


/* Insert one character at the cursor of the input dialog. */
static void input_insert(char c) {
  if (input_len < input_maxlen - 1) {
    ++input_len;
    memmove(input_buffer + input_pos + input_offset + 1,
	    input_buffer + input_pos + input_offset,
	    strlen(input_buffer + input_pos + input_offset) + 1);
    input_buffer[input_pos + input_offset] = c;
    input_buffer[input_len] = 0;

    if (input_pos + input_offset < input_len) {
      if (input_pos < input_width - 1) {
	++input_pos;
      } else if (input_len > input_offset + input_pos) {
	++input_offset;
      }
    }
  }
}


void ui_inputkey(SDL_keysym *keysym) {
  int i;
  char c;

  /* Ctrl+V / Cmd+V: paste the first line of the clipboard, so a host name
   * or address can be pasted into Connect and the bookmark dialogs. */
  if ((keysym->mod & (KMOD_CTRL | KMOD_META)) && keysym->sym == SDLK_v) {
    char line[256];
    int n = clipboard_get_line(line, sizeof(line));
    for (i = 0; i < n; i++) input_insert(line[i]);
    inputupdate();
    return;
  }

  switch (keysym->sym) {

  default:
    if (keysym->unicode >= 32 && keysym->unicode <= 126) {
      c = keysym->unicode;
    } else if (keysym->sym >= 32 && keysym->sym < 127) {
      c = keysym->sym;  /* Fallback: Linux/Windows SDL unicode missing */
    } else {
      break;
    }
    if (input_len < input_maxlen - 1) {
      input_insert(c);
      inputupdate();
    }
    break;

  case SDLK_RIGHT:
    if (input_pos + input_offset < input_len) {
      if (input_pos < input_width - 1) {
	++input_pos;
      } else if (input_len > input_offset + input_pos) {
	++input_offset;
      }
    }
    inputupdate();
    break;

  case SDLK_LEFT:
    if (input_pos > 0) {
      --input_pos;
    } else if (input_offset > 0) {
      --input_offset;
    }
    inputupdate();
    break;

  case SDLK_HOME:
    if (keysym->mod & KMOD_SHIFT) {
      input_pos = input_offset = input_len = 0;
      input_buffer[0] = 0;
    } else {
      if (input_pos || input_offset) {
	input_pos = input_offset = 0;
      }
    }
    inputupdate();
    break;

  case SDLK_RETURN:
  case SDLK_KP_ENTER:
    menu_hide();
    if (input_len) {
      void (*cb)(char *) = input_done_call;
      input_cancel_call = NULL;
      kbd_focus = input_focus;
      cb(input_buffer);
    } else {
      void (*cancel)(void) = input_cancel_call;
      input_cancel_call = NULL;
      kbd_focus = FOCUS_TERM; // maybe
      if (cancel) cancel();
    }
    break;

  case SDLK_ESCAPE:
    {
      void (*cancel)(void) = input_cancel_call;
      input_cancel_call = NULL;
      menu_hide();
      kbd_focus = FOCUS_TERM; // maybe
      if (cancel) cancel();
    }
    break;

  case SDLK_BACKSPACE:
    if (input_pos || input_offset) {
      if (input_pos) {
	--input_pos;
      } else {
	--input_offset;
      }
      i = input_offset + input_pos;
      while (input_buffer[i]) {
	input_buffer[i] = input_buffer[i+1];
	++i;
      }
      --input_len;
      inputupdate();
    }
    break;

  case SDLK_DELETE:
    if (input_pos + input_offset < input_len) {
      i = input_offset + input_pos;
      while (input_buffer[i]) {
	input_buffer[i] = input_buffer[i+1];
	++i;
      }
      --input_len;
      inputupdate();
    }
    break;

  }
}


void ui_display_net_status(int code, char *message) {
  if (code == 1) {
    kbd_focus = FOCUS_TERM;
    menu_hide();
  } else {
    menu_draw_message(message);
    menu_show();
    kbd_focus = FOCUS_REQUESTER;
  }
}


void ui_connect(char *host) {
  char *port;

  if ((port = strchr(input_buffer, ' '))) {
    *port++ = 0;
    cfg_port = strtol(port, (char **)NULL, 10);
    if (cfg_port <= 0 || cfg_port > 65535) {
      ui_display_net_status(2, "Illegal port number");
      return;
    }
  } else {
    cfg_port = 23;
  }
  cfg_sethost(input_buffer);
  ffd2(147);  /* clear screen before connecting */
  gfx_vbl();
  modem_connect(cfg_host, cfg_port, &ui_display_net_status);
}


/* Back at the terminal while offline: bring the start screen back, so the
 * window is not left black with no hint after a menu or message closes. */
void ui_show_start_screen(void) {
  if (net_connected()) {
    return;
  }
  if (!gfx_show_startup_art()) {
    char bgpath[1024];
    path_build_asset(bgpath, sizeof(bgpath), cfg_termmode == 1 ? "background_80.bmp" : "background_40.bmp");
    if (cfg_file_exists(bgpath)) {
      gfx_vbl();
      gfx_show_background(bgpath);
    }
  }
}

void ui_menukey(SDL_keysym *keysym) {
  /* Check unicode for ? (help) — works on any keyboard layout */
  if (keysym->unicode == '?') {
    menu_hide();
    kbd_focus = FOCUS_TERM;
    ui_metakey(keysym);
    return;
  }
  switch (keysym->sym) {

  case SDLK_ESCAPE:
    menu_hide();
    kbd_focus = FOCUS_TERM;
    ui_show_start_screen();
    break;

  /* Valid menu keys — hide menu and handle */
  case SDLK_a: case SDLK_b: case SDLK_c: case SDLK_d:
  case SDLK_e: case SDLK_f: case SDLK_g: case SDLK_h: case SDLK_i: case SDLK_j:
  case SDLK_k: case SDLK_l: case SDLK_m: case SDLK_n: case SDLK_o:
  case SDLK_p: case SDLK_q: case SDLK_r: case SDLK_s:
  case SDLK_t: case SDLK_u: case SDLK_v: case SDLK_w: case SDLK_x: case SDLK_y:
  case SDLK_z:
  case SDLK_LALT: case SDLK_RALT:
    menu_hide();
    kbd_focus = FOCUS_TERM;
    gfx_vbl();   /* repaint without the menu first: a screenshot taken from
                  * the menu used to include the menu overlay */
    ui_metakey(keysym);
    break;

  default:
    /* Ignore unknown keys — keep menu visible */
    break;
  }
}


void ui_requestkey(SDL_keysym *keysym) {
  switch (keysym->sym) {

  case SDLK_NUMLOCK: case SDLK_CAPSLOCK: case SDLK_SCROLLOCK:
  case SDLK_RSHIFT: case SDLK_LSHIFT: case SDLK_RCTRL: case SDLK_LCTRL:
  case SDLK_RALT: case SDLK_LALT: case SDLK_RMETA: case SDLK_LMETA:
  case SDLK_LSUPER: case SDLK_RSUPER: case SDLK_MODE: case SDLK_COMPOSE:
    break;   /* a modifier on its own is not "a key" */

  default:
    /* the boxes say "Press any key": any key it is */
    menu_hide();
    kbd_focus = FOCUS_TERM;
    ui_show_start_screen();
    break;
  }
}


static char bm_input[4] = "";
static int bm_input_len = 0;
static int bm_cursor = 0;
static char bm_new_alias[64];
static char bm_new_host[256];
static int bm_edit_index = -1;  /* -1 = adding new, >= 0 = editing */

/* Rewrite all bookmarks to the bookmark file */
static void bm_rewrite_all(void) {
  FILE *cfg;
  char fname[256];
  int i;
  /* Use the same resolved path that bookmark add/load use (honors the
   * bookmarkfile config key) so edit/delete don't silently rewrite a
   * different file than the one bookmarks are read from. */
  cfg_resolve_bookmarkfile(fname, sizeof(fname));
  if ((cfg = fopen(fname, "w")) != NULL) {
    for (i = 0; i < cfg_numbookmarks; i++) {
      if (cfg_bookmark_termmode[i] == 1) {
        fprintf(cfg, "bookmark = %s, %s, %d, ansi\n",
          cfg_bookmark_alias[i], cfg_bookmark_host[i], cfg_bookmark_port[i]);
      } else {
        fprintf(cfg, "bookmark = %s, %s, %d\n",
          cfg_bookmark_alias[i], cfg_bookmark_host[i], cfg_bookmark_port[i]);
      }
    }
    fclose(cfg);
  }
}

/* The bookmark file is "bookmark = alias, host, port[, ansi]": a comma in
 * the alias would split the line on reload and a host may only contain
 * name characters. The editor allows 63 characters but addhost() stores 27,
 * so clamp here and the user sees what will actually be kept. */
static void bm_sanitize_fields(char *alias, size_t aliassz, char *host, size_t hostsz) {
  char *p;
  size_t i, o;

  (void)aliassz;
  for (p = alias; *p; p++) {
    if (*p == ',' || *p == '\r' || *p == '\n') *p = ' ';
  }
  /* trim */
  for (p = alias + strlen(alias); p > alias && p[-1] == ' '; p--) p[-1] = 0;
  if (strlen(alias) > 27) alias[27] = 0;
  for (i = 0, o = 0; host[i] && o + 1 < hostsz; i++) {
    unsigned char c = (unsigned char)host[i];
    if (isalnum(c) || c == '.' || c == '-' || c == ':' || c == '_') {
      host[o++] = (char)c;
    }
  }
  host[o] = 0;
}

/* Connect to bookmark b: shared by Enter and the 0-9 quick-dial keys so
 * both honour the bookmark's terminal mode and set the window title. */
static void bm_connect(int b) {
  menu_hide();
  kbd_focus = FOCUS_TERM;
  cfg_sethost(cfg_bookmark_host[b]);
  cfg_port = cfg_bookmark_port[b];
  snprintf(cfg_connect_name, 128, "%s", cfg_bookmark_alias[b] ? cfg_bookmark_alias[b] : "");
  if (cfg_bookmark_termmode[b] == 1) {
    enter_ansi_mode();
  } else if (cfg_termmode == 1) {
    enter_petscii_mode();  /* switch back if was in ANSI */
  }
  {
    char dbg[256];
    snprintf(dbg, sizeof(dbg), "Attempting to connect to: %s on port: %d\n", cfg_bookmark_host[b], cfg_bookmark_port[b]);
    cfg_debug(dbg);
  }
  ffd2(147);  /* clear screen */
  gfx_vbl();
  if (modem_connect(cfg_bookmark_host[b], cfg_bookmark_port[b], &ui_display_net_status) == 0) {
    login_start(cfg_bookmark_host[b], cfg_bookmark_port[b]);   /* per-bookmark auto-login, if any */
  }
}

static void bm_delete(int index) {
  int i;
  if (index < 0 || index >= cfg_numbookmarks) return;
  /* Free the strings */
  if (cfg_bookmark_alias[index]) free(cfg_bookmark_alias[index]);
  if (cfg_bookmark_host[index]) free(cfg_bookmark_host[index]);
  /* Shift remaining entries down */
  for (i = index; i < cfg_numbookmarks - 1; i++) {
    cfg_bookmark_alias[i] = cfg_bookmark_alias[i + 1];
    cfg_bookmark_host[i] = cfg_bookmark_host[i + 1];
    cfg_bookmark_port[i] = cfg_bookmark_port[i + 1];
    cfg_bookmark_termmode[i] = cfg_bookmark_termmode[i + 1];   /* keep ANSI flags aligned */
  }
  cfg_bookmark_alias[cfg_numbookmarks - 1] = NULL;
  cfg_bookmark_host[cfg_numbookmarks - 1] = NULL;
  cfg_bookmark_port[cfg_numbookmarks - 1] = 0;
  cfg_bookmark_termmode[cfg_numbookmarks - 1] = 0;
  cfg_numbookmarks--;
  bm_rewrite_all();
}

void bm_add_port(char *portstr) {
  int port = atoi(portstr);
  if (port <= 0 || port > 65535) port = 6400;
  if (bm_edit_index >= 0 && bm_edit_index < cfg_numbookmarks) {
    /* Editing existing bookmark */
    if (cfg_bookmark_alias[bm_edit_index]) free(cfg_bookmark_alias[bm_edit_index]);
    if (cfg_bookmark_host[bm_edit_index]) free(cfg_bookmark_host[bm_edit_index]);
    if (addhost(bm_edit_index, bm_new_alias, bm_new_host, port)) {
      bm_rewrite_all();
      bm_edit_index = -1;
      menu_draw_message("Bookmark updated!");
    } else {
      menu_draw_message("Out of memory!");
    }
  } else if (cfg_numbookmarks < 40) {
    if (addhost(cfg_numbookmarks, bm_new_alias, bm_new_host, port)) {
      ++cfg_numbookmarks;
      cfg_save_bookmark(bm_new_alias, bm_new_host, port);
      menu_draw_message("Bookmark added!");
    } else {
      menu_draw_message("Out of memory!");
    }
  } else {
    menu_draw_message("Bookmark list full!");
  }
  menu_show();
  gfx_vbl();
  kbd_focus = FOCUS_REQUESTER;
}

void bm_add_host(char *host) {
  snprintf(bm_new_host, sizeof(bm_new_host), "%s", host);
  ui_inputcall(6, "Port:", "6400", &bm_add_port, FOCUS_REQUESTER);
}

void bm_add_alias(char *alias) {
  snprintf(bm_new_alias, sizeof(bm_new_alias), "%s", alias);
  ui_inputcall(30, "Hostname:", "", &bm_add_host, FOCUS_REQUESTER);
}

void ui_bookmarkkey(SDL_keysym *keysym) {
  int b;
  int max_bm = cfg_numbookmarks > 0 ? cfg_numbookmarks : 1;

  switch (keysym->sym) {

  case SDLK_ESCAPE:
  case SDLK_q:
    bm_input_len = 0;
    bm_input[0] = 0;
    menu_hide();
    kbd_focus = FOCUS_TERM;
    ui_show_start_screen();
    break;

  case SDLK_UP:
    if (bm_cursor > 0) {
      bm_cursor--;
      menu_draw_bookmarks_sel(bm_cursor);
      menu_show();
    }
    break;

  case SDLK_DOWN:
    if (bm_cursor < max_bm - 1) {
      bm_cursor++;
      menu_draw_bookmarks_sel(bm_cursor);
      menu_show();
    }
    break;

  case SDLK_LEFT:
    if (bm_cursor >= 20) {
      bm_cursor -= 20;
      menu_draw_bookmarks_sel(bm_cursor);
      menu_show();
    }
    break;

  case SDLK_RIGHT:
    if (bm_cursor + 20 < max_bm) {
      bm_cursor += 20;
      menu_draw_bookmarks_sel(bm_cursor);
      menu_show();
    }
    break;

  case SDLK_BACKSPACE:
  case SDLK_DELETE:
    if (bm_input_len > 0) {
      bm_input[--bm_input_len] = 0;
    }
    break;

  case SDLK_RETURN:
  case SDLK_KP_ENTER:
    if (bm_input_len > 0) {
      b = atoi(bm_input);
    } else {
      b = bm_cursor;
    }
    bm_input_len = 0;
    bm_input[0] = 0;
    if (b >= 0 && b < cfg_numbookmarks) {
      bm_connect(b);
    } else {
      menu_hide();
      kbd_focus = FOCUS_TERM;
    }
    break;

  case SDLK_a:
    /* Add new bookmark — use multi-field editor */
    {
      char nm[64] = "", ht[256] = "", pt[8] = "6400";
      int bm_mode = 0;
      if (menu_edit_bookmark(nm, sizeof(nm), ht, sizeof(ht), pt, sizeof(pt), &bm_mode)) {
        int port = atoi(pt);
        bm_sanitize_fields(nm, sizeof(nm), ht, sizeof(ht));
        /* say why nothing was added instead of dropping the entry */
        if (!nm[0] || !ht[0]) {
          menu_draw_message_timed("Not added: name and host are required", 2500);
        } else if (port <= 0 || port > 65535) {
          menu_draw_message_timed("Not added: port must be 1-65535", 2500);
        } else if (cfg_numbookmarks >= 40) {
          menu_draw_message_timed("Not added: the bookmark list is full (40)", 2500);
        } else if (addhost(cfg_numbookmarks, nm, ht, port)) {
          cfg_bookmark_termmode[cfg_numbookmarks] = bm_mode;
          ++cfg_numbookmarks;
          /* the mode chosen in the editor, not the mode the terminal is in */
          cfg_append_bookmark(nm, ht, port, bm_mode == 1);
        }
      }
      menu_draw_bookmarks_sel(bm_cursor);
      menu_show();
    }
    break;

  case SDLK_e:
    /* Edit highlighted bookmark — multi-field editor */
    if (bm_cursor >= 0 && bm_cursor < cfg_numbookmarks) {
      char nm[64], ht[256], pt[8];
      int bm_mode = cfg_bookmark_termmode[bm_cursor];
      snprintf(nm, sizeof(nm), "%s", cfg_bookmark_alias[bm_cursor]);
      snprintf(ht, sizeof(ht), "%s", cfg_bookmark_host[bm_cursor]);
      snprintf(pt, sizeof(pt), "%d", cfg_bookmark_port[bm_cursor]);
      if (menu_edit_bookmark(nm, sizeof(nm), ht, sizeof(ht), pt, sizeof(pt), &bm_mode)) {
        int port = atoi(pt);
        int old_port = cfg_bookmark_port[bm_cursor];
        bm_sanitize_fields(nm, sizeof(nm), ht, sizeof(ht));
        /* replace the strings only once the new ones exist, so an
         * allocation failure can't leave a NULL slot for bm_rewrite_all() */
        char *old_alias = cfg_bookmark_alias[bm_cursor];
        char *old_host = cfg_bookmark_host[bm_cursor];
        if (!nm[0] || !ht[0]) {
          /* an empty field wrote a line that reloads as a different board */
          menu_draw_message_timed("Not changed: name and host are required", 2500);
        } else if (port <= 0 || port > 65535) {
          menu_draw_message_timed("Not changed: port must be 1-65535", 2500);
        } else if (addhost(bm_cursor, nm, ht, port)) {
          cfg_bookmark_termmode[bm_cursor] = bm_mode;
          /* notes and the login script are filed under host:port; take them
           * along when either changes, or they are orphaned */
          if (port != old_port || strcmp(old_host, cfg_bookmark_host[bm_cursor]) != 0) {
            char *note = strdup(cfg_get_bookmark_note(old_host, old_port));
            if (note != NULL && note[0]) {
              cfg_set_bookmark_note(cfg_bookmark_host[bm_cursor], port, note);
              cfg_set_bookmark_note(old_host, old_port, "");
            }
            free(note);
          }
          free(old_alias);
          free(old_host);
          bm_rewrite_all();
        } else {
          cfg_bookmark_alias[bm_cursor] = old_alias;
          cfg_bookmark_host[bm_cursor] = old_host;
          menu_draw_message("Out of memory!");
        }
      }
      menu_draw_bookmarks_sel(bm_cursor);
      menu_show();
    }
    break;

  case SDLK_n:
    /* Show notes for highlighted bookmark */
    if (bm_cursor >= 0 && bm_cursor < cfg_numbookmarks) {
      menu_show_bookmark_info(cfg_bookmark_alias[bm_cursor],
                              cfg_bookmark_host[bm_cursor],
                              cfg_bookmark_port[bm_cursor]);
      menu_draw_bookmarks_sel(bm_cursor);
      menu_show();
    }
    break;

  case SDLK_d:
    /* Delete highlighted bookmark — with confirmation */
    if (bm_cursor >= 0 && bm_cursor < cfg_numbookmarks) {
      char confirm_msg[128];
      snprintf(confirm_msg, sizeof(confirm_msg), "Delete \"%s\"? (Y/N)",
        cfg_bookmark_alias[bm_cursor]);
      menu_draw_message(confirm_msg);
      menu_show();
      gfx_vbl();
      /* Wait for Y or N */
      {
        SDL_Event cev;
        int answered = 0;
        while (!answered) {
          while (SDL_PollEvent(&cev)) {
            if (cev.type == SDL_QUIT) exit(0);
            if (cev.type == SDL_KEYDOWN) {
              if (cev.key.keysym.sym == SDLK_y) {
                bm_delete(bm_cursor);
                if (bm_cursor >= cfg_numbookmarks && cfg_numbookmarks > 0)
                  bm_cursor = cfg_numbookmarks - 1;
                answered = 1;
              } else if (cev.key.keysym.sym == SDLK_n || cev.key.keysym.sym == SDLK_ESCAPE ||
                         cev.key.keysym.sym == SDLK_RETURN) {
                answered = 1;  /* a real "no"; modifiers and stray keys are ignored */
              }
            }
          }
          SDL_Delay(20);
        }
      }
      menu_draw_bookmarks_sel(bm_cursor);
      menu_show();
    }
    break;

  case SDLK_PLUS:
  case SDLK_EQUALS:  /* + is shift+= on many keyboards */
    /* Add current connection as bookmark */
    if (cfg_host && net_connected()) {
      if (cfg_numbookmarks < 40) {
        if (addhost(cfg_numbookmarks, cfg_host, cfg_host, cfg_port)) {
          ++cfg_numbookmarks;
          cfg_save_bookmark(cfg_host, cfg_host, cfg_port);
          menu_draw_message("Current BBS added to bookmarks!");
        } else {
          menu_draw_message("Out of memory!");
        }
      } else {
        menu_draw_message("Bookmark list full!");
      }
      menu_show();
      gfx_vbl();
      kbd_focus = FOCUS_REQUESTER;
    } else {
      menu_draw_message("Not connected to any BBS");
      menu_show();
      gfx_vbl();
      kbd_focus = FOCUS_REQUESTER;
    }
    break;

  default:
    /* 0-9: instant connect to bookmark 0-9 */
    if (keysym->unicode >= '0' && keysym->unicode <= '9') {
      b = keysym->unicode - '0';
      bm_cursor = b;
      if (b < cfg_numbookmarks) {
        bm_connect(b);   /* same path as Enter: honours the bookmark's ANSI flag */
      } else {
        /* No bookmark at this slot — just move cursor */
        menu_draw_bookmarks_sel(bm_cursor);
        menu_show();
      }
    }
    break;
  }
}


/* Scrollback moves half a screen per key press (it used to move a single
 * line) and stops at the oldest row that was actually written. */
#define SCROLLBACK_STEP 12

void ui_pageup(void) {
  int oldest = gfx_maxoffset - gfx_history_rows * cfg_columns;
  int target = gfx_offset - SCROLLBACK_STEP * cfg_columns;
  if (oldest < 0) oldest = 0;
  if (target < oldest) target = oldest;
  if (target != gfx_offset) {
    gfx_set_offset(target);
  }
}


void ui_pagedown(void) {
  int target = gfx_offset + SCROLLBACK_STEP * cfg_columns;
  if (target > gfx_maxoffset) target = gfx_maxoffset;
  if (target != gfx_offset) {
    gfx_set_offset(target);
  }
}


/* ---- Terminal mode switching ---- */

void enter_ansi_mode(void) {
  cfg_termmode = 1;
  cfg_save_setting("termmode", "ansi");
  gfx_set_columns(80);
  ansi_init();
  net_send_naws();   /* tell a Telnet board about the new size */
}

void enter_petscii_mode(void) {
  cfg_termmode = 0;
  cfg_save_setting("termmode", "petscii");
  gfx_set_columns(40);
  gfx_setfont(1);
  net_send_naws();
  if (!net_connected()) {
    gfx_show_startup_bg();
  }
}

int ui_get_bookmark_cursor(void) {
  return bm_cursor;
}

void ui_init(void) {
  kbd_add_focus(FOCUS_MENU, &ui_menukey);
  kbd_add_focus(FOCUS_INPUTCALL, &ui_inputkey);
  kbd_add_focus(FOCUS_REQUESTER, &ui_requestkey);
  kbd_add_focus(FOCUS_BOOKMARKS, &ui_bookmarkkey);
  ui_local_init();
}
