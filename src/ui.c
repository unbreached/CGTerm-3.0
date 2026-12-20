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
  input_width = width < 1 ? 1 : width >= (int)sizeof(input_display_buffer) ? (int)sizeof(input_display_buffer) - 1 : width;
  if (text) {
    input_pos = input_len = strlen(input_buffer);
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
  char address[256], *port;
  int number = !strncmp(host, "tls://", 6) ? 992 : 23;
  snprintf(address, sizeof(address), "%s", host);
  if ((port = strchr(address, ' '))) {
    *port++ = 0;
    while (*port == ' ') port++;
    number = cfg_parse_port(port);
  }
  if (!cfg_valid_host(address) || !number) {
    ui_display_net_status(2, "Invalid host or port");
    return;
  }
  cfg_sethost(address);
  cfg_port = number;
  cfg_connect_name[0] = 0;
  ffd2(147);  /* clear screen before connecting */
  gfx_vbl();
  modem_connect(cfg_host, cfg_port, &ui_display_net_status);
}


/* Back at the terminal while offline: bring the start screen back, so the
 * window is not left black with no hint after a menu or message closes. */
void ui_show_start_screen(void) {
  if (gfx_has_status_renderer()) return;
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

static void bm_rewrite_all(void) {
  if (!cfg_write_bookmarks())
    menu_draw_message_timed("Bookmarks changed in memory only. Save failed.", 2500);
}

/* The bookmark file is "bookmark = alias, host, port[, ansi]": a comma in
 * the alias would split the line on reload and a host may only contain
 * name characters. The editor allows 63 characters but addhost() stores 27,
 * so clamp here and the user sees what will actually be kept. */
static void bm_sanitize_fields(char *alias, size_t aliassz, char *host, size_t hostsz) {
  char *p;
  (void)hostsz;
  (void)aliassz;
  for (p = alias; *p; p++) {
    if (*p == ',' || *p == '\r' || *p == '\n') *p = ' ';
  }
  /* trim */
  for (p = alias + strlen(alias); p > alias && p[-1] == ' '; p--) p[-1] = 0;
  if (strlen(alias) > 27) alias[27] = 0;
  if (!cfg_valid_host(host)) host[0] = 0;
}

int ui_allow_login(void) {
  return net_connected() && (net_is_tls() ||
         menu_confirm(cfg_language == 1 ? "Okrypterat. Skicka sparad inloggning? (Y/N)" :
                      cfg_language == 2 ? "Unverschluesselt. Login senden? (Y/N)" :
                                          "Unencrypted connection. Send saved login? (Y/N)"));
}

void ui_login_warning(void) {
  menu_draw_message_timed("Saved login unavailable. Check OS keyring (Auto-login).", 3500);
}

static int last_address(int index) {
  for (int i = 0; i < cfg_numbookmarks; i++)
    if (i != index && cfg_bookmark_port[i] == cfg_bookmark_port[index] &&
        !strcmp(cfg_bookmark_host[i], cfg_bookmark_host[index])) return 0;
  return 1;
}

/* Connect to bookmark b: shared by Enter and the 0-9 quick-dial keys so
 * both honour the bookmark's terminal mode and set the window title. */
static void bm_connect(int b) {
  menu_hide();
  kbd_focus = FOCUS_TERM;
  cfg_sethost(cfg_bookmark_host[b]);
  cfg_port = cfg_bookmark_port[b];
  snprintf(cfg_connect_name, 128, "%s", cfg_bookmark_alias[b] ? cfg_bookmark_alias[b] : "");
  if (profile_ansi(cfg_bookmark_termmode[b])) {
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
  if (last_address(index) && !cfg_forget_login(cfg_bookmark_host[index], cfg_bookmark_port[index])) {
    menu_draw_message_timed("Cannot remove login. Bookmark retained.", 2800);
    return;
  }
  /* Free the strings */
  if (cfg_bookmark_alias[index]) free(cfg_bookmark_alias[index]);
  if (cfg_bookmark_host[index]) free(cfg_bookmark_host[index]);
  /* Shift remaining entries down */
  for (i = index; i < cfg_numbookmarks - 1; i++) {
    cfg_bookmark_alias[i] = cfg_bookmark_alias[i + 1];
    cfg_bookmark_host[i] = cfg_bookmark_host[i + 1];
    cfg_bookmark_port[i] = cfg_bookmark_port[i + 1];
    cfg_favorite[i]=cfg_favorite[i+1];
    cfg_bookmark_termmode[i] = cfg_bookmark_termmode[i + 1];   /* keep ANSI flags aligned */
  }
  cfg_bookmark_alias[cfg_numbookmarks - 1] = NULL;
  cfg_bookmark_host[cfg_numbookmarks - 1] = NULL;
  cfg_bookmark_port[cfg_numbookmarks - 1] = 0;
  cfg_bookmark_termmode[cfg_numbookmarks - 1] = cfg_favorite[cfg_numbookmarks-1] = 0;
  cfg_numbookmarks--;
  bm_rewrite_all();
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
        int port = cfg_parse_port(pt);
        bm_sanitize_fields(nm, sizeof(nm), ht, sizeof(ht));
        /* say why nothing was added instead of dropping the entry */
        if (!nm[0] || !ht[0]) {
          menu_draw_message_timed("Not added: name and host are required", 2500);
        } else if (port <= 0 || port > 65535) {
          menu_draw_message_timed("Not added: port must be 1-65535", 2500);
        } else if (cfg_numbookmarks >= BOOKMARK_LIMIT) {
          menu_draw_message_timed("Not added: the bookmark list is full", 2500);
        } else if (addhost(cfg_numbookmarks, nm, ht, port)) {
          cfg_bookmark_termmode[cfg_numbookmarks] = bm_mode;
          ++cfg_numbookmarks;
          /* the mode chosen in the editor, not the mode the terminal is in */
          if (!cfg_append_bookmark(nm, ht, port, bm_mode == 1))
            menu_draw_message_timed("Board added in memory only. Save failed.", 2500);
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
        int port = cfg_parse_port(pt);
        int old_port = cfg_bookmark_port[bm_cursor];
        bm_sanitize_fields(nm, sizeof(nm), ht, sizeof(ht));
        /* replace the strings only once the new ones exist, so an
         * allocation failure can't leave a NULL slot for bm_rewrite_all() */
        char *old_alias = cfg_bookmark_alias[bm_cursor];
        char *old_host = cfg_bookmark_host[bm_cursor];
        int moved = port != old_port || strcmp(old_host, ht);
        int last = moved && last_address(bm_cursor);
        int forget = last && cfg_login_state(old_host, old_port) != LOGIN_NONE;
        if (!nm[0] || !ht[0]) {
          /* an empty field wrote a line that reloads as a different board */
          menu_draw_message_timed("Not changed: name and host are required", 2500);
        } else if (port <= 0 || port > 65535) {
          menu_draw_message_timed("Not changed: port must be 1-65535", 2500);
        } else if (forget && !menu_confirm("Changing the address forgets its login. Proceed? (Y/N)")) {
          /* Keep the original bookmark. */
        } else if (addhost(bm_cursor, nm, ht, port)) {
          if (forget && !cfg_forget_login(old_host, old_port)) {
            free(cfg_bookmark_alias[bm_cursor]);
            free(cfg_bookmark_host[bm_cursor]);
            cfg_bookmark_alias[bm_cursor] = old_alias;
            cfg_bookmark_host[bm_cursor] = old_host;
            cfg_bookmark_port[bm_cursor] = old_port;
            menu_draw_message_timed("Cannot remove login. Address unchanged.", 2800);
            menu_draw_bookmarks_sel(bm_cursor);
            menu_show();
            break;
          }
          cfg_bookmark_termmode[bm_cursor] = bm_mode;
          /* An address change must not send a login script to a new board
           * or overwrite credentials already stored for the new endpoint. */
          if (last) {
            char *note = strdup(cfg_get_bookmark_note(old_host, old_port));
            if (note && note[0]) {
              if (cfg_login_state(ht, port) != LOGIN_NONE ||
                  cfg_get_bookmark_note(ht, port)[0] ||
                  !cfg_set_bookmark_note(ht, port, note)) {
                menu_draw_message_timed("Notes kept at the original address.", 2300);
              } else {
                cfg_set_bookmark_note(old_host, old_port, "");
              }
            }
            free(note);
          }
          free(old_alias);
          free(old_host);
          bm_rewrite_all();
        } else {
          cfg_bookmark_alias[bm_cursor] = old_alias;
          cfg_bookmark_host[bm_cursor] = old_host;
          cfg_bookmark_port[bm_cursor] = old_port;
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
      int forget = last_address(bm_cursor) &&
          cfg_login_state(cfg_bookmark_host[bm_cursor], cfg_bookmark_port[bm_cursor]) != LOGIN_NONE;
      snprintf(confirm_msg, sizeof confirm_msg, "Delete %.23s%s? (Y/N)",
               cfg_bookmark_alias[bm_cursor], forget ? " and its login" : "");
      if (menu_confirm(confirm_msg)) {
        bm_delete(bm_cursor);
        if (bm_cursor >= cfg_numbookmarks && cfg_numbookmarks > 0) bm_cursor = cfg_numbookmarks - 1;
      }
      menu_draw_bookmarks_sel(bm_cursor);
      menu_show();
    }
    break;

  case SDLK_PLUS:
  case SDLK_EQUALS:  /* + is shift+= on many keyboards */
    /* Add current connection as bookmark */
    if (cfg_host && net_connected()) {
      if (cfg_numbookmarks < BOOKMARK_LIMIT) {
        if (addhost(cfg_numbookmarks, cfg_host, cfg_host, cfg_port)) {
          cfg_bookmark_termmode[cfg_numbookmarks++] = cfg_termmode;
          menu_draw_message(cfg_append_bookmark(cfg_host, cfg_host, cfg_port, cfg_termmode)
            ? "Current BBS added to bookmarks!" : "Added in memory only. Save failed.");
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

void ui_pageup(void) { gfx_scroll_view(-SCROLLBACK_STEP); }
void ui_pagedown(void) { gfx_scroll_view(SCROLLBACK_STEP); }

void enter_ansi_mode(void) {
  cfg_display = DOS_ANSI;
  cfg_rows = 25;
  cfg_termmode = 1;
  cfg_save_setting("termmode", "ansi");
  gfx_set_columns(80);
  ansi_init();
  net_send_naws();   /* tell a Telnet board about the new size */
}

void enter_petscii_mode(void) {
  cfg_display = C64_ROM;
  cfg_rows = 25;
  cfg_termmode = 0;
  cfg_save_setting("termmode", "petscii");
  gfx_set_columns(40);
  gfx_setfont(1);
  net_send_naws();
  if (!net_connected() && !gfx_has_status_renderer()) {
    gfx_show_startup_bg();
  }
}

void ui_select_bookmark(int index) {
  if (index >= 0 && index < cfg_numbookmarks) bm_cursor = index;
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
