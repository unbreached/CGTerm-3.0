/* Signal, the alternative CGTerm desktop. The old Orbit entry points remain
 * so classic, Workspace and Signal can be built from the same source tree. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "config.h"
#include "paths.h"
#include "gfx.h"
#include "menu.h"
#include "keyboard.h"
#include "ui.h"
#include "net.h"
#include "xfer.h"
#include "modem.h"
#include "vice.h"
#include "radio.h"
#include "login.h"
#include "clipboard.h"
#include "kernal.h"
#include "orbit.h"
#include "board_tabs.h"
#include "releases.h"
#include "replay.h"
#include "signal_forms.h"
#include <dirent.h>
#include "session.h"
#include "signal_draw.h"
#include "macro.h"
#include "timer.h"
#include "dir.h"

int orbit_enabled;
enum { DIRECTORY, HISTORY, SESSION, FILES, SETTINGS, TABS };
enum { ROWS = 7, TOP = 192, ROW = 58, SIDE = 602, WIDTH = 328, BUTTON = 548 };
/* Only Boards reserves a wider preview. Quick dial and other views retain
 * their original column sizes and hit targets. */
enum { CARD_X = 482, CARD_W = 448, LIST_END = CARD_X - 26, FAV_X = LIST_END - 44 };
enum {
  LANGUAGE,
  PROFILE,
  ROM,
  LETTER_CASE,
  TEXT_MACROS,
  TERMINAL_MODE,
  COLUMNS,
  RATE,
  SEND_DELAY,
  LOCAL_ECHO,
  RECONNECT_DELAY,
  CRT_EFFECTS,
  ZOOM,
  FULL_WINDOW,
  SCALE,
  STATUS_LINE,
  TITLE_FONT,
  MENU_FONT,
  DESKTOP_THEME,
  INTRO_FONT,
  SOUND_FX,
  VOLUME,
  SPLASH,
  MODEM_FX,
  AUTO_ZMODEM,
  TRANSFER_LOG,
  UPLOAD_PATH,
  DOWNLOAD_PATH,
  SEQ_PATH,
  SCREEN_PATH,
  VICE_PATH,
  RECOVER_TABS,
  BACKUP_LIBRARY,
  RESTORE_LIBRARY,
  ULTIMATE_ADDRESS,
  PREFERENCES
};
enum { GROUPS = 6 };
static const int group_start[GROUPS + 1] = {LANGUAGE,    TERMINAL_MODE, ZOOM,       INTRO_FONT,
                                            AUTO_ZMODEM, VICE_PATH,     PREFERENCES};
static int group_for(int row) {
  int group = 0;
  while (group + 1 < GROUPS && row >= group_start[group + 1])
    ++group;
  return group;
}
enum {
  DIAL,
  TRANSFER,
  RECONNECT,
  CAPTURE,
  COPY_TEXT,
  SCREENSHOT,
  TEST,
  SEND_MACRO,
  RECORD_MACRO,
  PLAY_MACRO,
  ABORT_PLAY,
  TRANSFER_HISTORY,
  LAST_TABS,
  SCREEN_REPLAY,
  BBS_RADIO,
  WAR_DIALER,
  START_ART,
  HELP_VIEW,
  ABOUT_APP,
  APP_RELEASES,
  QUIT_APP,
  TOOLCOUNT
};
enum { TOOL_GROUPS = 4 };
static const int tool_start[TOOL_GROUPS + 1] = {DIAL, SEND_MACRO, BBS_RADIO, HELP_VIEW, TOOLCOUNT};
static int tool_group(int item) {
  int n = 0;
  while (n + 1 < TOOL_GROUPS && item >= tool_start[n + 1])
    n++;
  return n;
}
enum {
  NEW_IMAGE,
  BROWSE_DISKS,
  SCENE_LIBRARY,
  UNMOUNT,
  LOAD_SEQ,
  POST_SEQ,
  SAVE_SEQ,
  CHECK_LINK,
  FILECOUNT
};
static const SDLKey file_keys[FILECOUNT] = {SDLK_n, SDLK_b, SDLK_g, SDLK_u,
                                            SDLK_l, SDLK_p, SDLK_s, SDLK_c};
static const SDLKey tool_keys[TOOLCOUNT] = {
    SDLK_d, SDLK_t, SDLK_r,       SDLK_UNKNOWN,  SDLK_x,       SDLK_i,       SDLK_k,
    SDLK_m, SDLK_c, SDLK_v,       SDLK_a,        SDLK_UNKNOWN, SDLK_UNKNOWN, SDLK_UNKNOWN,
    SDLK_b, SDLK_w, SDLK_UNKNOWN, SDLK_QUESTION, SDLK_UNKNOWN, SDLK_UNKNOWN, SDLK_q};
static const int top_tabs[] = {DIRECTORY, SESSION, FILES, SETTINGS};
enum { TOP_TABS = sizeof top_tabs / sizeof top_tabs[0] };
enum { ALL_BOARDS, FAVORITES, FIRST_PLATFORM, CALLS = 6, FILTER_COUNT };
static int category;
static int tab, selected, matches[MAX_BOOKMARKS], count, journey_count, first;
static CfgHistoryEntry journeys[40];
static char query[96], address[264], probe[96];
static int quick, quick_mode, testing, board_details, hovering = -1;
static const char *notice;
static char saved_board[128];
enum { WAIT_ART, OFFER_ART, DONE_ART };
static int offer_state, ink_count;
static unsigned first_ink, last_ink;

void orbit_connection_reset(void) {
  replay_stop(SDL_GetTicks());
  offer_state = WAIT_ART;
  ink_count = 0;
  thumbnail_forget_cache();
  gfx_status_refresh();
}

/* Wait for printable data, then an idle interval or a continuous animation.
 * Never save, pause I/O, or steal ordinary keys while showing the offer. */
void orbit_first_screen(int byte, unsigned now) {
  if (offer_state != WAIT_ART || !net_connected() || !cfg_host || !gfx_status_enabled()) return;
  if (login_active() || clipboard_paste_pending() || macro_play) {
    offer_state = DONE_ART;
    return;
  }
  if (byte >= 0) {
    if ((byte >= 33 && byte <= 126) || byte >= 160) {
      if (!ink_count) first_ink = now;
      if (ink_count < 8) ink_count++;
      last_ink = now;
    }
    return;
  }
  if (ink_count < 8 || kbd_focus != FOCUS_TERM || menu_visible ||
      (now - last_ink < 750 && now - first_ink < 6000))
    return;
  offer_state = DONE_ART;
  if (thumbnail_should_offer(cfg_host, cfg_port)) {
    offer_state = OFFER_ART;
    thumbnail_prompt_seen(cfg_host, cfg_port, 1);
    gfx_status_refresh();
  }
}
static void finish_offer(int later) {
  if (later && offer_state == OFFER_ART) thumbnail_prompt_seen(cfg_host, cfg_port, 0);
  offer_state = DONE_ART;
  gfx_status_refresh();
}

#define T(en, sv, de) (cfg_language == 1 ? (sv) : cfg_language == 2 ? (de) : (en))
#define TXT(x, y, s, n, f, c) label(x, y, s, n, f, c, 960 - (x))
static const char *tab_name(int i) {
  switch (i) {
  case DIRECTORY:
    return T("Boards", "BBS:er", "Boards");
  case HISTORY:
    return T("Recent", "Senaste", "Verlauf");
  case FILES:
    return T("Files", "Filer", "Dateien");
  case SESSION:
    return T("Tools", "Verktyg", "Tools");
  default:
    return T("Settings", "Inställningar", "Einstellungen");
  }
}
static const char *quick_title(void) { return T("Quick dial", "Direktanslut", "Direktwahl"); }
static const char *dial_name(void) {
  return net_connected() ? T("Disconnect", "Koppla från", "Trennen") : quick_title();
}
static const char *capture_name(void) {
  return session_capture_active() ? T("Stop logging", "Stoppa logg", "Log stoppen")
                                  : T("Session log", "Sessionslogg", "Sitzungslog");
}
static const char *tool_name(int i) {
  switch (i) {
  case SCREEN_REPLAY:
    return T("Session replay", "Återuppspelning", "Wiedergabe");
  case TRANSFER_HISTORY:
    return T("Transfer history", "Överföringshistorik", "Transferverlauf");
  case LAST_TABS:
    return T("Resume saved tabs", "Återuppta sparade flikar", "Gespeicherte Tabs öffnen");
  case DIAL:
    return quick_title();
  case TRANSFER:
    return T("Transfer", "Överför", "Transfer");
  case CAPTURE:
    return capture_name();
  case COPY_TEXT:
    return T("Copy text", "Kopiera text", "Text kopieren");
  case WAR_DIALER:
    return "War Dialer";
  case BBS_RADIO:
    return "BBS Radio";
  case TEST:
    return T("Test keyboard", "Testa tangentbord", "Tastatur testen");
  case SEND_MACRO:
    return T("Send text macro", "Skicka textmakro", "Textmakro senden");
  case RECONNECT:
    return T("Reconnect", "Återanslut", "Erneut verbinden");
  case SCREENSHOT:
    return T("Save screenshot", "Spara skärmbild", "Bildschirmfoto speichern");
  case RECORD_MACRO:
    return macro_rec ? T("Stop recording macro", "Stoppa inspelning", "Aufnahme stoppen")
                     : T("Record macro", "Spela in makro", "Makro aufnehmen");
  case PLAY_MACRO:
    return T("Play macro", "Spela upp makro", "Makro abspielen");
  case ABORT_PLAY:
    return T("Stop macro or SEQ", "Stoppa makro eller SEQ", "Makro oder SEQ stoppen");
  case START_ART:
    return T("Classic startup screen", "Klassisk startskärm", "Klassischer Startbildschirm");
  case APP_RELEASES:
    return T("Check for updates", "Sök efter uppdateringar", "Nach Updates suchen");
  case HELP_VIEW:
    return T("Help", "Hjälp", "Hilfe");
  case ABOUT_APP:
    return T("About CGTerm", "Om CGTerm", "Über CGTerm");
  case QUIT_APP:
    return T("Quit CGTerm", "Avsluta CGTerm", "CGTerm beenden");
  default:
    return "";
  }
}
static const char *state(void) {
  return net_connected() ? (net_is_tls() ? "TLS" : T("Plain TCP", "Klartext", "Klartext"))
                         : T("Offline", "Frånkopplad", "Offline");
}
static const char *rom_name(void) {
  return cfg_charset == 1 ? "Svenska" : cfg_charset == 2 ? "Deutsch" : "US / UK";
}
static const char *rate(void) {
  if (!cfg_recvdelay) return T("Unlimited", "Obegränsad", "Unbegrenzt");
  return cfg_recvspeed_label(cfg_recvdelay);
}
static const char *keyfile(void) {
  const char *s = cfg_keyboard ? cfg_keyboard : "default.kbd";
  const char *p;
  for (p = s; *p; p++)
    if (*p == '/' || *p == '\\') s = p + 1;
  return s;
}
static int contains(const char *s, const char *q) {
  if (!s) return 0;
  for (; *s; s++) {
    const char *a = s, *b = q;
    while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
      a++;
      b++;
    }
    if (!*b) return 1;
  }
  return !*q;
}
static int total(void) {
  if (tab == SETTINGS) return PREFERENCES;
  if (tab == SESSION) return TOOLCOUNT;
  if (tab == FILES) return FILECOUNT;
  return count;
}
enum { GALLERY_PAGE = 6 };
static int gallery(void) { return cfg_gallery && !quick && tab < SESSION; }
static void select_row(int i) {
  int n = total();
  selected = !n || i < 0 ? 0 : i >= n ? n - 1 : i;
  if (tab == SESSION) {
    first = tool_start[tool_group(selected)];
    return;
  }
  if (tab == SETTINGS) {
    first = group_start[group_for(selected)];
    return;
  }
  if (gallery()) {
    first = selected / GALLERY_PAGE * GALLERY_PAGE;
    return;
  }
  if (first > selected) first = selected;
  int rows = tab == FILES ? FILECOUNT : ROWS;
  if (first + rows <= selected) first = selected - rows + 1;
  if (first + rows > n) first = n > rows ? n - rows : 0;
}
static void filter(void) {
  int i;
  count = 0;
  if (tab == HISTORY) {
    for (i = 0; i < journey_count; ++i) {
      int b = cfg_find_bookmark(journeys[i].host, journeys[i].port);
      if (contains(journeys[i].host, query) || (b >= 0 && contains(cfg_bookmark_alias[b], query)))
        matches[count++] = i;
    }
  } else {
    for (i = 0; i < cfg_numbookmarks && i < MAX_BOOKMARKS; i++) {
      if (tab == DIRECTORY && category == FAVORITES && !cfg_favorite[i]) continue;
      if (tab == DIRECTORY && category >= FIRST_PLATFORM &&
          profiles[cfg_bookmark_termmode[i]].platform != category - FIRST_PLATFORM)
        continue;
      if (contains(cfg_bookmark_alias[i], query) || contains(cfg_bookmark_host[i], query) ||
          contains(profiles[cfg_bookmark_termmode[i]].name, query) ||
          contains(platform_names[profiles[cfg_bookmark_termmode[i]].platform], query) ||
          contains(profiles[cfg_bookmark_termmode[i]].face, query))
        matches[count++] = i;
    }
  }
  select_row(selected);
}
/* Save stable names, never a translated label, search text or a board address. */
static const char *const category_names[FILTER_COUNT] = {"all",   "favorites", "c64",   "amiga",
                                                         "atari", "pc",        "recent"};
static void save(const char *key, const char *value);
static int default_category(void) {
  for (int i = 0; i < FILTER_COUNT; i++)
    if (!strcmp(cfg_board_tab, category_names[i])) return i;
  for (int i = 0; i < cfg_numbookmarks; i++)
    if (cfg_favorite[i]) return FAVORITES;
  return ALL_BOARDS;
}

/* Recent uses a different data source but belongs to Boards. Keep the
 * directory selection while other views use their own row numbers. */
static int board_first, board_selected;
static void open_view(int view, int filter_id) {
  if (tab < SESSION) {
    board_first = first;
    board_selected = selected;
  }
  if (filter_id != category) board_first = board_selected = 0;
  category = filter_id;
  tab = view == DIRECTORY && category == CALLS ? HISTORY : view;
  quick = testing = 0;
  first = tab < SESSION ? board_first : 0;
  selected = tab < SESSION ? board_selected : 0;
  filter();
}

static void choose_category(int id) {
  if (id < 0 || id >= FILTER_COUNT) return;
  if (cfg_signal_profile && strcmp(cfg_board_tab, category_names[id])) {
    snprintf(cfg_board_tab, sizeof cfg_board_tab, "%s", category_names[id]);
    save("boardtab", cfg_board_tab);
  }
  open_view(DIRECTORY, id);
}

static void switch_tab(int i) {
  if (i == HISTORY)
    choose_category(CALLS);
  else
    open_view(i, category);
}
typedef struct {
  const char *name, *host, *when;
  int port, mode, index;
} Board;

static Board board_at(int row) {
  Board d = {NULL, NULL, NULL, 0, cfg_termmode, -1};
  int i;
  if (row < 0) return d;
  if (tab == DIRECTORY && row < count) {
    d.index = matches[row];
    d.host = cfg_bookmark_host[d.index];
    d.port = cfg_bookmark_port[d.index];
  } else if (tab == HISTORY && row < count) {
    d.host = journeys[matches[row]].host;
    d.port = journeys[matches[row]].port;
    d.index = cfg_find_bookmark(d.host, d.port);
  } else if (tab == SESSION && net_connected()) {
    d.host = cfg_host;
    d.port = cfg_port;
  }
  if (!d.host) return d;
  d.name = d.index >= 0 ? cfg_bookmark_alias[d.index] : d.host;
  if (tab == SESSION && *cfg_connect_name) d.name = cfg_connect_name;
  if (d.index >= 0) d.mode = cfg_bookmark_termmode[d.index];
  for (i = 0; i < journey_count; i++)
    if (journeys[i].port == d.port && !strcmp(journeys[i].host, d.host)) {
      d.when = journeys[i].when;
      break;
    }
  return d;
}

/* Drawing and pointer dispatch share the same rectangles. */
enum {
  NAV = 10,
  EXIT = 20,
  QUICK,
  CLEAR,
  PRIMARY,
  MODE,
  PHOTO,
  ACCOUNT,
  BOARD_NOTES,
  BOARD_DETAILS,
  ROW_ID = 30,
  SHORTCUT = 50,
  DISK_TYPE = 60,
  DISCONNECT_TOOL = 64,
  SHOW_ABOUT,
  ADD_BOARD,
  EDIT_BOARD,

  PLAY_MODEM,
  OPEN_RADIO,
  GALLERY_TOGGLE,
  PALETTE_TARGET,
  OPEN_UPDATES,
  GROUP_TARGET = 75,
  FILTER_TAB = 90,
  FAVORITE_TARGET = 100,
  ESC_ACTION = 110
};
typedef struct {
  int x, y, w, h, id;
} Target;
static Target targets[64];
static int ntargets;
static int target(int x, int y, int w, int h, int id) {
  if (ntargets < (int)(sizeof(targets) / sizeof(*targets)))
    targets[ntargets++] = (Target){x, y, w, h, id};
  return hovering == id;
}
static int hit(int x, int y) {
  int i;
  for (i = ntargets - 1; i >= 0; i--) {
    Target t = targets[i];
    if (x >= t.x && x < t.x + t.w && y >= t.y && y < t.y + t.h) return t.id;
  }
  return -1;
}
static void keycap(int x, int y, const char *s) {
  int w = measure(s, 13, MONO) + 14;
  panel(x, y - 11, w, 23, 2, 0x8881bd, 0x292554);
  TXT(x + 7, y, s, 13, CODE, MINT);
}
/* A user chooses a file or a live screen before anything is written.
 * Only an explicit Save changes the board's picture. */
enum { MANAGE, REVIEW, REMOVING };
enum { CLOSE_PHOTO = 100, TAKE_PHOTO, OPEN_PHOTO, REMOVE_PHOTO, ACCEPT_PHOTO };
static const char *photo_name(void) { return T("Thumbnail", "Miniatyr", "Vorschaubild"); }
static int current_board(Board d) {
  return net_connected() && d.host && cfg_host && !strcmp(d.host, cfg_host) && d.port == cfg_port;
}
/* A destructive choice is never the default. Y only confirms a standalone
 * disconnect. Opening another board defaults to keeping the current call. */
enum { KEEP_CALL, END_CALL, NEW_TAB };
static void call_button(int id, int y, const char *text, int focus) {
  Uint32 fill = id == NEW_TAB ? ACCENT : id == END_CALL ? 0x41272f : SUBTLE;
  Uint32 ink = id == NEW_TAB ? BLACK : id == END_CALL ? RED : INK;
  target(222, y, 516, 44, id);
  panel(222, y, 516, 44, 8, focus == id ? INK : id == END_CALL ? 0x84454c : fill, fill);
  icon(238, y + 12, id == NEW_TAB ? TERMINAL : id == END_CALL ? HANGUP : BACK, ink);
  label(272, y + 22, text, 17, BOLD, ink, 380);
  if (focus == id)
    icon(699, y + 12, ENTER, ink);
  else if (id == KEEP_CALL)
    right(718, y + 22, "Esc", 14, MONO, DIM);
}

static int closing = -1;
static int draw_call(SDL_Surface *back, const Board *to, int focus) {
  SDL_Surface *s = SDL_GetVideoSurface();
  if (!s || !paint_begin(s->w, s->h, 0)) return 0;
  char line[384];
  int y = to ? 143 : 198;
  ntargets = 0;
  scene_backdrop(1);
  paint_backdrop(back);
  panel(192, y, 576, to ? 386 : 276, 16, OUTLINE, PANEL);
  const char *title = to ? T("Connect to another board?", "Anslut till en annan BBS?",
                             "Mit einem anderen Board verbinden?")
                         : T("Disconnect from this board?", "Koppla från denna BBS?",
                             "Verbindung zu diesem Board trennen?");
  label(222, y + 43, title, 24, BOLD, INK, 516);
  rect(223, y + 80, 8, 8, 4, MINT);
  int from = closing < 0 ? tabs_current() : closing;
  label(244, y + 84, tabs_label(from), 18, BOLD, MINT, 494);
  tabs_address(from, line, sizeof line);
  label(244, y + 111, line, 14, MONO, DIM, 494);
  if (to) {
    icon(217, y + 143, ARROW, ACCENT);
    label(244, y + 151, to->name, 18, BOLD, ACCENT, 494);
    snprintf(line, sizeof line, "%s  /  %s:%d", profile_encoding(to->mode), to->host, to->port);
    label(244, y + 177, line, 14, MONO, DIM, 494);
    if (tabs_count() < MAX_BOARD_TABS)
      call_button(NEW_TAB, y + 201, T("Open in new tab", "Öppna i ny flik", "In neuem Tab öffnen"),
                  focus);
    else
      label(222, y + 223,
            T("All four tabs are in use.", "Alla fyra flikar används.", "Alle vier Tabs sind belegt."),
            16, UI, DIM, 516);
  }
  call_button(END_CALL, y + (to ? 257 : 147),
              to ? T("Disconnect and switch", "Koppla från och byt", "Trennen und wechseln")
                 : T("Disconnect", "Koppla från", "Trennen"),
              focus);
  call_button(KEEP_CALL, y + (to ? 313 : 203), T("Cancel", "Avbryt", "Abbrechen"), focus);
  paint_end(s, 0);
  return 1;
}

static int choose_call(const Board *to) {
  SDL_Surface *screen = SDL_GetVideoSurface();
  SDL_Surface *back = screen ? SDL_DisplayFormat(screen) : NULL;
  if (back) SDL_SetAlpha(back, SDL_SRCALPHA, 72);
  int max = to && tabs_count() < MAX_BOARD_TABS ? NEW_TAB : END_CALL;
  int focus = max == NEW_TAB ? NEW_TAB : KEEP_CALL;
  int result = KEEP_CALL;
  SDL_Event ev;
  while (draw_call(back, to, focus) && tabs_wait(&ev)) {
    if (ev.type == SDL_QUIT) {
      SDL_PushEvent(&ev);
      break;
    }
    if (ev.type == SDL_VIDEORESIZE) gfx_handle_resize(ev.resize.w, ev.resize.h);
    if (ev.type == SDL_KEYDOWN) {
      SDL_keysym sym = ev.key.keysym;
      if (sym.sym == SDLK_ESCAPE || sym.sym == SDLK_n) break;
      if (!to && (sym.sym == SDLK_y || (cfg_language && sym.sym == SDLK_j))) {
        result = END_CALL;
        break;
      }
      if (sym.sym == SDLK_RETURN || sym.sym == SDLK_KP_ENTER) {
        result = focus;
        break;
      }
      if (sym.sym == SDLK_UP || (sym.sym == SDLK_TAB && (sym.mod & KMOD_SHIFT)))
        focus = (focus + 1) % (max + 1);
      else if (sym.sym == SDLK_DOWN || sym.sym == SDLK_TAB)
        focus = (focus + max) % (max + 1);
    } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
      screen = SDL_GetVideoSurface();
      if (!screen) break;
      int id = hit(ev.button.x * 960 / screen->w, ev.button.y * 672 / screen->h);
      if (id < 0 || id > max) continue;
      result = id;
      break;
    }
  }
  if (back) SDL_FreeSurface(back);
  hovering = -1;
  gfx_set_offset(gfx_offset);
  gfx_status_refresh();
  return result;
}

static void show_current_board(void) {
  switch_tab(DIRECTORY);
  for (int i = 0; i < count; i++)
    if (current_board(board_at(i))) {
      select_row(i);
      break;
    }
}

static int confirm_hangup(void) {
  if (!net_connected() || choose_call(NULL) != END_CALL) return 0;
  tabs_disconnect();
  show_current_board();
  return 1;
}

static void dialog_button(int id, int x, int w, const char *title, Uint32 fill) {
  int hot = target(x, 579, w, 46, id);
  panel(x, 579, w, 46, 8, hot ? INK : fill == SUBTLE ? EDGE : fill, fill);
  int left = x + (w - measure(title, 16, BOLD)) / 2;
  TXT(left, 602, title, 16, BOLD, fill == SUBTLE ? INK : BLACK);
}
/* The common two-prompt flow. Never read a saved secret back into a form.
 * Boards with extra prompts can use the masked script editor in Auto-login. */
enum { LOGIN_BACK = 120, LOGIN_SAVE, LOGIN_REMOVE, LOGIN_SCRIPT, LOGIN_FIRST };
typedef struct {
  char text[4][96];
  int field, state, confirm;
  const char *error;
} LoginForm;

/* Cache the indicator for this desktop visit only. Login authorization
 * always re-reads the exact endpoint and requires the actual vault entry. */
static int login_badge[MAX_BOOKMARKS], has_note[MAX_BOOKMARKS];
static const char *login_title(void) { return T("Auto-login", "Automatisk inloggning", "Auto-Login"); }

static int login_draw(Board d, const LoginForm *form) {
  SDL_Surface *screen = SDL_GetVideoSurface();
  if (!screen || !paint_begin(screen->w, screen->h, 0)) return 0;
  ntargets = 0;
  scene_backdrop(1);
  logo(147, 32);
  scene_title(203, 44, login_title(), 510, MINT);
  right(812, 44, "Esc", 15, MONO, DIM);
  panel(146, 86, 668, 403, 12, EDGE, PANEL);
  label(174, 123, d.name, 22, BOLD, ACCENT, 475);
  right(785, 123,
        form->state == LOGIN_SAVED  ? T("Saved", "Sparad", "Gespeichert")
        : form->state == LOGIN_NONE ? T("Off", "Av", "Aus")
                                    : T("Disabled", "Inaktiv", "Inaktiv"),
        15, UI, form->state == LOGIN_SAVED ? MINT : DIM);
  char addr[300];
  snprintf(addr, sizeof addr, "%s  /  %d", d.host, d.port);
  label(174, 157, addr, 15, MONO, DIM, 606);
  rect(174, 185, 612, 1, 0, EDGE);
  const char *titles[] = {T("Handle", "Användarnamn", "Benutzername"),
                          T("Password", "Lösenord", "Passwort"),
                          T("Handle prompt", "Fråga om namn", "Frage nach dem Namen"),
                          T("Password prompt", "Fråga om lösenord", "Frage nach dem Passwort")};
  for (int i = 0; i < 4; i++) {
    int x = 174 + i % 2 * 314, y = 216 + i / 2 * 102;
    int active = i == form->field && !form->confirm;
    int hot = target(x, y + 20, 298, 46, LOGIN_FIRST + i);
    TXT(x, y, titles[i], 15, UI, active ? ACCENT : DIM);
    panel(x, y + 20, 298, 46, 7, active ? ACCENT : hot ? DIM : EDGE, BASE);
    char masked[sizeof form->text[0]];
    const char *value = form->text[i];
    if (i == 1) {
      size_t n = strlen(value);
      memset(masked, '*', n);
      masked[n] = 0;
      value = masked;
    }
    while (*value && measure(value, 16, MONO) > 262)
      value++;
    label(x + 13, y + 43, value, 16, MONO, INK, 268);
    if (active) rect(x + 15 + measure(value, 16, MONO), y + 33, 2, 20, 0, ACCENT);
  }
  label(174, 414,
        T("Use the words the board shows before each entry.",
          "Ange orden som visas före varje inmatning.",
          "Trage die Wörter vor den Eingabefeldern des Boards ein."),
        15, UI, DIM, 608);
  int tls_board = !strncmp(d.host, "tls://", 6);
  label(174, 453,
        tls_board ? T("TLS  /  Send only after certificate verification.",
                      "TLS  /  Skicka först efter certifikatkontroll.",
                      "TLS  /  Erst nach Zertifikatsprüfung senden.")
                  : T("Plain TCP  /  Unencrypted. Signal will ask before sending.",
                      "Klartext  /  Okrypterat. Signal frågar innan uppgifterna skickas.",
                      "Klartext  /  Unverschlüsselt. Signal fragt vor dem Senden."),
        15, UI, tls_board ? MINT : ACCENT, 608);
  const char *hint =
      form->error                     ? form->error
      : form->confirm == LOGIN_REMOVE ? T("Forget this login? Enter confirms. Esc cancels.",
                                          "Glöm inloggningen? Enter bekräftar. Esc avbryter.",
                                          "Login löschen? Enter bestätigt. Esc bricht ab.")
      : form->confirm == LOGIN_SAVE   ? T("Replace the saved script? Enter confirms. Esc cancels.",
                                          "Ersätt sparat skript? Enter bekräftar. Esc avbryter.",
                                          "Skript ersetzen? Enter bestätigt. Esc bricht ab.")
      : form->state == LOGIN_HELD || form->state == LOGIN_LEGACY
          ? T("Choose Restore to review the previous login.", "Välj Återställ för tidigare inloggning.",
              "Wiederherstellen für den vorherigen Login wählen.")
          : T("Stored in the OS keyring. Tab moves between fields. Enter saves.",
              "Sparas i systemets nyckelring. Tab byter fält. Enter sparar.",
              "Im Systemschlüsselbund gespeichert. Tab wechselt das Feld. Enter speichert.");
  label(160, 533, hint, 15, UI, form->error ? RED : form->confirm ? ACCENT : DIM, 640);
  dialog_button(LOGIN_BACK, 160, 131, T("Back", "Tillbaka", "Zurück"), SUBTLE);
  if (!form->confirm)
    dialog_button(LOGIN_SCRIPT, 302, 130,
                  form->state == LOGIN_HELD || form->state == LOGIN_LEGACY
                      ? T("Restore", "Återställ", "Aktivieren")
                      : T("Script", "Skript", "Skript"),
                  SUBTLE);
  if (form->state > LOGIN_NONE && !form->confirm)
    dialog_button(LOGIN_REMOVE, 443, 129, T("Forget", "Glöm", "Löschen"), SUBTLE);
  dialog_button(LOGIN_SAVE, 584, 216,
                form->confirm ? T("Confirm", "Bekräfta", "Bestätigen")
                              : T("Save login", "Spara inloggning", "Login speichern"),
                form->confirm == LOGIN_REMOVE ? RED : ACCENT);
  paint_end(screen, 0);
  return 1;
}

static int save_form(Board d, LoginForm *form) {
  /* Escape step delimiters. A trailing backslash would escape the separator
   * itself. Four 95-byte fields can expand to at most 780 script bytes. */
  char script[LOGIN_SIZE] = {0};
  int pos = 0;
  const int order[] = {2, 0, 3, 1};
  for (int i = 0; i < 4; i++) {
    const char *p = form->text[order[i]];
    if (!p[strspn(p, " ")] || p[strlen(p) - 1] == '\\') {
      form->field = order[i];
      form->error = T("Fill all fields. A value cannot end in a backslash.",
                      "Fyll i alla fält. Avsluta inte med omvänt snedstreck.",
                      "Alle Felder ausfüllen. Kein Backslash am Ende.");
      secret_clear(script, sizeof script);
      return 0;
    }
    script[pos++] = i % 2 ? 's' : 'w';
    script[pos++] = ':';
    for (; *p; p++) {
      if (*p == ';') script[pos++] = '\\';
      script[pos++] = *p;
    }
    script[pos++] = ';';
    if (i % 2) {
      script[pos++] = 'c';
      script[pos++] = 'r';
      if (i == 1) script[pos++] = ';';
    }
  }
  int ok = cfg_store_login(d.host, d.port, script);
  secret_clear(script, sizeof script);
  return ok;
}

static void login_dialog(Board d) {
  if (d.index < 0 || !d.host) return;
  LoginForm form = {.text = {"", "", "Handle", "Password"}, .state = cfg_login_state(d.host, d.port)};
  hovering = -1;
  while (login_draw(d, &form)) {
    SDL_Event e;
    int action = -1;
    if (!tabs_wait(&e)) break;
    if (e.type == SDL_QUIT) {
      SDL_PushEvent(&e);
      break;
    }
    if (e.type == SDL_VIDEORESIZE) gfx_handle_resize(e.resize.w, e.resize.h);
    if (e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONDOWN) {
      SDL_Surface *s = SDL_GetVideoSurface();
      int motion = e.type == SDL_MOUSEMOTION;
      int x = (motion ? e.motion.x : e.button.x) * 960 / s->w;
      int y = (motion ? e.motion.y : e.button.y) * 672 / s->h;
      hovering = hit(x, y);
      if (!motion && e.button.button == SDL_BUTTON_LEFT) action = hovering;
    } else if (e.type == SDL_KEYDOWN) {
      SDL_keysym sym = e.key.keysym;
      char *field = form.text[form.field];
      size_t len = strlen(field);
      int ctrl = sym.mod & (KMOD_CTRL | KMOD_META);
      if (sym.sym == SDLK_ESCAPE)
        action = LOGIN_BACK;
      else if (sym.sym == SDLK_RETURN || sym.sym == SDLK_KP_ENTER)
        action = LOGIN_SAVE;
      else if (!form.confirm) {
        form.error = NULL;
        if (sym.sym == SDLK_F7)
          action = LOGIN_SCRIPT;
        else if (sym.sym == SDLK_TAB)
          form.field = (form.field + (sym.mod & KMOD_SHIFT ? 3 : 1)) % 4;
        else if (ctrl && sym.sym == SDLK_DELETE && form.state > LOGIN_NONE)
          action = LOGIN_REMOVE;
        else if (sym.sym == SDLK_BACKSPACE && len)
          field[len - 1] = 0;
        else if (ctrl && sym.sym == SDLK_u)
          secret_clear(field, sizeof form.text[0]);
        else if (ctrl && sym.sym == SDLK_v) {
          char clip[sizeof form.text[0]];
          int n = clipboard_get_field(clip, sizeof clip);
          if (n < 0 || len + n >= sizeof clip)
            form.error = T("Paste one short ASCII value.", "Klistra in ett kort ASCII-värde.",
                           "Einen kurzen ASCII-Wert einfügen.");
          else
            memcpy(field + len, clip, n + 1);
          secret_clear(clip, sizeof clip);
        } else if (!ctrl && sym.unicode >= 32 && sym.unicode < 127 && len + 1 < sizeof form.text[0])
          field[len] = (char)sym.unicode;
        else if (!ctrl && sym.unicode)
          form.error = T("Use up to 95 printable ASCII characters.", "Använd högst 95 ASCII-tecken.",
                         "Maximal 95 druckbare ASCII-Zeichen verwenden.");
      }
    }
    if (action == LOGIN_SCRIPT && !form.confirm) {
      if (signal_script(d.host, d.port, form.state)) break;
      hovering = -1;
    } else if (action == LOGIN_BACK) {
      if (!form.confirm) break;
      form.confirm = 0;
    } else if (action >= LOGIN_FIRST && action < LOGIN_FIRST + 4 && !form.confirm)
      form.field = action - LOGIN_FIRST;
    else if (action == LOGIN_REMOVE || action == LOGIN_SAVE) {
      form.error = NULL;
      if (!form.confirm && form.state > LOGIN_NONE) {
        form.confirm = action;
        continue;
      }
      if (form.confirm == LOGIN_REMOVE ? cfg_forget_login(d.host, d.port) : save_form(d, &form)) break;
      form.confirm = 0;
      if (!form.error)
        form.error = T("Could not update login. Check system keyring and profile.",
                       "Kontrollera nyckelringen och profilen.", "Schlüsselbund und Profil prüfen.");
    }
  }
  secret_clear(&form, sizeof form);
  login_badge[d.index] = 0;
  hovering = -1;
}

static int photo_draw(Board d, int state, const Thumbnail *image, const char *hint) {
  SDL_Surface *screen = SDL_GetVideoSurface();
  char addr[300];
  if (!screen || !paint_begin(screen->w, screen->h, 0)) return 0;
  ntargets = 0;
  scene_backdrop(1);
  icon(160, 26, CAMERA, ACCENT);
  scene_title(191, 36, photo_name(), 458, VIOLET);
  label(160, 73, d.name, 20, BOLD, ACCENT, 332);
  const char *host = !strncmp(d.host, "tls://", 6) ? d.host + 6 : d.host;
  snprintf(addr, sizeof addr, strchr(host, ':') ? "%s[%s]:%d" : "%s%s:%d",
           host == d.host ? "" : "tls://", host, d.port);
  label(506, 73, addr, 15, MONO, DIM, 294);
  panel(157, 99, 646, 406, 4, EDGE, PANEL);
  if (image)
    draw_thumbnail(160, 102, 640, 400, image);
  else {
    studio(316, 200, 328, 168, profiles[d.mode].platform, 0);
    const char *msg = T("No thumbnail yet", "Ingen miniatyr än", "Noch kein Vorschaubild");
    TXT(480 - measure(msg, 17, BOLD) / 2, 410, msg, 17, BOLD, DIM);
  }
  dialog_button(CLOSE_PHOTO, 160, 125, T("Back", "Tillbaka", "Zurück"), SUBTLE);
  if (state == REVIEW) {
    if (!hint)
      hint = T("Check for private details before saving this picture locally.",
               "Kontrollera att inga privata uppgifter syns innan du sparar lokalt.",
               "Vor dem lokalen Speichern auf private Informationen prüfen.");
    dialog_button(ACCEPT_PHOTO, 570, 230, T("Save thumbnail", "Spara miniatyr", "Bild speichern"),
                  ACCENT);
  } else if (state == REMOVING) {
    if (!hint)
      hint = T("Remove the saved thumbnail and show the computer artwork?",
               "Ta bort miniatyren och visa datorbilden?",
               "Vorschaubild löschen und Computergrafik anzeigen?");
    dialog_button(ACCEPT_PHOTO, 570, 230, T("Remove thumbnail", "Ta bort miniatyr", "Bild löschen"),
                  RED);
  } else {
    if (!hint)
      hint = current_board(d) ? T("Use the current terminal screen for this board.",
                                  "Använd terminalbilden för denna BBS.",
                                  "Aktuellen Terminalbildschirm für dieses Board verwenden.")
                              : T("Connect to this board to capture its terminal screen.",
                                  "Anslut till denna BBS för att ta en skärmbild.",
                                  "Für eine Bildschirmaufnahme mit diesem Board verbinden.");
    if (image) dialog_button(REMOVE_PHOTO, 296, 118, T("Remove", "Ta bort", "Löschen"), SUBTLE);
#ifdef __APPLE__
    dialog_button(OPEN_PHOTO, current_board(d) ? 425 : 632, 168,
                  T("Choose image", "Välj bild", "Bild wählen"), current_board(d) ? SUBTLE : ACCENT);
#endif
    if (current_board(d))
      dialog_button(TAKE_PHOTO, 604, 196, T("Use screen", "Använd skärmbild", "Bildschirm nutzen"),
                    ACCENT);
  }
  label(160, 540, hint, 16, UI, DIM, 640);
  keycap(745, 36, "Esc");
  target(735, 16, 65, 40, CLOSE_PHOTO);
  paint_end(screen, 0);
  return 1;
}

static void photo_dialog(Board d, int capture_now) {
  int state = MANAGE, action = capture_now ? TAKE_PHOTO : 0;
  const char *hint = NULL;
  Thumbnail *pending;
  const Thumbnail *original;
  if (!d.host) return;
  pending = malloc(sizeof *pending);
  if (!pending) return;
  original = thumbnail_load(d.host, d.port);
  hovering = -1;
  for (;;) {
    SDL_Event e;
    if (action == TAKE_PHOTO && current_board(d) && state == MANAGE) {
      /* Repaint the grid if the directory was covering the live terminal. */
      gfx_set_offset(gfx_offset);
      gfx_vbl();
      if (thumbnail_capture(pending, SDL_GetVideoSurface()))
        state = REVIEW;
      else
        hint = T("Could not capture screen.", "Kunde inte ta skärmbild.", "Aufnahme fehlgeschlagen.");
#ifdef __APPLE__
    } else if (action == OPEN_PHOTO && state == MANAGE) {
      int rc = thumbnail_choose(pending);
      if (rc > 0) state = REVIEW;
      if (rc < 0)
        hint = T("Could not load this image.", "Kunde inte läsa bilden.",
                 "Bild konnte nicht geladen werden.");
#endif
    } else if (action == REMOVE_PHOTO && original && state == MANAGE)
      state = REMOVING;
    else if (action == ACCEPT_PHOTO && state != MANAGE) {
      if (state == REVIEW ? thumbnail_save(d.host, d.port, pending) : thumbnail_remove(d.host, d.port))
        break;
      hint = T("Unable to update thumbnail.", "Kunde inte ändra miniatyr.", "Änderung fehlgeschlagen.");
    } else if (action == CLOSE_PHOTO) {
      if (state == MANAGE || capture_now) break;
      state = MANAGE;
    }
    action = 0;
    if (!photo_draw(d, state, state == REVIEW ? pending : original, hint)) break;
    for (;;) {
      if (!tabs_wait(&e)) goto finish;
      if (e.type == SDL_QUIT) {
        SDL_PushEvent(&e);
        goto finish;
      }
      if (e.type == SDL_VIDEORESIZE) {
        gfx_handle_resize(e.resize.w, e.resize.h);
        break;
      }
      if (e.type == SDL_VIDEOEXPOSE || e.type == SDL_ACTIVEEVENT) break;
      if (e.type == SDL_MOUSEMOTION || e.type == SDL_MOUSEBUTTONDOWN) {
        SDL_Surface *s = SDL_GetVideoSurface();
        int motion = e.type == SDL_MOUSEMOTION;
        int x = (motion ? e.motion.x : e.button.x) * 960 / s->w;
        int y = (motion ? e.motion.y : e.button.y) * 672 / s->h;
        int id = hit(x, y);
        if (motion) {
          if (id == hovering) continue;
          hovering = id;
          break;
        }
        if (e.button.button != SDL_BUTTON_LEFT || id < 0) continue;
        action = id;
      } else if (e.type == SDL_KEYDOWN) {
        SDLKey key = e.key.keysym.sym;
        if (key == SDLK_ESCAPE)
          action = CLOSE_PHOTO;
        else if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
          action = state != MANAGE ? ACCEPT_PHOTO : current_board(d) ? TAKE_PHOTO : OPEN_PHOTO;
        else if (key == SDLK_DELETE || key == SDLK_BACKSPACE)
          action = REMOVE_PHOTO;
        else if (key == SDLK_o)
          action = OPEN_PHOTO;
        else if (key == SDLK_F6)
          action = TAKE_PHOTO;
      }
      if (action) {
        hint = NULL;
        hovering = -1;
        break;
      }
    }
  }
finish:
  free(pending);
  hovering = -1;
}

static void terminal_photo(void) {
  if (net_connected() && cfg_host && !menu_visible && !login_active()) {
    Board d = {
        *cfg_connect_name ? cfg_connect_name : cfg_host, cfg_host, NULL, cfg_port, cfg_termmode, -1};
    finish_offer(0);
    photo_dialog(d, 1);
    gfx_set_offset(gfx_offset);
    gfx_vbl();
  } else if (login_active())
    menu_draw_message_timed(
        T("Wait for login to finish.", "Vänta tills du är inloggad.", "Anmeldung abwarten."), 1200);
  else if (!net_connected())
    menu_draw_message_timed(
        T("Connect to a board first.", "Anslut till en BBS först.", "Zuerst verbinden."), 1500);
}

enum { HEADER_LINK_X = 718, HEADER_TITLE_X = HEADER_LINK_X + 12, HEADER_STATE_RIGHT = 873 };
/* Fixed positions keep every click in the same place across languages,
 * link states, and the optional radio dock. */
static void header(void) {
  static const int edges[] = {193, 290, 386, 480, 610, 706};
  static const Uint32 colors[] = {ACCENT, VIOLET, PEACH, 0xff9fba, MINT};
  RadioInfo radio = radio_info();
  int live = *signal_track() || radio.state == RADIO_LIVE || radio.state == RADIO_BUFFERING;
  scene_backdrop(0);
  rect(0, 0, 960, 68, 0, 0x15122e);
  rect(0, 66, 960, 1, 0, EDGE);
  rect(185, 13, 1, 39, 0, EDGE);
  target(19, 5, 160, 56, SHOW_ABOUT);
  wordmark(25, 10);
  for (int j = 0; j <= TOP_TABS; j++) {
    int is_radio = j == TOP_TABS;
    int i = is_radio ? RADIO_ICON : top_tabs[j];
    int active = !is_radio && (i == tab || (i == DIRECTORY && tab == HISTORY));
    const char *s = is_radio ? "Radio" : tab_name(i);
    int x = edges[j], w = edges[j + 1] - x;
    int hot = target(x, 0, w, 67, is_radio ? OPEN_RADIO : NAV + i);
    Uint32 tint = is_radio && live ? ACCENT : colors[j];
    nav_tile(x, w, (enum Icon)i, tint, active, hot, is_radio && live);
    int size = 14;
    int label_width = measure(s, size, BOLD);
    Uint32 text = active || (is_radio && live) ? tint : hot ? INK : DIM;
    label(x + (w - label_width) / 2, 49, s, size, BOLD, text, w - 4);
  }

  /* Only the active call owns this readout. Directory selection may be
   * pointing at another board while the user is still connected. */
  int hot = target(HEADER_LINK_X, 7, 930 - HEADER_LINK_X, 52, EXIT);
  int online = net_connected();
  Uint32 lamp = net_is_tls() ? ACCENT : PEACH;
  if (hot) rect(HEADER_LINK_X, 7, 930 - HEADER_LINK_X, 52, 4, SUBTLE);
  rect(HEADER_LINK_X - 2, 14, 1, 39, 0, EDGE);
  right(916, online ? 23 : 33, "F12", 13, MONO, hot ? MINT : SOFT);
  if (online) {
    TXT(HEADER_TITLE_X, 23, "Terminal", 14, BOLD, INK);
    right(HEADER_STATE_RIGHT, 23, state(), 12, MONO, lamp);
    rect(HEADER_TITLE_X, 39, 8, 8, 4, ACCENT);
    label(HEADER_TITLE_X + 16, 43, tabs_label(tabs_current()), 13, UI, INK, 920 - HEADER_TITLE_X - 16);
  } else {
    icon(HEADER_TITLE_X + 13, 23, TERMINAL, hot ? ACCENT : MINT);
    TXT(HEADER_TITLE_X + 45, 33, "Terminal", 15, BOLD, INK);
  }
}
static void primary(const char *s) {
  int hot = target(SIDE + 21, BUTTON, 286, 46, PRIMARY);
  panel(SIDE + 21, BUTTON, 286, 46, 4, INK, hot ? EMPHASIS : ACCENT);
  TXT(SIDE + 41, BUTTON + 23, s, 18, BOLD, BLACK);
  icon(SIDE + 266, BUTTON + 12, ENTER, BLACK);
}
static void detail(int y, const char *name, const char *value) {
  TXT(SIDE + 22, y, name, 15, UI, DIM);
  right(SIDE + 306, y, value, 14, MONO, INK);
}
static void card(Board d) {
  char s[320];
  unsigned seed = 0;
  const char *p;
  if (d.host)
    for (p = d.host; *p; p++)
      seed = seed * 31 + (unsigned char)*p;
  if (quick || !d.host) {
    rect(SIDE - 1, 89, 330, 527, 6, PANEL);
    studio(SIDE, 99, 328, 168, d.host ? profiles[d.mode].platform : PLATFORM_C64, seed);
  }
  if (!d.host && !quick) {
    const char *name =
        tab == SESSION ? state() : T("No board selected", "Ingen BBS vald", "Kein Board gewählt");
    TXT(SIDE + 22, 305, name, 22, BOLD, INK);
    primary(T("[+]  Add board", "[+]  Ny BBS", "[+]  Neues Board"));
    return;
  }
  if (quick) {
    TXT(SIDE + 22, 305, quick_title(), 24, BOLD, INK);
    label(SIDE + 22, 340, *address ? address : "host:port  /  tls://host:port", 15, MONO, DIM, 284);
    TXT(SIDE + 22, 394, T("Terminal mode", "Terminalläge", "Terminalmodus"), 16, UI, INK);
    panel(SIDE + 22, 419, 284, 46, 8, EDGE, BASE);
    rect(SIDE + 25 + 139 * quick_mode, 422, 139, 40, 6, SUBTLE);
    TXT(SIDE + 53, 442, !cfg_termmode && cfg_columns == 80 ? "PETSCII 80" : "PETSCII 40", 14, MONO,
        !quick_mode ? ACCENT : DIM);
    TXT(SIDE + 203, 442, "ANSI 80", 14, MONO, quick_mode ? ACCENT : DIM);
    target(SIDE + 22, 419, 284, 46, MODE);
    TXT(SIDE + 22, 492, T("Tab switches mode", "Tab byter läge", "Tab wechselt den Modus"), 14, UI,
        SOFT);
    primary(T("Connect", "Anslut", "Verbinden"));
    return;
  }
  const DisplayProfile *profile = &profiles[d.mode];
  const Thumbnail *shot = thumbnail_load(d.host, d.port);
  int left = CARD_X + 18, end = CARD_X + CARD_W - 18;
  rect(CARD_X, 89, CARD_W, 527, 6, PANEL);
  int height = 268;
  if (shot)
    height = draw_thumbnail(CARD_X, 89, CARD_W, 314, shot);
  else
    studio(CARD_X, 89, CARD_W, height, profile->platform, seed);
  int title_y = 89 + height + 27 + (314 - height) / 3;
  int camera = target(CARD_X, 89, CARD_W, height, PHOTO);
  camera |= target(end - 31, title_y - 17, 44, 34, PHOTO);
  icon(end - 21, title_y - 10, CAMERA, camera ? ACCENT : DIM);
  if (camera) {
    int w = measure(photo_name(), 14, UI) + 50;
    rect(end - w, 102, w, 28, 4, BASE);
    TXT(end - w + 9, 116, photo_name(), 14, UI, INK);
    right(end - 8, 116, "F6", 13, CODE, ACCENT);
  }

  int size = 20;
  while (size > 14 && measure(d.name, size, BOLD) > 366)
    --size;
  label(left, title_y, d.name, size, BOLD, INK, 366);
  int tls = !strncmp(d.host, "tls://", 6);
  const char *host = d.host + (tls ? 6 : 0);
  int ipv6 = *host != '[' && strchr(host, ':') != NULL;
  snprintf(s, sizeof s, "%s%s%s:%d", ipv6 ? "[" : "", host, ipv6 ? "]" : "", d.port);
  int address_y = title_y + 26;
  size = 15;
  while (size > 12 && measure(s, size, MONO) > 309)
    --size;
  label(left, address_y, s, size, MONO, DIM, 309);
  snprintf(s, sizeof s, "%s / %s", platform_names[profile->platform], tls ? "TLS" : "TCP");
  right(end, address_y, s, 13, MONO, tls ? ACCENT : platform_color(profile->platform));
  if (board_details) {
    snprintf(s, sizeof s, "%s  %dx%d", profile->face,
             d.mode == C64_ROM && !cfg_termmode ? cfg_columns : profile->columns, profile->rows);
    label(left, 479, s, 14, MONO, DIM, 222);
    snprintf(s, sizeof s, "BPS: %s", rate());
    right(end, 479, s, 14, MONO, DIM);
  } else if (d.when) {
    TXT(left, 479, T("Last call", "Senast", "Zuletzt"), 14, UI, SOFT);
    snprintf(s, sizeof s, "%.16s", d.when);
    right(end, 479, s, 14, MONO, DIM);
  }
  rect(left, 497, end - left, 1, 0, EDGE);
  int details_hot = target(end - 120, 499, 128, 36, BOARD_DETAILS);
  if (details_hot) rect(end - 120, 499, 128, 36, 4, SUBTLE);
  Uint32 link = details_hot || board_details ? ACCENT : DIM;
  right(end - 23, 517, T("Details", "Detaljer", "Details"), 14, UI, link);
  for (int j = 0; j < 5; j++) {
    rect(end - 12 + j, board_details ? 515 + j : 513 + j, 2, 2, 0, link);
    rect(end - 12 + (board_details ? 8 - j : j), board_details ? 515 + j : 521 - j, 2, 2, 0, link);
  }
  int account = d.index >= 0;
  if (account) {
    if (!login_badge[d.index]) {
      login_badge[d.index] = cfg_login_state(d.host, d.port) + 2;
      has_note[d.index] = *cfg_get_bookmark_note(d.host, d.port) != 0;
    }
    int state = login_badge[d.index] - 2;
    for (int i = 0; i < 2; ++i) {
      int x = left - 8 + i * 148;
      int hot = target(x, 499, 138, 36, i ? ACCOUNT : BOARD_NOTES);
      int present = i ? state != LOGIN_NONE : has_note[d.index];
      Uint32 c = i && present && state != LOGIN_SAVED ? RED : present ? MINT : DIM;
      const char *text =
          i ? T("Auto-login", "Autologin", "Auto-Login") : T("Notes", "Anteckningar", "Notizen");
      if (hot) rect(x, 499, 138, 36, 4, SUBTLE);
      label(x + 8, 517, text, 14, UI, hot ? ACCENT : c, 105);
      if (present)
        rect(x + 118, 513, 8, 8, 4, c);
      else
        icon(x + 112, 507, ARROW, SOFT);
    }
  }
  int open = tabs_find(d.host, d.port);
  const char *action = open >= 0 && open != tabs_current() ? T("Switch tab", "Byt flik", "Tab wechseln")
                       : open >= 0                         ? T("Resume", "Fortsätt", "Fortsetzen")
                                                           : T("Connect", "Anslut", "Verbinden");
  int hot = target(left, BUTTON, 138, 46, EDIT_BOARD);
  rect(left, BUTTON, 138, 46, 4, hot ? OUTLINE : SUBTLE);
  const char *edit = d.index < 0 ? T("Save", "Spara", "Speichern") : T("Edit", "Ändra", "Bearbeiten");
  TXT(left + (138 - measure(edit, 15, BOLD)) / 2, BUTTON + 23, edit, 15, BOLD, hot ? ACCENT : INK);
  hot = target(left + 150, BUTTON, 262, 46, PRIMARY);
  rect(left + 150, BUTTON, 262, 46, 4, hot ? EMPHASIS : ACCENT);
  label(left + 170, BUTTON + 23, action, 16, BOLD, BLACK, 205);
  icon(end - 36, BUTTON + 12, ENTER, BLACK);
}
static void toggle_favorite(int row) {
  Board d = board_at(row);
  if (d.index < 0) return;
  cfg_favorite[d.index] ^= 1;
  if (!cfg_write_bookmarks()) {
    cfg_favorite[d.index] ^= 1;
    notice = T("Could not save favorite.", "Kunde inte spara favorit.", "Speichern fehlgeschlagen.");
  }
  filter();
  hovering = -1;
}
static int row_y(int row) {
  return tab < SESSION ? 237 + (row - first) * 54 : TOP + (row - first) * (tab == FILES ? 51 : ROW);
}
static void row_bg(int row, int y) {
  int h = tab < SESSION ? 54 : tab == FILES ? 51 : ROW;
  int width = tab < SESSION ? LIST_END - 30 : 544;
  int hot = target(30, y, width, h - 2, ROW_ID + row - first);
  if (row == selected) {
    rect(30, y + 1, width, h - 4, 4, SELECTED);
    rect(30, y + 5, 3, h - 12, 0, ACCENT);
  } else if (hot)
    rect(30, y + 1, width, h - 4, 4, 0x191733);
}
static void toggle_gallery(void) {
  cfg_gallery = !cfg_gallery;
  save("boardview", cfg_gallery ? "gallery" : "list");
  board_details = 0;
  select_row(selected);
}

static void gallery_cards(void) {
  char page[64];
  snprintf(page, sizeof page, "%d / %d", first / GALLERY_PAGE + 1,
           (total() + GALLERY_PAGE - 1) / GALLERY_PAGE);
  right(928, 110, page, 14, MONO, DIM);
  for (int i = first; i < total() && i < first + GALLERY_PAGE; ++i) {
    Board d = board_at(i);
    int slot = i - first, x = 30 + slot % 3 * 304, y = 194 + slot / 3 * 216;
    int hot = target(x, y, 292, 205, ROW_ID + slot);
    int active = i == selected;
    Uint32 border = active ? ACCENT : hot ? MINT : EDGE;
    rect(x, y, 292, 205, 5, border);
    rect(x + 2, y + 2, 288, 201, 4, active ? SELECTED : PANEL);
    const Thumbnail *image = thumbnail_load(d.host, d.port);
    if (image) {
      rect(x + 4, y + 4, 284, 154, 0, BLACK);
      draw_thumbnail(x + 4, y + 4, 284, 154, image);
    } else {
      unsigned seed = 0;
      for (const char *p = d.host; *p; ++p)
        seed = seed * 31 + (unsigned char)*p;
      gallery_art(x + 4, y + 4, seed ^ (unsigned)d.port);
    }
    computer_icon(x + 12, y + 172, profiles[d.mode].platform);
    label(x + 44, y + 181, d.name, 15, BOLD, active ? ACCENT : INK, 201);
    if (d.index >= 0) {
      int over = target(x + 246, y + 160, 43, 42, FAVORITE_TARGET + slot);
      favorite_disk(x + 251, y + 165, cfg_favorite[d.index], over);
    }
  }
}

static void directory(void) {
  int i, n = total();
  char str[320];
  const char *title = quick ? quick_title() : T("Board directory", "BBS-katalog", "BBS-Verzeichnis");
  scene_title(30, 110, title, 252, MINT);
  if (!quick) {
    int hot = target(LIST_END - 151, 87, 151, 46, ADD_BOARD);
    if (hot) rect(LIST_END - 151, 91, 151, 38, 4, SUBTLE);
    const char *add = T("Add board", "Ny BBS", "Neues Board");
    right(LIST_END - 8, 110, add, 14, BOLD, hot ? INK : ACCENT);
    right(LIST_END - 18 - measure(add, 14, BOLD), 110, "[+]", 15, CODE, ACCENT);
    const char *names[] = {T("All", "Alla", "Alle"),
                           T("Favorites", "Favoriter", "Favoriten"),
                           "C64",
                           "Amiga",
                           "Atari",
                           "PC/DOS",
                           tab_name(HISTORY)};
    static const int edge[] = {30, 70, 169, 207, 262, 317, 383, LIST_END};
    rect(30, 181, LIST_END - 30, 1, 0, EDGE);
    for (int j = 0; j < FILTER_COUNT; j++) {
      int x = edge[j], w = edge[j + 1] - x;
      int hot = target(x, 140, w, 42, FILTER_TAB + j), active = category == j;
      if (hot) rect(x + 1, 143, w - 2, 36, 3, SUBTLE);
      if (active) rect(x + 6, 179, w - 12, 3, 1, ACCENT);
      int size = measure(names[j], 13, BOLD) + 6 <= w ? 13 : 12;
      int icon_width = j == FAVORITES && measure(names[j], size, BOLD) + 26 <= w ? 24 : 0;
      int pos = x + (w - measure(names[j], size, BOLD) - icon_width) / 2;
      if (icon_width) {
        icon(pos, 151, FLOPPY_FILLED, active ? ACCENT : VIOLET);
        pos += icon_width;
      }
      TXT(pos, 161, names[j], size, BOLD, active ? ACCENT : hot ? INK : DIM);
    }
  } else {
    panel(420, 91, 154, 38, 7, OUTLINE, target(420, 91, 154, 38, QUICK) ? EDGE : PANEL);
    icon(431, 100, BACK, ACCENT);
    label(459, 110, T("Back", "Tillbaka", "Zurück"), 14, UI, INK, 70);
    right(562, 110, "Esc", 13, MONO, SOFT);
  }
  {
    int left = gallery() ? 492 : 30;
    int end = gallery() ? 880 : quick ? 574 : LIST_END - 48;
    int search_y = gallery() ? 143 : quick ? 144 : 192;
    if (!quick) {
      int hot = target(end + 6, search_y - 1, 42, 40, GALLERY_TOGGLE);
      rect(end + 8, search_y, 40, 38, 4, hot ? SUBTLE : PANEL);
      if (gallery()) {
        for (int j = 0; j < 3; j++)
          rect(end + 18, search_y + 11 + 7 * j, 20, 2, 0, ACCENT);
      } else
        icon(end + 18, search_y + 9, BOARDS, hot ? INK : MINT);
    }
    const char *field = quick ? address : query;
    const char *hint =
        quick ? T("Host or IP address, optional port", "Värd eller IP-adress, valfri port",
                  "Host oder IP-Adresse, optionaler Port")
              : T("Name, host or platform", "Namn, värd eller plattform", "Name, Host oder Plattform");
    if (*field || quick)
      panel(left, search_y, end - left, 38, 4, ACCENT, PANEL);
    else
      rect(left, search_y, end - left, 38, 4, PANEL);
    icon(left + 12, search_y + 9, quick ? TERMINAL : SEARCH, *field ? INK : SOFT);
    if (*field) {
      while (*field && measure(field, 15, MONO) > end - 92 - left) {
        field++;
        while ((*field & 0xc0) == 0x80)
          field++;
      }
      TXT(left + 42, search_y + 19, field, 15, MONO, INK);
      rect(left + 44 + measure(field, 15, MONO), search_y + 11, 2, 17, 0, ACCENT);
      icon(end - 34, search_y + 9, CROSS, target(end - 46, search_y, 46, 38, CLEAR) ? INK : DIM);
    } else {
      label(left + 42, search_y + 19, hint, 15, UI, SOFT, end - 83 - left);
      if (!quick) {
        snprintf(str, sizeof str, "%d", n);
        right(end - 16, search_y + 19, str, 13, MONO, SOFT);
      }
    }
  }
  if (gallery() && n) {
    gallery_cards();
    return;
  }
  if (quick) {
    TXT(32, 220, T("Examples", "Exempel", "Beispiele"), 17, BOLD, INK);
    TXT(32, 254, "bbs.example.org:6400", 16, MONO, MINT);
    TXT(32, 286, "[2001:db8::1]:23", 16, MONO, MINT);
    TXT(32, 340,
        T("Paste an address with Ctrl+V or Cmd+V.", "Klistra in en adress med Ctrl+V eller Cmd+V.",
          "Adresse mit Strg+V oder Cmd+V einfügen."),
        16, UI, DIM);
    TXT(32, 376,
        T("Quick dial skips saved login scripts.", "Direktanslutning kör inga inloggningsskript.",
          "Direktwahl überspringt gespeicherte Anmeldeskripte."),
        16, UI, DIM);
  } else if (!n) {
    if (category == FAVORITES && !*query) {
      TXT(34, 297, T("No favorites yet", "Inga favoriter än", "Noch keine Favoriten"), 22, BOLD, INK);
      TXT(34, 335,
          T("Click a floppy to add a favorite.", "Klicka på disketten bredvid en BBS.",
            "Klicken Sie auf die Diskette beim Board."),
          16, UI, DIM);
    } else {
      TXT(34, 285,
          tab == HISTORY && !*query ? T("No calls yet", "Inga anslutningar än", "Noch keine Anrufe")
                                    : T("No matching boards", "Inga träffar", "Keine Treffer"),
          22, BOLD, INK);
      TXT(34, 323,
          tab == HISTORY && !*query
              ? T("Successful connections will appear here.", "Här visas tidigare anslutningar.",
                  "Erfolgreiche Verbindungen erscheinen hier.")
              : T("Clear the search or open Tools.", "Rensa sökningen eller öppna Verktyg.",
                  "Suche löschen oder Tools öffnen."),
          16, UI, DIM);
    }
  } else {
    for (i = first; i < n && i < first + ROWS; i++) {
      Board d = board_at(i);
      int y = row_y(i);
      row_bg(i, y);
      const DisplayProfile *p = &profiles[d.mode];
      if (tab == HISTORY) {
        icon(47, y + 16, CLOCK, selected == i ? ACCENT : SOFT);
        snprintf(str, sizeof str, "%.16s", d.when);
        right(FAV_X - 10, y + 26, str, 13, MONO, SOFT);
      } else {
        computer_icon(48, y + 17, p->platform);
        if (category < FIRST_PLATFORM || p->platform == PLATFORM_ATARI) {
          const char *system = d.mode == ATARI_800             ? "Atari 800"
                               : p->platform == PLATFORM_ATARI ? "Atari ST"
                                                               : platform_names[p->platform];
          right(FAV_X - 10, y + 26, system, 13, MONO, SOFT);
        }
      }
      int name_width = tab == HISTORY                                                ? 180
                       : category >= FIRST_PLATFORM && p->platform != PLATFORM_ATARI ? 318
                                                                                     : 240;
      label(84, y + 26, d.name, 16, selected == i ? BOLD : UI, selected == i ? ACCENT : INK,
            name_width);
      int open = tabs_find(d.host, d.port);
      if (open >= 0) rect(66, y + 30, 7, 7, 3, tabs_activity(open) < 0 ? RED : MINT);
      if (d.index >= 0) {
        int hot = target(FAV_X, y + 5, 42, 42, FAVORITE_TARGET + i - first);
        if (hot) rect(FAV_X, y + 6, 40, 40, 4, SUBTLE);
        favorite_disk(FAV_X + 5, y + 11, cfg_favorite[d.index], hot);
      } else
        icon(FAV_X + 10, y + 16, ARROW, SOFT);
    }
    if (n > ROWS) {
      rect(LIST_END + 9, 238, 3, 375, 1, EDGE);
      int thumb = 375 * ROWS / n;
      if (thumb < 15) thumb = 15;
      rect(LIST_END + 9, 238 + (375 - thumb) * first / (n - ROWS), 3, thumb, 1, SOFT);
    }
  }
  card(board_at(selected));
}

static const char *const themes[SIGNAL_THEME_COUNT] = {"Signal", "C64 Blue", "Workbench", "Amber CRT",
                                                       "Green Phosphor"};
static const char *pref_name(int i) {
  switch (i) {
  case BACKUP_LIBRARY:
    return T("Back up library", "Säkerhetskopiera", "Sicherung erstellen");
  case RESTORE_LIBRARY:
    return T("Restore library", "Återställ bibliotek", "Bibliothek laden");
  case RECOVER_TABS:
    return T("Remember open tabs", "Kom ihåg flikar", "Offene Tabs merken");
  case DESKTOP_THEME:
    return T("Desktop theme", "Skrivbordstema", "Desktop-Design");
  case LANGUAGE:
    return T("Interface language", "Gränssnittsspråk", "Sprache");
  case PROFILE:
    return T("Keyboard layout", "Tangentbord", "Tastaturbelegung");
  case ROM:
    return T("C64 character set", "C64-teckenuppsättning", "C64-Zeichensatz");
  case CRT_EFFECTS:
    return T("CRT effects", "CRT-effekter", "CRT-Effekte");
  case RATE:
    return T("Receive speed", "Mottagningshastighet", "Empfangstempo");
  case LETTER_CASE:
    return T("C64 letter case", "C64-bokstavsläge", "C64-Schriftmodus");
  case TERMINAL_MODE:
    return T("Terminal mode", "Terminalläge", "Terminalmodus");
  case SOUND_FX:
    return T("Audio & terminal bell", "Ljud och terminalsignal", "Ton und Terminalglocke");
  case VOLUME:
    return T("Intro music volume", "Introvolym", "Musik beim Start");
  case SEND_DELAY:
    return T("Send delay", "Sändfördröjning", "Sendeverzögerung");
  case ZOOM:
    return T("Zoom", "Zoom", "Zoom");
  case STATUS_LINE:
    return T("Status line & toolbar", "Statusrad och verktyg", "Status- und Werkzeugleiste");
  case AUTO_ZMODEM:
    return T("Auto-start ZMODEM", "Starta ZMODEM automatiskt", "ZMODEM-Autostart");
  case TRANSFER_LOG:
    return T("Transfer log", "Överföringslogg", "Transferprotokoll");
  case LOCAL_ECHO:
    return T("Local echo", "Lokalt eko", "Lokales Echo");
  case COLUMNS:
    return T("Columns", "Kolumner", "Spalten");
  case SCALE:
    return T("Window scaling", "Fönsterskalning", "Skalierung");
  case SPLASH:
    return T("Startup intro", "Intro vid start", "Startanimation");
  case MODEM_FX:
    return T("Simulate dial-up", "Simulera uppringning", "Einwahl simulieren");
  case FULL_WINDOW:
    return T("Fullscreen", "Helskärm", "Vollbild");
  case RECONNECT_DELAY:
    return T("Auto-reconnect", "Återanslut automatiskt", "Autom. Wiederwahl");
  case TITLE_FONT:
    return T("Interface font", "Gränssnittets typsnitt", "Oberflächenschrift");
  case MENU_FONT:
    return T("Classic menu font", "Klassiskt menytypsnitt", "Klassische Menüschrift");
  case INTRO_FONT:
    return T("Intro font", "Introtypsnitt", "Startschrift");
  case ULTIMATE_ADDRESS:
    return "C64 Ultimate";
  case VICE_PATH:
    return T("VICE emulator", "VICE-emulator", "VICE-Emulator");
  case UPLOAD_PATH:
    return T("Upload folder", "Uppladdningar", "Upload-Ordner");
  case DOWNLOAD_PATH:
    return T("Download folder", "Nedladdningar", "Download-Ordner");
  case SEQ_PATH:
    return T("SEQ folder", "SEQ-mapp", "SEQ-Ordner");
  case SCREEN_PATH:
    return T("Screenshot folder", "Skärmbilder", "Screenshot-Ordner");
  case TEXT_MACROS:
    return T("Text macros", "Textmakron", "Textmakros");
  default:
    return "";
  }
}
static const char *enabled_text(int on) { return on ? T("On", "På", "Ein") : T("Off", "Av", "Aus"); }
static int adjustable(int i) { return (i < UPLOAD_PATH && i != TEXT_MACROS) || i == RECOVER_TABS; }
static const char *pref_value(int i) {
  static char number[35];
  switch (i) {
  case LANGUAGE:
    return T("English", "Svenska", "Deutsch");
  case PROFILE:
    return keyfile();
  case ROM:
    return rom_name();
  case CRT_EFFECTS: {
    static const char *modes[] = {"Off",   "Scanlines",     "Glow",         "Scanlines + glow",
                                  "Curve", "Curve + lines", "Curve + glow", "All"};
    return modes[cfg_crt];
  }
  case RATE:
    return rate();
  case LETTER_CASE:
    if (cfg_termmode) return "PETSCII";
    return gfx_get_font() ? T("Lower", "Små", "Klein") : T("Upper", "Stora", "Groß");
  case TERMINAL_MODE:
    return profile_encoding(cfg_display);
  case RECOVER_TABS:
    return enabled_text(cfg_recovery);
  case DESKTOP_THEME:
    return themes[cfg_theme];
  case TITLE_FONT:
    return cfg_mono_ui ? "JetBrains Mono" : "Inter";
  case MENU_FONT:
    return menu_body_name();
  case INTRO_FONT:
    return menu_get_splash_font_name(cfg_splashfont);
  case UPLOAD_PATH:
    return cfg_xferdir;
  case DOWNLOAD_PATH:
    return cfg_dldir;
  case SEQ_PATH:
    return cfg_seqdir;
  case SCREEN_PATH:
    return cfg_screendir;
  case ULTIMATE_ADDRESS:
    return *cfg_ultimate ? cfg_ultimate : T("Set address", "Ange adress", "Adresse eingeben");
  case VICE_PATH:
    return *vice_path() ? vice_path() : T("Set path", "Ange sökväg", "Pfad wählen");
  case TEXT_MACROS:
    return T("Edit", "Ändra", "Bearbeiten");
  case SOUND_FX:
    return enabled_text(cfg_sound);
  case VOLUME:
    snprintf(number, sizeof number, "%d / 128", cfg_musicvolume);
    return number;
  case SEND_DELAY:
    snprintf(number, sizeof number, "%d ms", cfg_senddelay);
    return number;
  case ZOOM:
    snprintf(number, sizeof number, "%dx", cfg_zoom);
    return number;
  case STATUS_LINE:
    return enabled_text(cfg_statusline);
  case AUTO_ZMODEM:
    return enabled_text(cfg_autozmodem);
  case TRANSFER_LOG:
    return enabled_text(cfg_transferlog);
  case LOCAL_ECHO:
    return enabled_text(cfg_localecho);
  case COLUMNS:
    return cfg_columns == 80 ? "80" : "40";
  case SCALE:
    return cfg_smoothscale ? T("Smooth", "Mjuk", "Weich") : T("Crisp", "Skarp", "Scharf");
  case SPLASH:
    return enabled_text(cfg_splash);
  case MODEM_FX:
    return enabled_text(cfg_modem);
  case FULL_WINDOW:
    return enabled_text(cfg_fullscreen);
  case RECONNECT_DELAY:
    if (!cfg_reconnect) return enabled_text(0);
    snprintf(number, sizeof number, "%d s", cfg_reconnect);
    return number;
  default:
    return "";
  }
}
static const char *file_name(int item) {
  switch (item) {
  case NEW_IMAGE:
    return T("New disk image", "Ny diskavbild", "Neues Diskettenimage");
  case SCENE_LIBRARY:
    return T("Scene Library", "Scenbibliotek", "Scene-Bibliothek");
  case BROWSE_DISKS:
    return T("Browse or mount disk", "Bläddra eller montera disk", "Disk öffnen oder einbinden");
  case UNMOUNT:
    return T("Unmount disk", "Mata ut disk", "Disk auswerfen");
  case LOAD_SEQ:
    return T("Load SEQ file", "Läs in SEQ-fil", "SEQ-Datei laden");
  case POST_SEQ:
    return T("Post SEQ to BBS", "Skicka SEQ till BBS", "SEQ an BBS senden");
  case CHECK_LINK:
    return T("Check C64 link", "Testa C64-anslutning", "C64-Verbindung prüfen");
  case SAVE_SEQ:
    return T("Save screen as SEQ", "Spara skärmen som SEQ", "Bildschirm als SEQ speichern");
  default:
    return "";
  }
}
static void files_panel(void) {
  const char *formats[] = {"D64", "D71", "D81"};
  const char *models[] = {"1541   35", "1571   70", "1581   80"};
  int mounted = path_is_disk_image(cfg_dldir);
  rect(SIDE - 1, 89, 330, 527, 6, PANEL);
  scene_title(SIDE + 21, 128, file_name(NEW_IMAGE), 292, PEACH);
  TXT(SIDE + 21, 160,
      T("Choose a format or press 1, 2 or 3", "Välj format eller tryck 1, 2 eller 3",
        "Format wählen oder 1, 2, 3 drücken"),
      15, UI, DIM);
  for (int i = 0; i < 3; i++) {
    int y = 189 + 70 * i;
    int hot = target(SIDE + 20, y, 288, 60, DISK_TYPE + i);
    panel(SIDE + 20, y, 288, 60, 8, hot ? ACCENT : EDGE, hot ? SUBTLE : BASE);
    disk(SIDE + 33, y + 15, i);
    TXT(SIDE + 78, y + 30, formats[i], 18, BOLD, hot ? ACCENT : INK);
    TXT(SIDE + 141, y + 30, models[i], 13, MONO, DIM);
    TXT(SIDE + 217, y + 30, T("tracks", "spår", "Spuren"), 13, UI, DIM);
    icon(SIDE + 276, y + 20, ARROW, DIM);
  }
  rect(SIDE + 20, 413, 288, 1, 0, EDGE);
  TXT(SIDE + 21, 444, T("Download target", "Nedladdningsmål", "Downloadziel"), 17, BOLD, INK);
  char path[260];
  size_t home = cfg_homedir ? strlen(cfg_homedir) : 0;
  if (home && !strncmp(cfg_dldir, cfg_homedir, home) &&
      (!cfg_dldir[home] || cfg_dldir[home] == '/' || cfg_dldir[home] == '\\'))
    snprintf(path, sizeof path, "~%s", cfg_dldir + home);
  else
    snprintf(path, sizeof path, "%s", cfg_dldir);
  label(SIDE + 21, 475, path, 14, MONO, MINT, 286);
  label(SIDE + 21, 510,
        mounted ? T("Disk mounted", "Disk monterad", "Disk eingebunden")
                : T("Local folder", "Lokal mapp", "Lokaler Ordner"),
        14, UI, DIM, 286);
  primary(T("Browse files", "Bläddra bland filer", "Dateien durchsuchen"));
}
static void more(void) {
  int i;
  const char *hint =
      tab == SESSION ? T("Choose an action", "Välj en åtgärd", "Aktion auswählen")
                     : T("Use left and right to change a setting.", "Ändra med vänster- och högerpil.",
                         "Mit Links und Rechts die Einstellung ändern.");
  if (tab == SETTINGS && !adjustable(selected))
    hint = T("Press Enter to edit.", "Tryck Enter för att ändra.", "Enter zum Bearbeiten.");
  if (tab == SETTINGS && selected == VOLUME)
    hint = T("Applies to the startup intro when audio is enabled.",
             "Gäller startintrot när ljud är på.", "Für die Startmusik bei aktiviertem Ton.");
  if (tab == SETTINGS && selected == SOUND_FX)
    hint = T("Controls app audio, including the BBS bell.", "Styr ljud, även BBS-signalen.",
             "Steuert Ton und Terminalglocke.");
  if (tab == SETTINGS && selected == MODEM_FX)
    hint = T("Esc cancels typing or skips the modem sound.",
             "Esc avbryter inmatning eller hoppar över ljudet.",
             "Esc bricht die Eingabe ab oder überspringt den Ton.");
  if (tab == SETTINGS && selected == CRT_EFFECTS)
    hint = T("Cycle through scanlines, glow and curvature.",
             "Växla mellan skanningslinjer, glöd och kurvatur.",
             "Scanlines, Leuchten und Wölbung kombinieren.");
  if (tab == SETTINGS && selected == RATE)
    hint = T("Local receive limit. The board may send more slowly.", "Lokal gräns för mottagning.",
             "Lokale Grenze für den Empfang.");
  if (tab == SESSION && selected == WAR_DIALER)
    hint = T("Eight fictional lines. Offline sound demo.", "Åtta fiktiva linjer. Lokal ljuddemo.",
             "Acht fiktive Anschlüsse. Offline-Demo.");
  if (tab == SESSION && selected == CAPTURE)
    hint = T("Log timestamped terminal data to a .txt file.", "Logga terminalen med tid i en .txt-fil.",
             "Terminaldaten mit Zeitstempel in .txt speichern.");
  if (tab == FILES)
    hint = selected == CHECK_LINK ? T("Ultimate hardware. Browse files and press F9 to send.",
                                      "Ultimate. Öppna filvyn och skicka med F9.",
                                      "Ultimate. Im Dateibrowser mit F9 senden.")
           : selected == LOAD_SEQ
               ? T("Show PETSCII locally. No bytes sent.", "Visa PETSCII lokalt. Inget skickas.",
                   "PETSCII lokal anzeigen. Kein Versand.")
           : selected == POST_SEQ      ? T("Choose a file and speed to send. Esc cancels.",
                                           "Välj fil och hastighet. Esc avbryter.",
                                           "Datei und Tempo wählen. Esc bricht ab.")
           : selected == SCENE_LIBRARY ? T("Search local disks, demos, music and text.",
                                           "Sök lokala diskar, demon, musik och text.",
                                           "Lokale Disks, Demos, Musik und Texte suchen.")
           : selected == BROWSE_DISKS
               ? T("V validates, L locks, X extracts, I shows disk info",
                   "V validerar, L låser, X extraherar, I visar info",
                   "V prüfen, L sperren, X entpacken, I Disk-Info")
               : T("Disk images and sequential files", "Diskavbilder och SEQ-filer",
                   "Diskettenimages und SEQ-Dateien");
  scene_title(30, 110, tab_name(tab), 308, tab == SETTINGS ? 0xff92bd : tab == FILES ? PEACH : VIOLET);
  label(30, 158, hint, 15, UI, DIM, 544);
  if (tab == SETTINGS || (tab == SESSION && !testing)) {
    int tools = tab == SESSION;
    int group = tools ? tool_group(selected) : group_for(selected);
    const char *sections[] = {T("Connection", "Anslutning", "Verbindung"),
                              T("Sessions & macros", "Samtal och makron", "Sitzungen & Makros"),
                              T("Scene & radio", "Scen och radio", "Szene und Radio"),
                              T("Help & app", "Hjälp och app", "Hilfe und App")};
    const enum Icon tool_icons[] = {TERMINAL, COPY, RADIO_ICON, BOARDS};
    const char *settings[] = {T("Language & input", "Språk och inmatning", "Sprache und Eingabe"),
                              T("Terminal", "Terminal", "Terminal"),
                              T("Display", "Bildskärm", "Anzeige"),
                              T("Audio & startup", "Ljud och start", "Ton und Start"),
                              T("Transfers & folders", "Överföring och mappar", "Transfer und Ordner"),
                              T("Devices & sessions", "Enheter och samtal", "Geräte & Sitzungen")};
    const enum Icon settings_icons[] = {TOOLS, TERMINAL, SLIDERS, BOLT, FOLDER, TERMINAL};
    const char **names = tools ? sections : settings;
    const enum Icon *icons = tools ? tool_icons : settings_icons;
    Uint32 colors[] = {MINT, VIOLET, PEACH, ACCENT, PEACH, MINT};
    rect(SIDE - 1, 89, 330, 527, 6, PANEL);
    TXT(SIDE + 28, 128, T("Sections", "Grupper", "Bereiche"), 17, BOLD, INK);
    for (i = 0; i < (tools ? TOOL_GROUPS : GROUPS); i++) {
      int y = 161 + i * 57, hot = target(SIDE + 16, y, 296, 53, GROUP_TARGET + i);
      Uint32 c = i == group ? ACCENT : hot ? INK : DIM;
      if (i == group || hot) rect(SIDE + 16, y, 296, 53, 4, i == group ? SELECTED : SUBTLE);
      icon(SIDE + 29, y + 17, icons[i], i == group ? ACCENT : colors[i]);
      label(SIDE + 61, y + 28, names[i], 16, BOLD, c, 232);
    }
    rect(SIDE + 20, 509, 288, 1, 0, EDGE);
    TXT(SIDE + 26, 562, T("Change section", "Byt grupp", "Bereich wechseln"), 14, UI, DIM);
    right(SIDE + 302, 562, "PgUp / PgDn", 13, MONO, SOFT);
    if (tools && group == tool_group(DIAL)) {
      modem_panel(SIDE + 21, 396, net_connected(), net_is_tls(), cfg_sound);
      if (!net_connected()) {
        int hot = target(SIDE + 20, 451, 288, 46, PLAY_MODEM);
        icon(SIDE + 24, 464, SPEAKER, hot ? INK : PEACH);
        label(SIDE + 54, 474, T("Hear the handshake", "Lyssna på modemet", "Modem anhören"), 15, BOLD,
              hot ? INK : DIM, 226);
        icon(SIDE + 280, 464, ARROW, hot ? INK : SOFT);
      }
    }
    if (tools && net_connected()) {
      int hot = target(SIDE + 20, 454, 288, 46, DISCONNECT_TOOL);
      panel(SIDE + 20, 454, 288, 46, 7, hot ? RED : OUTLINE, 0x2a1929);
      icon(SIDE + 33, 467, HANGUP, RED);
      label(SIDE + 68, 477, dial_name(), 16, BOLD, RED, 175);
      right(SIDE + 292, 477, "F2", 14, CODE, INK);
    }
    if (!tools && group == group_for(MODEM_FX)) {
      int hot = target(30, 522, 544, 64, PLAY_MODEM);
      panel(30, 522, 544, 64, 5, hot ? ACCENT : OUTLINE, PANEL);
      icon(48, 544, TERMINAL, ACCENT);
      TXT(82, 554, T("Preview dial-up", "Förhandslyssna", "Modem anhören"), 17, BOLD, INK);
      right(457, 554, "ATDT  /  13.5 s", 14, MONO, MINT);
      keycap(471, 554, T("Space", "Mellanslag", "Leertaste"));
    }
  }
  int end = tab == SETTINGS  ? group_start[group_for(selected) + 1]
            : tab == SESSION ? tool_start[tool_group(selected) + 1]
                             : total();
  for (i = first; i < end && i < first + (tab == FILES ? FILECOUNT : ROWS); i++) {
    int y = row_y(i);
    const char *s = tab == SESSION ? tool_name(i) : tab == FILES ? file_name(i) : pref_name(i);
    row_bg(i, y);
    label(48, y + 28, s, 16, i == selected ? BOLD : UI, i == selected ? ACCENT : INK,
          tab == SETTINGS ? 225 : 338);
    if (tab == SETTINGS) {
      const char *v = pref_value(i);
      if (measure(v, 15, MONO) < 212)
        right(519, y + 28, v, 15, MONO, DIM);
      else
        label(307, y + 28, v, 15, MONO, DIM, 212);
      if (adjustable(i) && (selected == i || hovering == ROW_ID + i - first))
        icon(281, y + 18, BACK, DIM);
    } else if (tab == FILES) {
      const char *tag[] = {"Esc N", "B", "G", "U", "Esc L", "Esc P", "Esc S", "C"};
      right(519, y + 28, tag[i], 14, MONO, i == POST_SEQ ? ACCENT : DIM);
    } else if (i == DIAL)
      right(519, y + 28, "F10", 14, CODE, MINT);
    else if (i == HELP_VIEW)
      right(519, y + 28, "?", 14, CODE, MINT);
    else if (tool_keys[i] >= SDLK_a && tool_keys[i] <= SDLK_z) {
      char key[6];
      snprintf(key, sizeof key, "%s%c",
               i == TEST || i == SEND_MACRO || i == WAR_DIALER || i == BBS_RADIO ? "" : "Esc ",
               toupper(tool_keys[i]));
      right(519, y + 28, key, 14, MONO, i == TRANSFER && net_connected() ? MINT : DIM);
    }
    if (selected == i || hovering == ROW_ID + i - first)
      icon(536, y + 18, ARROW, i == selected ? ACCENT : SOFT);
  }
  if (tab == FILES) {
    files_panel();
    return;
  }
  if (tab == SETTINGS || !testing) return;
  rect(SIDE - 1, 89, 330, 527, 6, PANEL);
  TXT(SIDE + 22, 125, T("Keyboard monitor", "Tangenttest", "Tastaturtest"), 22, BOLD, INK);
  TXT(SIDE + 22, 160,
      T("Local only. No bytes sent.", "Lokalt test. Inget skickas.", "Lokal. Keine Datenübertragung."),
      15, UI, DIM);
  rect(SIDE + 22, 197, 284, 100, 8, BASE);
  label(SIDE + 38, 228,
        testing ? T("PRESS A KEY", "TRYCK PÅ EN TANGENT", "TASTE DRÜCKEN")
                : T("MONITOR PAUSED", "TEST PAUSAT", "TEST PAUSIERT"),
        14, MONO, testing ? MINT : SOFT, 254);
  label(SIDE + 38, 265, *probe ? probe : "--", 18, MONO, INK, 254);
  detail(333, "RUN / STOP", "Tab");
  detail(369, "C=", "Alt");
  detail(405, "CLR", "Shift + Home");
  detail(441, "INST", "Shift + Backspace");
  rect(SIDE + 22, 470, 284, 1, 0, EDGE);
  TXT(SIDE + 22, 499,
      T("Esc leaves the keyboard test.", "Esc avslutar testet.", "Esc beendet den Test."), 15, UI, DIM);
  primary(testing ? T("Finish test", "Avsluta test", "Test beenden") : tool_name(TEST));
}

static int commands;
static const SDLKey esc_keys[] = {SDLK_t, SDLK_n, SDLK_l, SDLK_p, SDLK_f, SDLK_SLASH};
enum { ESC_COUNT = sizeof esc_keys / sizeof *esc_keys };
static void command_hints(void) {
  const char *keys[ESC_COUNT] = {"[T] [F4]", "[N]", "[L]", "[P]", "[F]", "[/]"};
  const char *names[ESC_COUNT] = {tool_name(TRANSFER),
                                  T("New disk", "Ny disk", "Neue Disk"),
                                  T("Load SEQ", "Läs SEQ", "SEQ laden"),
                                  T("Post SEQ", "Skicka SEQ", "SEQ senden"),
                                  pref_name(FULL_WINDOW),
                                  T("Search", "Sök", "Suche")};
  int width[ESC_COUNT], key_width[ESC_COUNT], remaining = 924 - 87;
  keycap(30, 651, "Esc");
  for (int i = 0; i < ESC_COUNT; i++) {
    key_width[i] = measure(keys[i], 15, CODE);
    width[i] = key_width[i] + 7 + measure(names[i], 15, UI);
    remaining -= width[i];
  }
  int x = 87, gap = remaining / (ESC_COUNT - 1);
  for (int i = 0; i < ESC_COUNT; i++) {
    int hot = target(x - 7, 635, width[i] + 14, 34, ESC_ACTION + i);
    int online = !i && net_connected();
    if (hot || online)
      panel(x - 7, 636, width[i] + 14, 31, 6, hot ? MINT : SELECT_EDGE, hot ? SUBTLE : SELECTED);
    TXT(x, 651, keys[i], 15, CODE, hot ? INK : ACCENT);
    TXT(x + key_width[i] + 7, 651, names[i], 15, UI, hot || online ? MINT : INK);
    x += width[i] + gap;
  }
}
static void hints(void) {
  int online = net_connected();
  int help = tab < SESSION && !*query && !online;
  const char *keys[] = {online ? "F2" : "Tab", "F4", help ? "?" : "Esc"};
  const char *names[] = {online ? dial_name() : T("Switch view", "Byt vy", "Ansicht"),
                         tool_name(TRANSFER),
                         tab >= SESSION || testing ? T("Back", "Tillbaka", "Zurück")
                         : *query                  ? T("Clear", "Rensa", "Löschen")
                         : online                  ? "Terminal"
                                                   : T("Help", "Hjälp", "Hilfe")};
  rect(0, 630, 960, 1, 0, 0x302a51);
  if (commands && !notice) {
    command_hints();
    return;
  }
  if (hovering == SHOW_ABOUT) {
    TXT(30, 651, "CGTERM.NFO", 15, CODE, MINT);
    TXT(145, 651, T("About CGTerm", "Om CGTerm", "Über CGTerm"), 15, UI, DIM);
    return;
  }
  if (hovering == BOARD_DETAILS) {
#ifdef __APPLE__
    keycap(30, 651, "Cmd+I");
#else
    keycap(30, 651, "Ctrl+I");
#endif
    TXT(108, 651, T("Board details", "BBS-detaljer", "Boarddetails"), 15, UI, DIM);
    return;
  }
  if (hovering == ADD_BOARD) {
#ifdef __APPLE__
    keycap(30, 651, "Cmd+N");
#else
    keycap(30, 651, "Ctrl+N");
#endif
    TXT(108, 651, T("Add a board", "Lägg till BBS", "Board hinzufügen"), 16, UI, INK);
    return;
  }
  if (hovering >= FAVORITE_TARGET && hovering < FAVORITE_TARGET + ROWS) {
#ifdef __APPLE__
    keycap(30, 651, "Cmd+D");
#else
    keycap(30, 651, "Ctrl+D");
#endif
    TXT(108, 651, T("Toggle favorite", "Ändra favorit", "Favorit umschalten"), 16, UI, DIM);
    return;
  }
  if (hovering == BOARD_NOTES) {
#ifdef __APPLE__
    keycap(30, 651, "Cmd+E");
#else
    keycap(30, 651, "Ctrl+E");
#endif
    TXT(108, 651, T("Board notes", "Anteckningar", "Notizen"), 16, UI, DIM);
    return;
  }
  if (hovering == ACCOUNT) {
    keycap(30, 651, "F9");
    TXT(77, 651, login_title(), 16, UI, DIM);
    return;
  }
  if (hovering == GALLERY_TOGGLE) {
    keycap(30, 651, "Ctrl+G");
    TXT(120, 651, gallery() ? T("List view", "Listvy", "Liste") : T("Gallery", "Galleri", "Galerie"),
        15, UI, DIM);
    return;
  }
  if (hovering == PHOTO) {
    keycap(30, 651, "F6");
    TXT(77, 651, T("Manage board thumbnail", "Hantera miniatyr", "Vorschaubild verwalten"), 16, UI,
        DIM);
    return;
  }
  if (notice || testing || quick) {
    const char *s = notice    ? notice
                    : testing ? T("Keyboard test active. Press Esc to finish.",
                                  "Test pågår. Avsluta med Esc.", "Test aktiv. Mit Esc beenden.")
                              : T("Enter to dial     Tab for mode     Esc to cancel",
                                  "Enter ansluter     Tab byter läge     Esc avbryter",
                                  "Enter verbindet     Tab wechselt Modus     Esc bricht ab");
    TXT(30, 651, s, 16, UI, notice == saved_board ? ACCENT : notice ? RED : DIM);
    return;
  }
  const Releases *latest = releases_latest();
  int newer = latest->newer_stable || latest->newer_beta;
  int over = target(584, 634, 202, 34, OPEN_UPDATES);
  const char *updates = newer ? T("Update available", "Ny version finns", "Update verfügbar")
                        : releases_state() == RELEASE_CHECKING
                            ? T("Checking...", "Söker...", "Prüfe...")
                            : T("Updates", "Uppdateringar", "Updates");
  if (over || newer) rect(584, 635, 202, 32, 4, newer ? SELECTED : SUBTLE);
  TXT(594, 651, "F11", 13, CODE, newer ? ACCENT : MINT);
  label(632, 651, updates, 14, UI, newer || over ? ACCENT : DIM, 151);
  if (tab < SESSION) {
    int hot = target(385, 634, 186, 34, PALETTE_TARGET);
#ifdef __APPLE__
    const char *hint = "Cmd+K";
#else
    const char *hint = "Ctrl+K";
#endif
    TXT(393, 651, hint, 13, CODE, hot ? INK : MINT);
    TXT(460, 651, T("Commands", "Kommandon", "Befehle"), 14, UI, hot ? ACCENT : DIM);
  }
  /* Keep the actions relevant to this view, with the full Esc command
   * strip available on entry from the terminal. */
  int x = 30;
  for (int i = 0; i < 3; i++) {
    int w = measure(keys[i], 13, CODE) + 12 + measure(names[i], 14, UI);
    if (i == 2) x = 930 - w;
    int hot = target(x - 6, 635, w + 12, 33, SHORTCUT + i);
    Uint32 ink = i == 0 && online ? RED : i == 1 && online ? MINT : hot ? ACCENT : DIM;
    TXT(x, 651, keys[i], 13, CODE, hot ? INK : online && i < 2 ? ink : MINT);
    TXT(x + measure(keys[i], 13, CODE) + 12, 651, names[i], 14, UI, hot ? INK : ink);
    x += w + 42;
  }
}
/* The dock has a separate canvas. Playback only repaints this strip. */
enum { DOCK_HEIGHT = 64, PLAYER_X = 252 };
typedef struct {
  int x, end, meter, speaker, volume, width, stop;
} PlayerLayout;
static PlayerLayout player_layout(int compact) {
  if (!compact) return (PlayerLayout){0, 960, 356, 618, 654, 112, 832};
  int end = net_connected() ? 800 : 906;
  return (PlayerLayout){PLAYER_X, end, PLAYER_X + 202, end - 190, end - 158, 72, end - 44};
}
static int dock_height;
static unsigned last_frame;
static int playing(void) { return *signal_track() || radio_info().state != RADIO_OFF; }
static void player_strip(int compact, RadioInfo r) {
  PlayerLayout a = player_layout(compact);
  int y = compact ? 21 : 32, left = a.x + (compact ? 10 : 60);
  int live = r.state == RADIO_LIVE, error = r.state == RADIO_ERROR;
  const RadioStation *station = &stations[r.station];
  rect(a.x, 0, a.end - a.x, y * 2, 0, 0x100d2b);
  copper(a.x, 0, a.end - a.x, VIOLET);
  if (!compact) {
    panel(17, 13, 36, 38, 5, SELECT_EDGE, SELECTED);
    icon(25, 22, RADIO_ICON, ACCENT);
  } else
    rect(a.x, 6, 1, 30, 0, OUTLINE);
  char source[80], vol[12];
  snprintf(source, sizeof source, "%s%s",
           compact ? ""
           : live  ? "LIVE   /   "
                   : "BBS RADIO   /   ",
           station->host);
  if (*signal_track())
    snprintf(source, sizeof source, "%s",
             T("LOCAL   /   TRACKER", "LOKALT   /   MODUL", "LOKAL   /   MODUL"));
  label(left, y - (compact ? 9 : 11), source, compact ? 12 : 14, CODE, error ? RED : ACCENT,
        a.meter - left - 5);
  const char *song = *signal_track() ? signal_track()
                     : error         ? T("Unavailable", "Ej tillgänglig", "Nicht verfügbar")
                     : !live         ? T("Buffering...", "Buffrar...", "Puffern...")
                     : *r.title      ? r.title
                                     : station->name;
  label(left, y + (compact ? 8 : 11), song, compact ? 14 : 16, BOLD, INK, a.meter - left - 7);
  draw_spectrum(a.meter, compact ? 4 : 10, a.speaker - a.meter - 15, compact ? 32 : 44);
  icon(a.speaker, y - 10, r.volume ? SPEAKER : MUTED, r.volume ? MINT : RED);
  rect(a.volume, y - 2, a.width, 4, 2, OUTLINE);
  int fill = (a.width * r.volume + 50) / 100;
  rect(a.volume, y - 2, fill, 4, 2, MINT);
  rect(a.volume + fill - 4, y - 6, 9, 12, 4, INK);
  snprintf(vol, sizeof vol, "%d%%", r.volume);
  right(a.stop - (compact ? 6 : 14), y, vol, compact ? 12 : 15, MONO, DIM);
  panel(a.stop, y - 15, compact ? 34 : 99, 30, 5, OUTLINE, SUBTLE);
  if (error)
    icon(a.stop + 7, y - 10, CROSS, RED);
  else
    rect(a.stop + 12, y - 5, 10, 10, 1, INK);
  if (!compact)
    label(a.stop + 31, y, error ? T("Close", "Stäng", "Schließen") : T("Stop", "Stoppa", "Stopp"), 14,
          BOLD, INK, 65);
}
static void player_click(int compact, int x, int y, int button) {
  PlayerLayout a = player_layout(compact);
  int center = compact ? 21 : 32;
  if (button == 4 || button == 5)
    radio_volume(radio_info().volume + (button == 4 ? 5 : -5));
  else if (button == SDL_BUTTON_LEFT) {
    if (x < a.speaker - 9)
      signal_radio();
    else if (abs(y - center) <= 16) {
      if (x < a.volume - 7)
        radio_toggle_mute();
      else if (x < a.volume + a.width + 8)
        radio_volume(((x - a.volume) * 100 + a.width / 2) / a.width);
      else if (x >= a.stop && x < a.stop + (compact ? 34 : 99)) {
        signal_track_stop();
        radio_stop();
      }
    }
  }
  signal_track_volume();
}
static void draw_dock(SDL_Surface *s) {
  if (!dock_height || !paint_begin(s->w, dock_height, 2)) return;
  player_strip(0, radio_info());
  paint_end(s, s->h - dock_height);
  SDL_UpdateRect(s, 0, s->h - dock_height, s->w, dock_height);
  last_frame = timer_get_ticks();
}
/* Only one name moves at a time. Hold each end long enough to read it.
 * The 40 ms status clock is shared with the radio, even with audio off. */
static struct {
  int tab, distance, offset;
  Uint32 started;
  char name[256];
} marquee = {.tab = -1};
static int tab_offset(Uint32 elapsed, int distance) {
  if (distance <= 0) return 0;
  Uint32 t = elapsed % (1200u + 40u * distance + 1400u);
  if (t <= 1200) return 0;
  int pixels = (t - 1200) / 40;
  return pixels < distance ? pixels : distance;
}
void orbit_radio_tick(void) {
  if (replay_active()) {
    Uint32 now = SDL_GetTicks();
    if (!net_connected() || kbd_focus != FOCUS_TERM || login_active() || macro_play ||
        clipboard_paste_pending() || !gfx_status_enabled())
      replay_stop(now);
    else
      replay_sample(now);
    if (!replay_active()) gfx_status_refresh();
  }
  static int visible;
  if (timer_get_ticks() - last_frame < 40) return;
  last_frame = timer_get_ticks();
  vice_poll();
  int on = playing();
  int offset = tab_offset(last_frame - marquee.started, marquee.distance);
  if (on || visible || offset != marquee.offset) gfx_status_refresh();
  marquee.offset = offset;
  visible = on;
}
static int draw(void) {
  SDL_Surface *s = SDL_GetVideoSurface();
  if (!s) return 0;
  dock_height = playing() ? s->w * DOCK_HEIGHT / 960 : 0;
  if (!paint_begin(s->w, s->h - dock_height, 0)) return 0;
  ntargets = 0;
  header();
  if (tab < SESSION)
    directory();
  else
    more();
  hints();
  paint_end(s, 0);
  draw_dock(s);
  return 1;
}

static void action(SDLKey key) {
  SDL_keysym sym;
  memset(&sym, 0, sizeof(sym));
  sym.sym = key;
  if (key == SDLK_F8) {
    extern struct menu termmenu[];
    menu_print_menu(termmenu);
    menu_show();
    kbd_focus = FOCUS_MENU;
  } else
    ui_metakey(&sym);
}
static void toggle_capture(void) {
  if (session_capture_active())
    session_capture_close();
  else if (!session_capture_open(cfg_logfile))
    menu_draw_message_timed(
        T("Could not open capture file.", "Kunde inte öppna loggen.", "Mitschnitt fehlgeschlagen."),
        2200);
}
/* Status and controls occupy their own rows. Cache the strip during a burst
 * of incoming data, but invalidate it on every state change or resize. */
/* One physical row swaps between session tools and board keys. Pass each
 * click through kbd_getkey's real translation, including Shift and Ctrl.
 * No generated key remains queued for a later connection. */
static int key_row;
typedef struct {
  const char *name;
  SDLKey key;
  SDLMod mod;
} SoftKey;
static const SoftKey c64[] = {{"F1", SDLK_F1, 0},
                              {"F2", SDLK_F2, 0},
                              {"F3", SDLK_F3, 0},
                              {"F4", SDLK_F4, 0},
                              {"F5", SDLK_F5, 0},
                              {"F6", SDLK_F6, 0},
                              {"F7", SDLK_F7, 0},
                              {"F8", SDLK_F8, 0},
                              {"STOP", SDLK_TAB, 0},
                              {"DEL", SDLK_BACKSPACE, 0},
                              {"INST", SDLK_DELETE, 0},
                              {"HOME", SDLK_HOME, 0},
                              {"CLR", SDLK_HOME, KMOD_LSHIFT}};
static const SoftKey ata[] = {{"UP", SDLK_UP, 0},
                              {"DOWN", SDLK_DOWN, 0},
                              {"LEFT", SDLK_LEFT, 0},
                              {"RIGHT", SDLK_RIGHT, 0},
                              {"CLR", SDLK_HOME, 0},
                              {"TAB", SDLK_TAB, 0},
                              {"BS", SDLK_BACKSPACE, 0},
                              {"DEL", SDLK_DELETE, 0},
                              {"INS", SDLK_INSERT, 0},
                              {"DEL L", SDLK_DELETE, KMOD_LSHIFT},
                              {"INS L", SDLK_INSERT, KMOD_LSHIFT},
                              {"EOL", SDLK_RETURN, 0},
                              {"ESC", SDLK_ESCAPE, KMOD_LCTRL}};
static const SoftKey ansi[] = {{"F1", SDLK_F1, 0},
                               {"F2", SDLK_F2, 0},
                               {"F3", SDLK_F3, 0},
                               {"F4", SDLK_F4, 0},
                               {"F5", SDLK_F5, 0},
                               {"F6", SDLK_F6, 0},
                               {"F7", SDLK_F7, 0},
                               {"F8", SDLK_F8, 0},
                               {"F9", SDLK_F9, 0},
                               {"F10", SDLK_F10, 0},
                               {"F11", SDLK_F11, 0},
                               {"F12", SDLK_F12, 0},
                               {"ESC", SDLK_ESCAPE, KMOD_LCTRL}};
enum { BAR_BOARDS, BAR_TRANSFER, BAR_FILES, BAR_COPY, BAR_PHOTO, BAR_TOOLS, BAR_RADIO, BAR_COUNT };
static int tool_edge(int i, int compact) {
  static const int edges[] = {0, 106, 228, 324, 432, 574, 684, 800};
  return compact ? i * 42 : edges[i] * (net_connected() ? 800 : 906) / 800;
}
static void session_tools(int compact) {
  static const enum Icon shapes[] = {BOARDS, DOWNLINK, FOLDER, COPY, CAMERA, TOOLS, RADIO_ICON};
  int online = net_connected();
  const char *names[] = {tab_name(DIRECTORY),
                         online ? tool_name(TRANSFER) : tab_name(HISTORY),
                         tab_name(FILES),
                         T("Copy", "Kopiera", "Kopieren"),
                         online ? photo_name() : tab_name(SETTINGS),
                         tab_name(SESSION),
                         "Radio"};
  for (int i = 0; i < (compact ? BAR_RADIO : BAR_COUNT); i++) {
    int x = tool_edge(i, compact), w = tool_edge(i + 1, compact) - x;
    int ready = i == BAR_TRANSFER && online;
    enum Icon glyph = !online && i == BAR_TRANSFER ? CLOCK
                      : !online && i == BAR_PHOTO  ? SLIDERS
                                                   : shapes[i];
    int size = 14;
    while (!compact && size > 12 && measure(names[i], size, UI) + 35 > w)
      --size;
    int width = compact ? 0 : measure(names[i], size, UI) + 26;
    int offset = compact ? 11 : (w - width) / 2;
    if (offset < 6) offset = 6;
    if (ready) panel(x + 3, 5, w - 6, 32, 6, 0x28586a, 0x103044);
    const Uint32 inks[] = {ACCENT, MINT, PEACH, VIOLET, 0xff95bc, 0xffe499, MINT};
    icon(x + offset, 11, glyph, inks[i]);
    if (!compact) label(x + offset + 26, 21, names[i], size, UI, ready ? MINT : INK, w - offset - 29);
    if (i && !compact) rect(x, 12, 1, 18, 0, EDGE);
  }
  if (compact) player_strip(1, radio_info());
}
static int key_stride(void) { return net_connected() ? 60 : 68; }
static const int offer_x[] = {330, 480, 640, 800};
static void offer_strip(void) {
  const int *xs = offer_x;
  int y = 21;
  const char *choices[] = {T("Preview", "Förhandsvisa", "Vorschau"),
                           T("Ask next time", "Fråga nästa gång", "Nächstes Mal"),
                           T("No thanks", "Nej tack", "Nein danke")};
  icon(16, y - 10, CAMERA, ACCENT);
  label(48, y, T("Create a thumbnail?", "Skapa miniatyr?", "Vorschaubild erstellen?"), 16, BOLD, INK,
        xs[0] - 53);
  for (int i = 0; i < 3; i++) {
    int w = xs[i + 1] - xs[i] - 6;
    rect(xs[i], y - 13, w, 26, 5, i ? SUBTLE : ACCENT);
    TXT(xs[i] + (w - measure(choices[i], 15, UI)) / 2, y, choices[i], 15, UI, i ? INK : BLACK);
  }
}

static int has_tabs(void) { return net_connected() || tabs_count() > 1; }
enum { STRIP_LEFT = 8, STRIP_CLOSE = MAX_BOARD_TABS, STRIP_ADD = 2 * MAX_BOARD_TABS };
static int drag = -1, strip_hover = -1;

static int tab_width(void) {
  /* Stable positions while hovering, switching or receiving data. */
  static const int widths[MAX_BOARD_TABS] = {250, 245, 190, 150};
  return widths[tabs_count() - 1];
}
static int plus_x(void) { return STRIP_LEFT + 4 + tab_width() * tabs_count(); }
static int strip_hit(int x) {
  if (x >= plus_x() && x < plus_x() + 28) return STRIP_ADD;
  int w = tab_width(), dx = x - STRIP_LEFT;
  if (dx < 0 || dx >= w * tabs_count() || dx % w >= w - 4) return -1;
  return dx / w + (dx % w >= w - 32 ? STRIP_CLOSE : 0);
}
static void strip_pointer(int hit) {
  if (strip_hover != hit) {
    strip_hover = hit;
    gfx_status_refresh();
  }
}
static const char *bps(void) {
  static char value[64];
  int numeric = atoi(rate());
  if (numeric)
    snprintf(value, sizeof value, "BPS: %d", numeric);
  else
    snprintf(value, sizeof value, "BPS: %s", rate());
  return value;
}
/* Reserve space for the log/record indicator even at four sessions. */
static void strip_info(int left, int end) {
  const char *transport = net_connected() ? (net_is_tls() ? "TLS" : "TCP") : state();
  int available = end - left;
  if (strip_hover == STRIP_ADD && available >= 120) {
    label(left, 57, T("Open Boards", "Öppna BBS:er", "Boards öffnen"), 13, CODE, ACCENT, available);
    return;
  }
  const char *speed = bps();
  Uint32 lamp = !net_connected() ? SOFT : net_is_tls() ? ACCENT : PEACH;
  Uint32 color = platform_color(profiles[cfg_display].platform);
  char mode[48];
  snprintf(mode, sizeof mode, "%s %dx%d", profile_encoding(cfg_display), cfg_columns, cfg_rows);
  int size = 13;
  int room =
      measure(transport, size, CODE) + measure(mode, size, MONO) + measure(speed, size, MONO) + 48;
  if (room > available) size = 12;
  int wire = measure(transport, size, CODE) + 14, rate_width = measure(speed, size, MONO);
  int gap = 14;
  int info_width = measure(mode, size, MONO) + gap + rate_width;
  int x = end - wire - gap - info_width;
  if (x < left) {
    /* Keep a predictable target area for the tabs. Stack the readout when
     * needed and give a session indicator priority during logging. */
    int width = available - wire - 6;
    if (width < measure(mode, size, MONO))
      snprintf(mode, sizeof mode, "%s", profile_encoding(cfg_display));
    int stacked = width >= measure(mode, size, MONO) && available >= rate_width;
    int y = stacked ? 50 : 57;
    int start = stacked ? end - measure(mode, size, MONO) - wire - 6 : end - wire;
    if (start < left) start = left;
    label(start, y, transport, size, CODE, lamp, available);
    if (stacked) {
      right(end, y, mode, size, MONO, color);
      right(end, 64, speed, size, MONO, DIM);
    }
    return;
  }
  rect(x, 48, wire, 18, 3, !net_connected() ? SUBTLE : net_is_tls() ? 0x123a37 : 0x40293a);
  label(x + 7, 57, transport, size, CODE, lamp, wire - 12);
  label(x + wire + gap, 57, mode, size, MONO, color, info_width - gap - rate_width);
  rect(end - rate_width - gap / 2, 50, 1, 14, 0, OUTLINE);
  right(end, 57, speed, size, MONO, DIM);
}

static void tab_strip(int recording) {
  int w = tab_width(), size = w >= 200 ? 14 : w >= 170 ? 13 : 12, room = w - 60;
  int target = strip_hover >= 0 && strip_hover < tabs_count() ? strip_hover : tabs_current();
  if (drag >= 0 || strip_hover >= STRIP_CLOSE) target = -1;
  int moving = -1;
  int rec = recording || macro_rec || login_active() || replay_active();
  rect(0, 42, 960, 30, 0, 0x100e25);
  rect(0, 71, 960, 1, 0, EDGE);
  for (int i = 0; i < tabs_count(); ++i) {
    int x = STRIP_LEFT + w * i, active = i == tabs_current(), activity = tabs_activity(i);
    int closing_hot = strip_hover == STRIP_CLOSE + i && drag < 0;
    int hot = strip_hover == i || strip_hover == STRIP_CLOSE + i;
    session_tab(x, 44, w - 4, tabs_platform(i), activity, active, hot, closing_hot);
    const char *name = tabs_label(i);
    enum Face face = active || activity ? BOLD : UI;
    Uint32 ink = activity < 0 ? RED : active || hot ? INK : activity ? ACCENT : DIM;
    if (i == target) {
      int distance = measure(name, size, face) - room;
      if (distance > 0) {
        moving = i;
        if (marquee.tab != i || marquee.distance != distance || strcmp(marquee.name, name)) {
          marquee.started = timer_get_ticks();
          marquee.distance = distance;
          marquee.offset = 0;
          snprintf(marquee.name, sizeof marquee.name, "%s", name);
        }
      }
    }
    if (i == moving && marquee.offset)
      scrolling_label(x + 29, 59, name, size, face, ink, room, marquee.offset);
    else
      label(x + 29, 59, name, size, face, ink, room);
    if (hot && drag >= 0 && i != drag) rect(i < drag ? x - 2 : x + w - 4, 45, 3, 26, 0, ACCENT);
  }
  marquee.tab = moving;
  if (moving < 0) marquee.offset = marquee.distance = 0;
  int x = plus_x();
  int add = strip_hover == STRIP_ADD;
  rect(x, 46, 28, 23, 4, add ? ACCENT : SUBTLE);
  rect(x + 8, 56, 12, 2, 0, add ? BASE : ACCENT);
  rect(x + 13, 51, 2, 12, 0, add ? BASE : ACCENT);
  strip_info(x + 38, rec ? 697 : 786);
  if (rec && !recording) right(786, 57, login_active() ? "LOGIN" : "REC", 13, CODE, RED);
}
static void footer(SDL_Surface *screen, int y, int w, int h) {
  static char previous[320];
  static int oldwidth;
  char status[240], key[320];
  const char *name = net_connected() ? tabs_label(tabs_current()) : state();
  int i, cap = session_capture_active(), multi = has_tabs();
  char retry[60];
  if (!net_connected() && cfg_host && cfg_reconnect && cfg_nextreconnect) {
    int ms = (int)(cfg_nextreconnect - timer_get_ticks());
    snprintf(retry, sizeof retry, "%s %ds", T("Redial in", "Försöker om", "Wahl in"),
             ms > 0 ? (ms + 999) / 1000 : 0);
    name = retry;
  }
  snprintf(status, sizeof status, "%.50s  %s   /   %s %d x %d   /   %s%s%s", name,
           net_connected() ? (net_is_tls() ? "TLS" : "TCP") : "", profile_encoding(cfg_display),
           cfg_columns, cfg_rows, bps(), macro_rec ? "    REC" : "", login_active() ? "    LOGIN" : "");
  int asking = offer_state == OFFER_ART && net_connected() && kbd_focus == FOCUS_TERM;
  snprintf(key, sizeof key, "%d %d %u %d %d %d %d %d %d %d %d %s", cfg_fullscreen,
           gfx_maxoffset - gfx_offset, tabs_revision(), cfg_language, cap, net_connected(), key_row,
           asking, strip_hover, drag, cfg_mono_ui, status);
  if (!paint_begin(w, h, 1)) return;
  int active = playing();
  static int was_playing;
  static int last_offset;
  if (active || was_playing || oldwidth != w || last_offset != marquee.offset ||
      strcmp(previous, key)) {
    was_playing = active;
    oldwidth = w;
    snprintf(previous, sizeof previous, "%s", key);
    rect(0, 0, 960, 72, 0, PANEL);
    copper(0, 0, 960, 0x886ae5);
    if (asking)
      offer_strip();
    else if (key_row) {
      const SoftKey *keys = cfg_display == ATARI_800 ? ata : cfg_termmode ? ansi : c64;
      int stride = key_stride();
      for (i = 0; i < 13; i++) {
        const char *s = keys[i].name;
        int x = stride / 6 + i * stride;
        panel(x + 4, 6, stride - 8, 30, 6, OUTLINE, SUBTLE);
        TXT(x + (stride - measure(s, 15, MONO)) / 2, 21, s, 15, MONO, i < 8 ? INK : ACCENT);
      }
    } else
      session_tools(active);
    if (net_connected()) {
      panel(800, 5, 106, 32, 7, 0x87424c, 0x40252d);
      icon(802, 11, HANGUP, RED);
      int size = measure(dial_name(), 13, BOLD) <= 80 ? 13 : 12;
      label(824, 21, dial_name(), size, BOLD, RED, 80);
    }
    panel(914, 5, 36, 32, 7, EDGE, SUBTLE);
    icon(922, 11, cfg_fullscreen ? SHRINK_VIEW : EXPAND_VIEW, ACCENT);
    rect(0, 42, 960, 30, 0, BASE);
    if (multi)
      tab_strip(cap);
    else {
      marquee.tab = -1;
      marquee.distance = marquee.offset = 0;
      rect(25, 53, 8, 8, 4, net_connected() ? MINT : SOFT);
      label(45, 57, status, 14, MONO, DIM, 628);
    }
    last_offset = marquee.offset;
    if (cap) {
      panel(706, 45, 84, 24, 5, 0x87424c, 0x40252d);
      rect(714, 53, 8, 8, 1, RED);
      TXT(728, 57, "LOG", 13, CODE, RED);
      icon(764, 47, CROSS, RED);
    }
    if (gfx_offset != gfx_maxoffset) {
      char view[64];
      snprintf(view, sizeof view, "-%d   %s", (gfx_maxoffset - gfx_offset) / cfg_columns,
               T("Live", "Live", "Live"));
      panel(800, 45, 144, 24, 5, 0x28586a, 0x103044);
      TXT(872 - measure(view, 14, MONO) / 2, 57, view, 14, MONO, MINT);
    } else {
      panel(800, 45, 144, 24, 5, OUTLINE, SUBTLE);
      {
        const char *s = key_row                    ? T("Show tools", "Visa verktyg", "Tools zeigen")
                        : cfg_display == ATARI_800 ? "ATASCII"
                        : cfg_termmode             ? T("ANSI keys", "ANSI-tangenter", "ANSI-Tasten")
                                                   : T("C64 keys", "C64-tangenter", "C64-Tasten");
        int size = measure(s, 14, BOLD) <= 130 ? 14 : 13;
        int width = measure(s, size, BOLD);
        int with_icon = width <= 102;
        int left = 872 - (width + (with_icon ? 31 : 0)) / 2;
        if (with_icon) {
          keyboard_icon(left, 50, MINT);
          left += 31;
        }
        label(left, 57, s, size, BOLD, ACCENT, 940 - left);
      }
    }
  }
  if (gfx_terminal_top())
    paint_split(screen, gfx_terminal_top());
  else
    paint_end(screen, y);
}
static void cancel_input(void) {
  clipboard_paste_clear();
  login_abort();
  macro_play = 0;
}
static void manage_board(int add, int remove) {
  Board d = board_at(selected);
  if (add) {
    int preset = category >= FIRST_PLATFORM && category < CALLS
                     ? platform_default(category - FIRST_PLATFORM)
                 : cfg_termmode ? DOS_ANSI
                                : C64_PRO;
    d = (Board){.index = -1, .port = 6400, .mode = preset};
    if (net_connected() && cfg_host && cfg_find_bookmark(cfg_host, cfg_port) < 0) {
      d.host = cfg_host;
      d.mode = cfg_display;
      d.port = cfg_port;
      d.name = *cfg_connect_name ? cfg_connect_name : cfg_host;
    }
  }
  int result = signal_board_form(d.index, d.name, d.host, d.port, d.mode, remove);
  hovering = -1;
  memset(login_badge, 0, sizeof login_badge);
  if (result == -1) return;
  /* Refresh in place. Editing from a search, Favorites or call history
   * must not reset the filter or jump the list back to the first page. */
  filter();
  if (result < 0) return;
  if (tab == DIRECTORY) {
    for (int i = 0; i < count; i++)
      if (matches[i] == result) {
        select_row(i);
        return;
      }
  }
  int platform = profiles[cfg_bookmark_termmode[result]].platform;
  snprintf(saved_board, sizeof saved_board,
           T("%s saved in %s", "%s sparad i %s", "%s in %s gespeichert"), cfg_bookmark_alias[result],
           platform_names[platform]);
  notice = saved_board;
}
static int direct_key(SDL_keysym s) {
  if (s.sym == SDLK_RETURN && (s.mod & KMOD_ALT)) return SDLK_f;
  if (s.sym == SDLK_f && (s.mod & KMOD_META) && (s.mod & KMOD_CTRL)) return SDLK_f;
  if (!(s.mod & KMOD_SHIFT) || !(s.mod & (KMOD_CTRL | KMOD_META)) || (s.mod & KMOD_ALT)) return 0;
  switch (s.sym) {
  case SDLK_x:
    return SDLK_t;
  case SDLK_f:
  case SDLK_n:
  case SDLK_l:
  case SDLK_p:
    return s.sym;
  default:
    return 0;
  }
}
static void run_action(SDLKey key) {
  cancel_input();
  if (key == SDLK_QUESTION) {
    signal_help();
    gfx_set_offset(gfx_offset);
    gfx_vbl();
  } else if (key == SDLK_n) {
    int format = signal_disk_format();
    gfx_set_offset(gfx_offset);
    gfx_status_refresh();
    gfx_vbl();
    if (format >= 0) ui_new_disk(format);
  } else {
    action(key);
    gfx_status_refresh();
    gfx_vbl();
  }
}
static int command_pending, palette_pending;
static int palette_key(SDL_keysym sym) {
  return sym.sym == SDLK_k && (sym.mod & (KMOD_CTRL | KMOD_META)) &&
         !(sym.mod & (KMOD_ALT | KMOD_SHIFT));
}
void orbit_escape(void) {
  command_pending = 1;
  orbit_show();
}

static int hangup_key(SDL_keysym sym) {
  return net_connected() && sym.sym == SDLK_d && (sym.mod & KMOD_SHIFT) &&
         (sym.mod & (KMOD_CTRL | KMOD_META)) && !(sym.mod & KMOD_ALT);
}
static int cycle_key(SDL_keysym sym) {
  return sym.sym == SDLK_TAB && (sym.mod & (KMOD_CTRL | KMOD_META)) && !(sym.mod & KMOD_ALT);
}
static int next_tab(SDL_keysym sym) {
  return (tabs_current() + (sym.mod & KMOD_SHIFT ? tabs_count() - 1 : 1)) % tabs_count();
}
static void resume_tab(int index) {
  if (index != tabs_current()) {
    if (!tabs_activate(index)) {
      menu_draw_message_timed(
          T("Cannot switch display.", "Kan inte byta skärm.", "Anzeigewechsel fehlgeschlagen."), 1500);
      return;
    }
    finish_offer(0); /* never offer a private, already running session as welcome art */
    key_row = 0;
  }
  session_status_tick();
  gfx_vbl();
}
void orbit_disconnect(void) {
  if (confirm_hangup()) {
    key_row = 0;
    if (!net_connected())
      orbit_show();
    else
      finish_offer(0);
  }
  session_status_tick();
  gfx_vbl();
}

static void close_tab(int i) {
  if (i == tabs_current() && net_connected()) {
    orbit_disconnect();
    return;
  }
  closing = i;
  if (i == tabs_current() || choose_call(NULL) == END_CALL) tabs_close(i);
  closing = -1;
  gfx_vbl();
}
/* Let the existing file or transfer dialog finish handling Esc before
 * resuming its parent view. Never start a nested event loop in a callback. */
static int back_pending;
void orbit_back_tick(void) {
  if (!back_pending) return;
  back_pending = 0;
  if (kbd_focus == FOCUS_TERM) orbit_show();
}
static int workspace_event(SDL_Event *event) {
  SDL_Surface *screen;
  int h, x, y, i;
  if (event->type == SDL_MOUSEBUTTONDOWN || event->type == SDL_KEYDOWN ||
      (event->type == SDL_ACTIVEEVENT && !event->active.gain)) {
    drag = -1;
    strip_pointer(-1);
  }
  if (kbd_focus != FOCUS_TERM) {
    int dialog =
        kbd_focus == FOCUS_SELECTDIR || kbd_focus == FOCUS_INPUTCALL || kbd_focus == FOCUS_XFER;
    int handled = signal_menu_event(event);
    if (dialog &&
        (handled == 2 || (event->type == SDL_KEYDOWN && event->key.keysym.sym == SDLK_ESCAPE)))
      back_pending = 1;
    return handled;
  }
  if (event->type == SDL_MOUSEMOTION) {
    screen = SDL_GetVideoSurface();
    int hit = screen && event->motion.y < gfx_terminal_top()
                  ? strip_hit(event->motion.x * 960 / screen->w)
                  : -1;
    strip_pointer(hit);
    return 0;
  }
  if (event->type == SDL_MOUSEBUTTONUP && event->button.button == SDL_BUTTON_LEFT && drag >= 0) {
    int from = drag;
    drag = -1;
    strip_pointer(-1);
    screen = SDL_GetVideoSurface();
    if (screen && event->button.y < gfx_terminal_top()) {
      x = event->button.x * 960 / screen->w;
      if (x >= STRIP_LEFT && x < STRIP_LEFT + tab_width() * tabs_count()) {
        int to = (x - STRIP_LEFT) / tab_width();
        if (from == to)
          resume_tab(to);
        else {
          tabs_move(from, to);
          gfx_vbl();
        }
      }
    }
    return 1;
  }
  if (event->type == SDL_KEYDOWN) {
    SDL_keysym sym = event->key.keysym;
    if ((sym.mod & KMOD_SHIFT) && (sym.mod & (KMOD_CTRL | KMOD_META)) && !(sym.mod & KMOD_ALT) &&
        (sym.sym == SDLK_LEFT || sym.sym == SDLK_RIGHT)) {
      tabs_move(tabs_current(), tabs_current() + (sym.sym == SDLK_LEFT ? -1 : 1));
      gfx_vbl();
      return 1;
    }
    if (sym.sym == SDLK_f && !(sym.mod & (KMOD_ALT | KMOD_SHIFT)) &&
        (!!(sym.mod & KMOD_CTRL) != !!(sym.mod & KMOD_META))) {
      cancel_input();
      signal_find_text();
      return 1;
    }
    if (palette_key(sym)) {
      palette_pending = 1;
      orbit_show();
      return 1;
    }
    int shortcut = direct_key(sym);
    if (shortcut) {
      run_action(shortcut);
      return 1;
    }
    if ((sym.mod & KMOD_SHIFT) && (sym.sym == SDLK_HOME || sym.sym == SDLK_END) &&
        (sym.mod & (KMOD_CTRL | KMOD_META))) {
      gfx_scroll_view(sym.sym == SDLK_HOME ? -GFX_HISTORY_LIMIT : GFX_HISTORY_LIMIT);
      gfx_vbl();
      return 1;
    }
  }
  if (event->type == SDL_MOUSEBUTTONDOWN && (event->button.button == 4 || event->button.button == 5)) {
    screen = SDL_GetVideoSurface();
    if (screen && gfx_status_enabled() && !key_row && playing() &&
        !(offer_state == OFFER_ART && net_connected())) {
      int top = screen->h - 8 * cfg_zoom * gfx_status_enabled() + gfx_terminal_top();
      x = event->button.x * 960 / screen->w;
      if (event->button.y >= top && event->button.y < top + 14 * cfg_zoom && x >= PLAYER_X &&
          x < player_layout(1).end) {
        player_click(1, x, 21, event->button.button);
        gfx_status_refresh();
        gfx_vbl();
        return 1;
      }
    }
    gfx_scroll_view(event->button.button == 4 ? -3 : 3);
    gfx_vbl();
    return 1;
  }
  if (event->type == SDL_KEYDOWN && hangup_key(event->key.keysym)) {
    orbit_disconnect();
    return 1;
  }
  if (event->type == SDL_KEYDOWN && cycle_key(event->key.keysym)) {
    resume_tab(next_tab(event->key.keysym));
    return 1;
  }
  if (event->type == SDL_KEYDOWN && event->key.keysym.sym == SDLK_t &&
      (event->key.keysym.mod & KMOD_SHIFT) && (event->key.keysym.mod & (KMOD_CTRL | KMOD_META))) {
    terminal_photo();
    return 1;
  }
  if (event->type != SDL_MOUSEBUTTONDOWN || event->button.button != SDL_BUTTON_LEFT) return 0;
  screen = SDL_GetVideoSurface();
  if (!screen) return 0;
  h = 8 * cfg_zoom * gfx_status_enabled();
  if (!h) return 0;
  int top = gfx_terminal_top();
  x = event->button.x * 960 / screen->w;
  if (event->button.y < top)
    y = 42 + event->button.y * 30 / top;
  else if (event->button.y < screen->h - h + top)
    return 0;
  else
    y = (event->button.y - screen->h + h - top) * 72 / h;
  if (y < 42 && x >= 906) {
    if (x >= 914 && x < 950 && y >= 5 && y < 37) run_action(SDLK_f);
    return 1;
  }
  if (net_connected() && y < 42 && x >= 800) {
    if (x < 906 && y >= 5 && y < 37) orbit_disconnect();
    return 1;
  }
  int multi = has_tabs();
  if (multi && y >= 44 && y < 72 && x >= STRIP_LEFT && x < plus_x() + 28) {
    int control = strip_hit(x);
    if (control == STRIP_ADD) {
      show_current_board();
      orbit_show();
    } else if (control >= STRIP_CLOSE) {
      close_tab(control - STRIP_CLOSE);
    } else if (control >= 0) {
      drag = control;
    }
    return 1;
  }
  if (offer_state == OFFER_ART && net_connected() && y < 42) {
    const int *xs = offer_x;
    int top = 8;
    for (i = 0; i < 3; i++) {
      if (x < xs[i] || x >= xs[i + 1] - 6 || y < top || y >= top + 26) continue;
      finish_offer(i == 1);
      if (!i)
        terminal_photo();
      else
        gfx_vbl();
      break;
    }
    return 1;
  }
  if (y >= 45 && y < 69 && x >= 706 && x < 790 && session_capture_active()) {
    toggle_capture();
    gfx_status_refresh();
    gfx_vbl();
    return 1;
  }
  if (y >= 45 && y < 69 && x >= 800 && x < 944) {
    if (gfx_offset != gfx_maxoffset)
      gfx_scroll_view(GFX_HISTORY_LIMIT);
    else
      key_row ^= 1;
    gfx_status_refresh();
    gfx_vbl();
    return 1;
  }
  if (y >= 42 || x >= 960) return 1;
  if (key_row) {
    int stride = key_stride(), offset = x - stride / 6, index = offset / stride;
    const SoftKey *keys = cfg_display == ATARI_800 ? ata : cfg_termmode ? ansi : c64;
    if (offset < 0 || index >= 13 || offset % stride < 4 || offset % stride >= stride - 4 || y < 6 ||
        y >= 36)
      return 1;
    memset(event, 0, sizeof(*event));
    event->type = SDL_KEYDOWN;
    event->key.keysym.sym = keys[index].key;
    event->key.keysym.mod = keys[index].mod;
    return 0;
  }
  int compact = playing();
  for (i = 0; i < BAR_RADIO && x >= tool_edge(i + 1, compact); i++) {
  }
  if (i == BAR_RADIO) {
    if (compact)
      player_click(1, x, y, event->button.button);
    else
      signal_radio();
    gfx_set_offset(gfx_offset);
  } else if (i == BAR_PHOTO && net_connected())
    terminal_photo();
  else if (i == BAR_COPY || (i == BAR_TRANSFER && net_connected())) {
    cancel_input();
    action(i == BAR_COPY ? SDLK_x : SDLK_t);
  } else {
    if (i == BAR_BOARDS)
      show_current_board();
    else
      switch_tab(i == BAR_TRANSFER ? HISTORY
                 : i == BAR_FILES  ? FILES
                 : i == BAR_TOOLS  ? SESSION
                                   : SETTINGS);
    orbit_show();
  }
  gfx_status_refresh();
  session_status_tick();
  gfx_vbl();
  return 1;
}
void orbit_init(void) {
  tabs_recovery_init();
  atexit(replay_clear);
  category = default_category();
  tab = category == CALLS ? HISTORY : DIRECTORY;
  board_first = board_selected = first = selected = 0;
  gfx_set_status_renderer(footer, 3);
  gfx_set_top_provider(has_tabs);
  signal_menu_init();
  kbd_set_event_hook(workspace_event);
}

#if defined(WINDOWS)
#define PLATFORM "win"
#elif defined(__APPLE__)
#define PLATFORM "mac"
#else
#define PLATFORM "linux"
#endif
static void save(const char *key, const char *value) {
  if (!cfg_save_setting(key, value))
    notice = T("Change applied for this session only. Save failed.",
               "Ändringen gäller bara den här sessionen. Kunde inte spara.",
               "Nur für diese Sitzung geändert. Speichern fehlgeschlagen.");
}
/* Put the current platform first, then include all other bundled and
 * user profiles. Keep path and label separate for names shared by both. */
static void step_profile(int delta) {
  extern char keyboard[256];
  char names[40][64] = {"default.kbd", PLATFORM "-us-c64.kbd", PLATFORM "-se-c64.kbd"};
  char folder[512], path[256];
  int count = 3, user = 0, selected_profile = -1;
  cfg_user_file(folder, sizeof folder, "cgterm-kbd");
  for (int pass = 0; pass < 2; pass++) {
    user = count;
    DIR *dir = opendir(pass ? folder : path_asset_root());
    if (!dir) continue;
    struct dirent *entry;
    while (count < 40 && (entry = readdir(dir))) {
      const char *name = entry->d_name;
      size_t n = strlen(name);
      if (n <= 4 || n >= 56 || strcmp(name + n - 4, ".kbd") || strpbrk(name, "\r\n")) continue;
      if (!pass && (!strcmp(name, names[0]) || !strcmp(name, names[1]) || !strcmp(name, names[2])))
        continue;
      memcpy(names[count++], name, n + 1);
    }
    closedir(dir);
  }
  for (int i = 0; i < count; i++) {
    if (strcmp(keyfile(), names[i])) continue;
    if (i < user || (cfg_keyboard && !strncmp(cfg_keyboard, folder, strlen(folder))))
      selected_profile = i;
  }
  int i = selected_profile < 0 ? 0 : (selected_profile + count + delta) % count;
  if (i < user)
    path_build_asset(path, sizeof path, names[i]);
  else if (snprintf(path, sizeof path, "%s/%s", folder, names[i]) >= (int)sizeof path) {
    notice = T("Path too long.", "Sökvägen är för lång.", "Pfad zu lang.");
    return;
  }
  if (kbd_reload(path)) {
    notice = T("Could not load keyboard profile.", "Kunde inte läsa tangentbordsprofil.",
               "Tastaturprofil konnte nicht geladen werden.");
    return;
  }
  snprintf(keyboard, sizeof keyboard, "%s", path);
  cfg_keyboard = keyboard;
  save("keyboard", i < user ? names[i] : path);
}
static void change_setting(int delta) {
  static const char *languages[] = {"en", "sv", "de"};
  static const char *roms[] = {"us", "swedish", "german"};
  static const int rates[] = {0, 4, 1, 14400, 28800, 57600, 8, 33};
  char value[24];
  int i;
  switch (selected) {
  case RECOVER_TABS:
    cfg_recovery ^= 1;
    save("tabrecovery", cfg_recovery ? "1" : "0");
    if (!tabs_checkpoint())
      notice = T("Could not update saved tabs.", "Kunde inte spara flikar.",
                 "Tabs konnten nicht gespeichert werden.");
    break;
  case DESKTOP_THEME:
    cfg_theme = (cfg_theme + delta + SIGNAL_THEME_COUNT) % SIGNAL_THEME_COUNT;
    snprintf(value, sizeof value, "%d", cfg_theme);
    save("uitheme", value);
    gfx_status_refresh();
    break;
  case LANGUAGE:
    cfg_language = (cfg_language + delta + 3) % 3;
    save("language", languages[cfg_language]);
    break;
  case PROFILE:
    step_profile(delta);
    break;
  case ROM:
    cfg_charset = (cfg_charset + delta + 3) % 3;
    gfx_reload_charset();
    save("charset", roms[cfg_charset]);
    break;
  case CRT_EFFECTS:
    cfg_crt = (cfg_crt + 8 + delta) % 8;
    snprintf(value, sizeof value, "%d", cfg_crt);
    save("crt", value);
    gfx_set_offset(gfx_offset);
    break;
  case RATE:
    for (i = 0; i < 8 && rates[i] != cfg_recvdelay; i++) {
    }
    cfg_recvdelay = i == 8 ? 0 : rates[(i + delta + 8) % 8];
    snprintf(value, sizeof(value), "%d", cfg_recvdelay);
    save("receivedelay", value);
    break;
  case SOUND_FX:
    ui_apply_option('s', delta);
    break;
  case VOLUME:
    ui_apply_option(delta > 0 ? '+' : '-', delta);
    break;
  case SEND_DELAY:
    ui_apply_option('d', delta);
    break;
  case ZOOM:
    ui_apply_option('z', delta);
    break;
  case STATUS_LINE:
    ui_apply_option('l', delta);
    break;
  case AUTO_ZMODEM:
    ui_apply_option('a', delta);
    break;
  case TRANSFER_LOG:
    ui_apply_option('t', delta);
    break;
  case LOCAL_ECHO:
    ui_apply_option('e', delta);
    break;
  case COLUMNS:
    ui_apply_option('8', delta);
    break;
  case SCALE:
    ui_apply_option('w', delta);
    break;
  case SPLASH:
    cfg_splash ^= 1;
    save("splash", cfg_splash ? "yes" : "no");
    break;
  case MODEM_FX:
    cfg_modem ^= 1;
    save("modem", cfg_modem ? "yes" : "no");
    break;
  case FULL_WINDOW:
    gfx_toggle_fullscreen();
    save("fullscreen", cfg_fullscreen ? "yes" : "no");
    break;
  case RECONNECT_DELAY: {
    static const int delays[] = {0, 5, 10, 30, 60, 120};
    for (i = 0; i < 6 && delays[i] != cfg_reconnect; i++) {
    }
    cfg_reconnect = delays[(i + delta + 6) % 6];
    if (!cfg_reconnect) cfg_nextreconnect = 0;
    snprintf(value, sizeof value, "%d", cfg_reconnect);
    save("reconnect", value);
    break;
  }
  case LETTER_CASE:
    if (cfg_termmode)
      notice = T("Letter case requires PETSCII.", "Bokstavsläge kräver PETSCII.", "Nur für PETSCII.");
    else {
      gfx_toggle_font();
      cfg_case = gfx_get_font();
    }
    break;
  case TERMINAL_MODE:
    if (cfg_termmode)
      enter_petscii_mode();
    else
      enter_ansi_mode();
    break;
  case TITLE_FONT:
    cfg_mono_ui ^= 1;
    save("titlefont", cfg_mono_ui ? "mono" : "inter");
    break;
  case MENU_FONT:
  case INTRO_FONT:
    menu_step_font(selected == INTRO_FONT, delta);
    snprintf(value, sizeof value, "%d", selected == INTRO_FONT ? cfg_splashfont : cfg_menufont);
    save(selected == INTRO_FONT ? "splashfont" : "menufont", value);
    break;
  }
}

/* No DNS or socket work while editing. An unbracketed IPv6 literal has no
 * port suffix. A pasted Telnet URL may have a trailing slash. */
static int parse_address(const char *text, char host[256], int *port) {
  char buf[sizeof(address)], *s = buf, *end, *sep, *number = NULL;
  size_t len;
  if (strlen(text) >= sizeof(buf)) return 0;
  strcpy(buf, text);
  while (*s == ' ')
    s++;
  end = s + strlen(s);
  while (end > s && end[-1] == ' ')
    *--end = 0;
  int secure = !strncmp(s, "tls://", 6);
  if (secure || !strncmp(s, "telnet://", 9)) {
    s += secure ? 6 : 9;
    if (end > s && end[-1] == '/') *--end = 0;
  }
  if (*s == '[') {
    end = strchr(++s, ']');
    if (!end || (end[1] && end[1] != ':' && end[1] != ' ')) return 0;
    if (end[1]) number = end + 2;
    *end = 0;
  } else {
    sep = strchr(s, ' ');
    if (!sep && strchr(s, ':') == strrchr(s, ':')) sep = strchr(s, ':');
    if (sep) {
      *sep = 0;
      number = sep + 1;
    }
  }
  while (number && *number == ' ')
    number++;
  *port = number ? cfg_parse_port(number) : (secure ? 992 : 23);
  len = strlen(s);
  if (!len || len > 253 || !*port ||
      strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._:") != len)
    return 0;
  if (secure && len > 249) return 0;
  if (secure) memcpy(host, "tls://", 6);
  memcpy(host + (secure ? 6 : 0), s, len + 1);
  return cfg_valid_host(host);
}
static void dial(Board d, int manual, int replace) {
  if (!d.host) return;
  int previous = tabs_current();
  int adding = net_connected() && !replace;
  if (!tabs_prepare(d.mode, replace)) {
    menu_draw_message_timed(T("Cannot open terminal.", "Kan inte öppna terminalen.",
                              "Terminal kann nicht geöffnet werden."),
                            1500);
    return;
  }
  key_row = 0;
  cfg_sethost((char *)d.host);
  cfg_port = d.port;
  snprintf(cfg_connect_name, 128, "%.127s", d.name);
  ffd2(147);
  gfx_vbl();
  if (modem_connect(cfg_host, cfg_port, &ui_display_net_status)) {
    if (adding) {
      menu_hide();
      kbd_focus = FOCUS_TERM;
      resume_tab(previous);
      menu_draw_message_timed(T("Call failed. Previous tab restored.",
                                "Anslutningen misslyckades. Föregående flik återställd.",
                                "Verbindung fehlgeschlagen. Vorheriger Tab wieder aktiv."),
                              2000);
    }
    return;
  }
  if (cfg_recovery) tabs_checkpoint();
  if (!manual && d.index >= 0) login_start(cfg_host, cfg_port);
  gfx_status_refresh();
  gfx_vbl();
}
static int quick_source, quick_row;
static void begin_quick(void) {
  quick_source = tab;
  quick_row = selected;
  quick = !quick;
  address[0] = 0;
  quick_mode = cfg_termmode;
  if (tab >= SESSION) {
    switch_tab(DIRECTORY);
    quick = 1;
  }
}
static void input(const SDL_keysym *s) {
  char *out = quick ? address : query;
  size_t len = strlen(out), max = quick ? sizeof(address) : sizeof(query);
  if (s->sym == SDLK_BACKSPACE) {
    if (len) {
      do {
        len--;
      } while (len && (out[len] & 0xc0) == 0x80);
      out[len] = 0;
    }
  } else if (s->mod & (KMOD_CTRL | KMOD_META)) {
    if (s->sym == SDLK_u) out[0] = 0;
    if (s->sym == SDLK_v) {
      char pasted[512];
      size_t n = clipboard_get_line(pasted, sizeof(pasted));
      if (n + len < max)
        memcpy(out + len, pasted, n + 1);
      else
        notice = T("Address too long.", "Adressen är för lång.", "Adresse zu lang.");
    }
  } else if (s->unicode >= 32 && s->unicode < 127 && len + 1 < max) {
    if (!quick && !len && s->unicode == '/') return;
    out[len++] = (char)s->unicode;
    out[len] = 0;
  } else if (!quick && s->unicode >= 160 && s->unicode < 256 && len + 2 < max) {
    out[len++] = (char)(0xc0 | (s->unicode >> 6));
    out[len++] = (char)(0x80 | (s->unicode & 63));
    out[len] = 0;
  }
  if (!quick) {
    selected = 0;
    filter();
  }
}

/* The palette reuses existing command handlers and confirmation dialogs.
 * Settings open at the matching row without changing its current value. */
static int choose_command(void) {
  enum { LIMIT = 3 + FILECOUNT + TOOLCOUNT + PREFERENCES };
  const char *labels[LIMIT];
  char names[LIMIT][132];
  int views[LIMIT], rows[LIMIT], count = 0;
  const char *boards[] = {T("List view", "Listvy", "Listenansicht"), T("Gallery", "Galleri", "Galerie"),
                          T("Add board", "Ny BBS", "Neues Board")};
  for (int view = DIRECTORY; view <= SETTINGS; ++view) {
    if (view == HISTORY) continue;
    int n = view == DIRECTORY ? 3
            : view == FILES   ? FILECOUNT
            : view == SESSION ? TOOLCOUNT
                              : PREFERENCES;
    for (int i = 0; i < n; ++i) {
      if (view == SESSION && i == QUIT_APP) continue;
      const char *text = view == DIRECTORY ? boards[i]
                         : view == SESSION ? tool_name(i)
                         : view == FILES   ? file_name(i)
                                           : pref_name(i);
      snprintf(names[count], sizeof names[count], "%-15s  %s", tab_name(view), text);
      labels[count] = names[count];
      views[count] = view;
      rows[count++] = i;
    }
  }
  int id = signal_choose(T("Commands", "Kommandon", "Befehle"),
                         T("Type to filter. Use the arrow keys to select.",
                           "Skriv för att söka. Välj med pilarna.",
                           "Filtern und mit Pfeiltasten auswählen."),
                         labels, count, T("Open", "Öppna", "Öffnen"));
  if (id < 0) return -1;
  int row = rows[id];
  switch_tab(views[id]);
  if (tab < SESSION) {
    if (row == 2)
      manage_board(1, 0);
    else if (gallery() != row)
      toggle_gallery();
    return 0;
  }
  select_row(row);
  return tab == SETTINGS ? 0 : 1;
}

static Board restore_board(void) {
  int ids[MAX_BOARD_TABS];
  char descriptions[MAX_BOARD_TABS][432];
  const char *names[MAX_BOARD_TABS];
  int n = tabs_previous(ids);
  if (!n) {
    notice = cfg_recovery ? T("No saved tabs from last time.", "Inga sparade flikar.",
                              "Keine gespeicherten Tabs.")
                          : T("Enable Remember open tabs under Settings > Devices.",
                              "Aktivera Kom ihåg flikar under Inställningar > Enheter.",
                              "Offene Tabs merken unter Einstellungen > Geräte aktivieren.");
    return (Board){0};
  }
  for (int j = 0; j < n; ++j) {
    int i = ids[j];
    snprintf(descriptions[j], sizeof descriptions[j], "%s  /  %s:%d", cfg_bookmark_alias[i],
             cfg_bookmark_host[i], cfg_bookmark_port[i]);
    names[j] = descriptions[j];
  }
  int j = signal_choose(tool_name(LAST_TABS),
                        T("Connect without auto-login.", "Anslut utan automatisk inloggning.",
                          "Ohne Auto-Login verbinden."),
                        names, n, T("Connect", "Anslut", "Verbinden"));
  if (j < 0) return (Board){0};
  int i = ids[j];
  return (Board){cfg_bookmark_alias[i], cfg_bookmark_host[i],     NULL,
                 cfg_bookmark_port[i],  cfg_bookmark_termmode[i], -1};
}

void orbit_show(void) {
  replay_stop(SDL_GetTicks());
  int record_clip = 0;
  SDL_Event ev;
  SDLKey command = SDLK_UNKNOWN;
  int done = 0, launch = 0, capture = 0, last_row = -1;
  int disk_format = -1, browse = 0, macros = 0, art = 0;
  int replace = 0, activate = -1, folder = -1;
  commands = command_pending;
  command_pending = 0;
  Uint32 last_click = 0;
  Board destination = {0};
  char manual_host[256];
  const char *preview = getenv("CGTERM_ORBIT_PREVIEW");
  cancel_input();
  strip_pointer(-1);
  drag = -1;
  if (offer_state == OFFER_ART) finish_offer(0);
  thumbnail_forget_cache();
  memset(login_badge, 0, sizeof login_badge);
  journey_count = cfg_read_history(journeys, 40);
  filter();
  kbd_focus = FOCUS_MENU;
  SDL_ShowCursor(SDL_ENABLE);
  testing = quick = board_details = 0;
  hovering = -1;
  notice = NULL;
  if (!draw()) {
    /* Keep classic commands available if the optional atlas cannot load. */
    command = SDLK_F8;
    done = 1;
  }
  if (preview && *preview) exit(gfx_save_screenshot(preview) != 0);
  while (!done) {
    SDL_keysym sym;
    SDLKey key;
    int id = -1;
    memset(&sym, 0, sizeof(sym));
    int from_terminal = palette_pending;
    if (from_terminal) {
      palette_pending = 0;
      memset(&ev, 0, sizeof ev);
      ev.type = SDL_KEYDOWN;
      ev.key.keysym.sym = SDLK_k;
      ev.key.keysym.mod = KMOD_CTRL;
    } else if (dock_height || releases_state() == RELEASE_CHECKING) {
      int checking = releases_state() == RELEASE_CHECKING;
      tabs_idle();
      if (checking && releases_state() != RELEASE_CHECKING) draw();
      if (dock_height && timer_get_ticks() - last_frame >= 40) draw_dock(SDL_GetVideoSurface());
      if (!SDL_PollEvent(&ev)) {
        SDL_Delay(8);
        continue;
      }
    } else if (!tabs_wait(&ev))
      break;
    if (ev.type == SDL_QUIT) {
      command = SDLK_q;
      break;
    }
    if (ev.type == SDL_VIDEORESIZE)
      gfx_handle_resize(ev.resize.w, ev.resize.h);
    else if (ev.type == SDL_MOUSEMOTION || ev.type == SDL_MOUSEBUTTONDOWN) {
      SDL_Surface *screen = SDL_GetVideoSurface();
      int motion = ev.type == SDL_MOUSEMOTION;
      int x = (motion ? ev.motion.x : ev.button.x) * 960 / screen->w;
      int py = motion ? ev.motion.y : ev.button.y;
      int bottom = screen->h - dock_height;
      if (dock_height && py >= bottom) {
        if (!motion) {
          player_click(0, x, (py - bottom) * DOCK_HEIGHT / dock_height, ev.button.button);
          hovering = -1;
          draw();
        } else if (hovering != -1) {
          hovering = -1;
          draw();
        }
        continue;
      }
      int y = py * 672 / bottom;
      id = hit(x, y);
      if (motion) {
        if (id == hovering) continue;
        hovering = id;
        draw();
        continue;
      }
      commands = 0;
      if (ev.button.button == 4 || ev.button.button == 5) {
        if (!quick && !testing) select_row(selected + (ev.button.button == 4 ? -1 : 1));
        draw();
        continue;
      }
      if (ev.button.button != SDL_BUTTON_LEFT) continue;
      notice = NULL;
      if (testing && id != PRIMARY && id != EXIT) continue;
      if (id >= ESC_ACTION && id < ESC_ACTION + ESC_COUNT) {
        SDLKey action_key = esc_keys[id - ESC_ACTION];
        if (action_key == SDLK_SLASH) {
          switch_tab(DIRECTORY);
          draw();
          continue;
        }
        command = action_key;
        break;
      }
      if (id == GALLERY_TOGGLE) {
        toggle_gallery();
        last_row = -1;
      } else if (id == ADD_BOARD || id == EDIT_BOARD) {
        manage_board(id == ADD_BOARD, 0);
        last_row = -1;
      } else if (id >= FILTER_TAB && id < FILTER_TAB + FILTER_COUNT) {
        choose_category(id - FILTER_TAB);
        last_row = -1;
      } else if (id >= FAVORITE_TARGET && id < FAVORITE_TARGET + ROWS) {
        toggle_favorite(first + id - FAVORITE_TARGET);
        last_row = -1;
      } else if (id == OPEN_RADIO) {
        signal_radio();
        hovering = -1;
      } else if (id == PLAY_MODEM && tab == SESSION) {
        signal_dialer(1);
        hovering = -1;
      } else if (id == PLAY_MODEM)
        sym.sym = SDLK_SPACE;
      else if (id == SHOW_ABOUT) {
        signal_about();
        hovering = -1;
      } else if (id >= GROUP_TARGET && id < GROUP_TARGET + GROUPS && tab == SETTINGS)
        select_row(group_start[id - GROUP_TARGET]);
      else if (id >= GROUP_TARGET && id < GROUP_TARGET + TOOL_GROUPS && tab == SESSION)
        select_row(tool_start[id - GROUP_TARGET]);
      else if (id == DISCONNECT_TOOL)
        sym.sym = SDLK_F2;
      else if (id >= NAV && id < NAV + TABS) {
        switch_tab(id - NAV);
        last_row = -1;
      } else if (id == EXIT)
        sym.sym = SDLK_F12;
      else if (id == BOARD_DETAILS) {
        board_details = !board_details;
        last_row = -1;
      } else if (id == BOARD_NOTES) {
        sym.sym = SDLK_e;
        sym.mod = KMOD_CTRL;
      } else if (id == ACCOUNT)
        sym.sym = SDLK_F9;
      else if (id == PHOTO)
        sym.sym = SDLK_F6;
      else if (id >= DISK_TYPE && id < DISK_TYPE + 3 && tab == FILES) {
        disk_format = id - DISK_TYPE;
        done = 1;
      } else if (id == QUICK)
        sym.sym = SDLK_F10;
      else if (id == CLEAR) {
        sym.mod = KMOD_CTRL;
        sym.sym = SDLK_u;
      } else if (id == MODE)
        quick_mode = x >= SIDE + 164;
      else if (id == PRIMARY) {
        if (tab == SESSION) {
          select_row(TEST);
          testing = !testing;
          probe[0] = 0;
        } else if (tab == FILES) {
          browse = done = 1;
        } else if (!quick && !total()) {
          manage_board(1, 0);
        } else
          sym.sym = SDLK_RETURN;
      } else if (id == SHORTCUT)
        sym.sym = net_connected() ? SDLK_F2 : SDLK_TAB;
      else if (id == SHORTCUT + 1)
        sym.sym = SDLK_F4;
      else if (id == SHORTCUT + 2) {
        if (tab < SESSION && !*query && !net_connected())
          signal_help();
        else
          sym.sym = SDLK_ESCAPE;
      } else if (id >= ROW_ID && id < ROW_ID + (tab == FILES ? FILECOUNT : ROWS)) {
        int row = first + id - ROW_ID;
        Uint32 now = SDL_GetTicks();
        select_row(row);
        if (tab == SETTINGS && adjustable(selected) && x >= 262 && x < 312)
          sym.sym = SDLK_LEFT;
        else if (tab >= SESSION || (last_row == row && now - last_click < 375))
          sym.sym = SDLK_RETURN;
        last_click = now;
        last_row = row;
      }
    } else if (ev.type == SDL_KEYDOWN) {
      sym = ev.key.keysym;
      notice = NULL;
      last_row = -1;
      if (testing && sym.sym != SDLK_ESCAPE) {
        unsigned byte = kbd_petscii(&sym);
        if (byte)
          snprintf(probe, sizeof(probe), "%s    $%02X   /   %u", SDL_GetKeyName(sym.sym), byte, byte);
        else
          snprintf(probe, sizeof(probe), "%s    --", SDL_GetKeyName(sym.sym));
        draw();
        continue;
      }
    } else if (ev.type != SDL_VIDEOEXPOSE && ev.type != SDL_ACTIVEEVENT)
      continue;
    if (!testing && (id == OPEN_UPDATES || sym.sym == SDLK_F11)) {
      signal_releases();
      hovering = last_row = -1;
      draw();
      continue;
    }
    if (!testing && (id == PALETTE_TARGET || palette_key(sym))) {
      int picked = choose_command();
      commands = 0;
      hovering = last_row = -1;
      if (picked < 0 && from_terminal) break;
      if (picked <= 0) {
        draw();
        continue;
      }
      memset(&sym, 0, sizeof sym);
      sym.sym = SDLK_RETURN;
    }
    key = sym.sym;
    if (!quick && tab < SESSION && key == SDLK_g && (sym.mod & (KMOD_CTRL | KMOD_META)) &&
        !(sym.mod & KMOD_ALT)) {
      toggle_gallery();
      draw();
      continue;
    }
    if (ev.type == SDL_KEYDOWN && direct_key(sym)) {
      command = direct_key(sym);
      break;
    }
    if (commands && ev.type == SDL_KEYDOWN && key < SDLK_NUMLOCK && key != SDLK_UNKNOWN) {
      commands = 0;
      if (!(sym.mod & (KMOD_CTRL | KMOD_META | KMOD_ALT))) {
        if (sym.unicode == '/' || (key == SDLK_SLASH && !sym.unicode)) {
          switch_tab(DIRECTORY);
          draw();
          continue;
        }
        if (key == SDLK_b || key == SDLK_y || key == SDLK_o) {
          switch_tab(key == SDLK_b ? DIRECTORY : key == SDLK_y ? HISTORY : SETTINGS);
          draw();
          continue;
        }
        if (key == SDLK_d)
          key = SDLK_F2;
        else if (sym.unicode == '?') {
          signal_help();
          draw();
          continue;
        } else if (key >= SDLK_a && key <= SDLK_z) {
          if (key == SDLK_j || key == SDLK_k || key == SDLK_z || key == SDLK_h) {
            switch_tab(SETTINGS);
            select_row(key == SDLK_j   ? UPLOAD_PATH
                       : key == SDLK_k ? PROFILE
                       : key == SDLK_z ? MENU_FONT
                                       : ROM);
            draw();
            continue;
          }
          if (key == SDLK_g || key == SDLK_w || key == SDLK_e || key == SDLK_m) {
            int old = selected;
            selected = key == SDLK_g   ? TERMINAL_MODE
                       : key == SDLK_w ? LETTER_CASE
                       : key == SDLK_e ? LOCAL_ECHO
                                       : MODEM_FX;
            change_setting(1);
            selected = old;
            break;
          }
          command = key;
          break;
        }
      }
    }
    if (!quick && tab < SESSION &&
        ((key == SDLK_n && (sym.mod & (KMOD_CTRL | KMOD_META))) ||
         (key == SDLK_DELETE && !*query && board_at(selected).index >= 0))) {
      manage_board(key == SDLK_n, key == SDLK_DELETE);
      draw();
      continue;
    }
    if (!quick && tab < SESSION && key == SDLK_i && sym.mod & (KMOD_CTRL | KMOD_META) &&
        !(sym.mod & (KMOD_SHIFT | KMOD_ALT)) && total()) {
      board_details = !board_details;
      draw();
      continue;
    }
    if (!quick && tab < SESSION && key == SDLK_d && sym.mod & (KMOD_CTRL | KMOD_META) &&
        !(sym.mod & (KMOD_SHIFT | KMOD_ALT))) {
      toggle_favorite(selected);
      draw();
      continue;
    }
    if (cycle_key(sym)) {
      activate = next_tab(sym);
      break;
    }
    if (hangup_key(sym)) key = SDLK_F2;
    /* Avoid treating a paste shortcut in Tools as the V playback command. */
    if (tab >= SESSION && (sym.mod & (KMOD_CTRL | KMOD_META | KMOD_ALT)) && key >= SDLK_a &&
        key <= SDLK_z)
      continue;
    if (tab == SESSION && sym.unicode == '?') {
      select_row(HELP_VIEW);
      key = SDLK_RETURN;
    }
    if ((tab == FILES || tab == SESSION) && !quick && key >= SDLK_a && key <= SDLK_z) {
      const SDLKey *keys = tab == FILES ? file_keys : tool_keys;
      for (int n = 0; n < total(); n++)
        if (keys[n] == key) {
          select_row(n);
          key = SDLK_RETURN;
          break;
        }
      if (key == SDLK_b && tab == FILES) {
        select_row(BROWSE_DISKS);
        key = SDLK_RETURN;
      }
      if (key != SDLK_RETURN) continue;
    }
    if (tab == SESSION && selected == DIAL && (key == SDLK_RETURN || key == SDLK_KP_ENTER))
      key = SDLK_F10;
    if (key == SDLK_SPACE && tab == SETTINGS && group_for(selected) == group_for(MODEM_FX)) {
      signal_dialer(1);
      hovering = -1;
    } else if (key == SDLK_F12) {
      done = 1;
    } else if (key == SDLK_ESCAPE) {
      if (testing)
        testing = 0;
      else if (quick) {
        quick = 0;
        if (quick_source >= SESSION) {
          switch_tab(quick_source);
          select_row(quick_row);
        }
      } else if (tab >= SESSION) {
        switch_tab(DIRECTORY);
      } else if (board_details) {
        board_details = 0;
      } else if (*query) {
        query[0] = 0;
        filter();
      } else if (gallery())
        toggle_gallery();
      else if (net_connected())
        done = 1;
    } else if (!quick && tab < SESSION && sym.unicode == '?') {
      signal_help();
    } else if (key == SDLK_F2 && net_connected()) {
      if (confirm_hangup()) {
        key_row = 0;
        if (net_connected()) {
          finish_offer(0);
          done = 1;
        }
      }
      last_row = -1;
    } else if (key == SDLK_F2 || key == SDLK_F10) {
      if (quick && quick_source >= SESSION) {
        switch_tab(quick_source);
        select_row(quick_row);
      } else
        begin_quick();
    } else if (key == SDLK_e && (sym.mod & (KMOD_CTRL | KMOD_META)) && tab < SESSION && !quick) {
      Board board = board_at(selected);
      if (board.index >= 0) {
        signal_notes(board.name, board.host, board.port);
        login_badge[board.index] = 0;
      } else
        notice =
            T("Save the board before adding notes.", "Spara först din BBS.", "Board zuerst speichern.");
      hovering = -1;
      last_row = -1;
    } else if (key == SDLK_F9 && tab < SESSION && !quick) {
      login_dialog(board_at(selected));
      last_row = -1;
    } else if (key == SDLK_F3) {
      if (tab >= SESSION || quick)
        show_current_board();
      else
        manage_board(0, 0);
      last_row = -1;
    } else if (key == SDLK_F4) {
      command = SDLK_t;
      done = 1;
    } else if (key == SDLK_F5)
      switch_tab(SETTINGS);
    else if (key == SDLK_F7)
      switch_tab(FILES);
    else if (key == SDLK_F6 && tab < FILES && !quick) {
      photo_dialog(board_at(selected), 0);
      last_row = -1;
    } else if (key == SDLK_F8) {
      command = SDLK_F8;
      done = 1;
    } else if (key == SDLK_TAB) {
      if (quick)
        quick_mode ^= 1;
      else {
        int idx = tab <= HISTORY ? 0 : tab - 1;
        switch_tab(top_tabs[(idx + (sym.mod & KMOD_SHIFT ? TOP_TABS - 1 : 1)) % TOP_TABS]);
      }
    } else if (tab == FILES && key >= SDLK_1 && key <= SDLK_3) {
      disk_format = key - SDLK_1;
      done = 1;
    } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
      if (quick) {
        if (parse_address(address, manual_host, &destination.port)) {
          destination.name = destination.host = manual_host;
          destination.mode = quick_mode;
          destination.index = -1;
          launch = done = 1;
        } else
          notice = T("Check the host and port (1-65535).", "Kontrollera värd och port (1-65535).",
                     "Host und Port prüfen (1-65535).");
      } else if (tab == FILES && selected == SCENE_LIBRARY) {
        signal_catalog();
        hovering = -1;
      } else if (tab == FILES && selected == CHECK_LINK) {
        signal_ultimate(NULL, NULL);
      } else if (tab == FILES) {
        browse = selected == BROWSE_DISKS;
        command = file_keys[selected];
        done = 1;
      } else if (tab == SESSION) {
        if (selected == SCREEN_REPLAY) {
          record_clip = signal_replay(net_connected() && !login_active() && !macro_play &&
                                      !session_capture_active() && gfx_status_enabled());
          if (record_clip) done = 1;
        } else if (selected == LAST_TABS) {
          destination = restore_board();
          launch = done = destination.host != NULL;
        } else if (selected == TRANSFER_HISTORY) {
          const char *entries[32];
          int n = xfer_recent(entries);
          if (!n)
            notice = T("No transfers yet.", "Inga överföringar än.", "Noch keine Transfers.");
          else
            signal_choose(tool_name(TRANSFER_HISTORY),
                          T("Last 32 transfers this session", "De senaste 32 överföringarna",
                            "Letzte 32 Transfers"),
                          entries, n, T("Close", "Stäng", "Schließen"));
        } else if (selected == TEST) {
          testing = !testing;
          probe[0] = 0;
        } else if (selected == WAR_DIALER)
          signal_dialer(0);
        else if (selected == BBS_RADIO)
          signal_radio();
        else if (selected == HELP_VIEW)
          signal_help();
        else if (selected == ABOUT_APP)
          signal_about();
        else if (selected == APP_RELEASES)
          signal_releases();
        else if (selected == SEND_MACRO) {
          macros = done = 1;
        } else {
          art = selected == START_ART;
          capture = selected == CAPTURE;
          command = tool_keys[selected];
          done = 1;
        }
      } else if (tab == SETTINGS) {
        if (selected == TEXT_MACROS)
          signal_macros(0);
        else if (selected == ULTIMATE_ADDRESS)
          signal_ultimate(NULL, NULL);
        else if (selected == BACKUP_LIBRARY || selected == RESTORE_LIBRARY) {
          signal_library(selected == RESTORE_LIBRARY);
          thumbnail_forget_cache();
          filter();
          gfx_status_refresh();
        } else if (selected == VICE_PATH)
          signal_vice();
        else if (selected >= UPLOAD_PATH && selected < RECOVER_TABS) {
          folder = selected - UPLOAD_PATH;
          done = 1;
        } else
          change_setting(1);
      } else if (total()) {
        destination = board_at(selected);
        launch = done = 1;
      } else
        notice = T("No board selected.", "Ingen BBS vald.", "Kein Board gewählt.");
    } else if (quick && key != SDLK_TAB && key != SDLK_F2)
      input(&sym);
    else if (key == SDLK_HOME)
      select_row(0);
    else if (key == SDLK_END)
      select_row(total() - 1);
    else if (tab == SESSION && (key == SDLK_PAGEUP || key == SDLK_PAGEDOWN)) {
      int group = tool_group(selected) + (key == SDLK_PAGEUP ? -1 : 1);
      if (group >= 0 && group < TOOL_GROUPS) select_row(tool_start[group]);
    } else if (tab == SETTINGS && (key == SDLK_PAGEUP || key == SDLK_PAGEDOWN)) {
      int group = group_for(selected) + (key == SDLK_PAGEUP ? -1 : 1);
      if (group >= 0 && group < GROUPS) select_row(group_start[group]);
    } else if (gallery() && (key == SDLK_UP || key == SDLK_DOWN))
      select_row(selected + (key == SDLK_UP ? -3 : 3));
    else if (gallery() && (key == SDLK_LEFT || key == SDLK_RIGHT) && !(sym.mod & KMOD_SHIFT))
      select_row(selected + (key == SDLK_LEFT ? -1 : 1));
    else if (tab < SESSION && (key == SDLK_LEFT || key == SDLK_RIGHT))
      choose_category((category + (key == SDLK_LEFT ? -1 : 1) + FILTER_COUNT) % FILTER_COUNT);
    else if (key == SDLK_PAGEUP)
      select_row(selected - (gallery() ? GALLERY_PAGE : ROWS));
    else if (key == SDLK_PAGEDOWN)
      select_row(selected + (gallery() ? GALLERY_PAGE : ROWS));
    else if ((key == SDLK_LEFT || key == SDLK_RIGHT) && tab == SETTINGS) {
      if (adjustable(selected)) change_setting(key == SDLK_LEFT ? -1 : 1);
    } else if (key == SDLK_UP || key == SDLK_LEFT)
      select_row(selected - 1);
    else if (key == SDLK_DOWN || key == SDLK_RIGHT)
      select_row(selected + 1);
    else if (tab < SESSION && ev.type != SDL_VIDEORESIZE && (key != SDLK_UNKNOWN || sym.unicode))
      input(&sym);
    if (launch) {
      activate = tabs_find(destination.host, destination.port);
      if (activate < 0 && net_connected()) {
        int choice = choose_call(&destination);
        replace = choice == END_CALL;
        if (choice == KEEP_CALL) launch = done = 0;
        last_row = -1;
      }
    }
    if (!done && !draw()) {
      command = SDLK_F8;
      break;
    }
  }
  menu_hide();
  kbd_focus = FOCUS_TERM;
  gfx_vbl();
  if (record_clip) {
    replay_start(SDL_GetTicks());
    gfx_status_refresh();
  } else if (folder >= 0)
    signal_folder(folder);
  else if (disk_format >= 0)
    ui_new_disk(disk_format);
  else if (browse)
    ui_browse_disks();
  else if (art) {
    if (!net_connected())
      gfx_show_startup_bg();
    else
      menu_draw_message_timed(T("Disconnect first.", "Koppla från först.", "Zuerst trennen."), 1500);
  } else if (macros)
    signal_macros(1);
  else if (activate >= 0)
    resume_tab(activate);
  else if (launch)
    dial(destination, quick, replace);
  else if (capture)
    toggle_capture();
  else if (command != SDLK_UNKNOWN)
    run_action(command);
}
