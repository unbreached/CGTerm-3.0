#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <SDL.h>
#include "board_tabs.h"
#include "releases.h"
#include "profiles.h"
#include "config.h"
#include "net.h"
#include "gfx.h"
#include "ansi.h"
#include "kernal.h"
#include "macro.h"
#include "login.h"
#include "clipboard.h"
#include "keyboard.h"
#include "session.h"
#include "ui.h"
#include "orbit.h"

typedef struct {
  char name[128], host[256];
  int port, mode, columns, echo, activity;
} BoardTab;

static BoardTab saved[MAX_BOARD_TABS];
static int order[MAX_BOARD_TABS], current, count = 1;
static unsigned revision;

/* Recovery is opt-in. Match only endpoints which are still bookmarked.
 * A local data file must never be able to introduce a new dial target.
 * The startup snapshot remains available while restored calls replace it. */
static char previous[MAX_BOARD_TABS][272];
static int previous_count;

static int saved_address(int i, char *out, size_t size) {
  return snprintf(out, size, "%s\t%d", cfg_bookmark_host[i], cfg_bookmark_port[i]);
}

void tabs_recovery_init(void) {
  char path[640], line[280];
  previous_count = 0;
  if (!cfg_signal_profile || !cfg_recovery) return;
  FILE *f = cfg_private_read(cfg_user_path(path, sizeof path, "last-tabs"));
  if (!f) return;
  if (fgets(line, sizeof line, f) && !strcmp(line, "CGTERM-TABS-1\n")) {
    while (previous_count < MAX_BOARD_TABS && fgets(line, sizeof line, f)) {
      size_t len = strcspn(line, "\n");
      if (len >= sizeof previous[0] || line[len] != '\n') break;
      line[len] = 0;
      memcpy(previous[previous_count++], line, len + 1);
    }
  }
  fclose(f);
}

int tabs_previous(int *ids) {
  int matches = 0;
  char entry[272];
  if (!cfg_recovery) return 0;
  for (int j = 0; j < previous_count; ++j) {
    for (int i = 0; i < cfg_numbookmarks; ++i) {
      if (saved_address(i, entry, sizeof entry) > 0 && !strcmp(previous[j], entry)) {
        ids[matches++] = i;
        break;
      }
    }
  }
  return matches;
}

int tabs_checkpoint(void) {
  char path[640], data[MAX_BOARD_TABS * 272];
  size_t used = 0;
  if (!cfg_signal_profile || !cfg_userdir) return 1;
  cfg_user_path(path, sizeof path, "last-tabs");
  if (!cfg_recovery) {
    previous_count = 0;
    return !remove(path) || errno == ENOENT;
  }
  for (int i = 0; i < count; ++i) {
    const BoardTab *b = &saved[order[i]];
    const char *host = i == current ? cfg_host : b->host;
    if (!host || (i == current && !net_connected())) continue;
    int index = cfg_find_bookmark(host, i == current ? (int)cfg_port : b->port);
    if (index < 0) continue;
    int n = saved_address(index, data + used, sizeof data - used);
    if (n <= 0 || (size_t)n >= sizeof data - used) return 0;
    used += n;
    data[used++] = '\n';
  }
  return cfg_replace_binary(path, "CGTERM-TABS-1\n", data, used);
}

int tabs_count(void) { return count; }
int tabs_current(void) { return current; }
unsigned tabs_revision(void) { return revision; }

int tabs_find(const char *host, int port) {
  if (!host) return -1;
  for (int i = 0; i < count; ++i) {
    const BoardTab *b = &saved[order[i]];
    if (i == current) {
      if (net_connected() && cfg_host && cfg_port == (unsigned)port && !strcmp(host, cfg_host))
        return i;
    } else if (b->port == port && !strcmp(host, b->host))
      return i;
  }
  return -1;
}

const char *tabs_label(int index) {
  if (index == current) return *cfg_connect_name ? cfg_connect_name : cfg_host ? cfg_host : "";
  const BoardTab *b = &saved[order[index]];
  return *b->name ? b->name : b->host;
}

int tabs_platform(int index) {
  int profile = index == current ? cfg_display : saved[order[index]].mode;
  return profiles[profile].platform;
}

int tabs_activity(int index) {
  if (index == current) return net_connected() ? 0 : -1;
  return saved[order[index]].activity;
}

void tabs_poll(void) {
  for (int i = 0; i < count; ++i) {
    if (i == current) continue;
    int slot = order[i];
    int activity = net_poll_tab(slot);
    if (saved[slot].activity != activity) {
      saved[slot].activity = activity;
      ++revision;
      gfx_status_refresh();
    }
  }
}

/* Menu event loops keep servicing the sockets at the terminal frame rate.
 * Never consume a menu event on the application's behalf. */
void tabs_idle(void) {
  static Uint32 last;
  Uint32 now = SDL_GetTicks();
  if (now - last < 20) return;
  last = now;
  releases_tick();
  tabs_poll();
  if (net_connected()) net_poll_desktop();
}

int tabs_wait(SDL_Event *event) {
  while (net_connected() || count > 1 || releases_state() == RELEASE_CHECKING) {
    tabs_idle();
    if (SDL_PollEvent(event)) return 1;
    SDL_Delay(10);
  }
  return SDL_WaitEvent(event);
}

/* The foreground alone owns input and recording. Never replay a keystroke,
 * script, file or transfer approval against a different endpoint. */
static void end_input(int stop_capture) {
  login_abort();
  clipboard_paste_clear();
  macro_play = macro_rec = 0;
  kbd_loadseq_abort();
  if (stop_capture) session_capture_close();
  session_reset_sentinel();
  ui_autostart_reset();
  cfg_nextreconnect = 0;
  orbit_connection_reset();
}

static void remember_current(void) {
  BoardTab *b = &saved[order[current]];
  snprintf(b->name, sizeof b->name, "%s", cfg_connect_name);
  snprintf(b->host, sizeof b->host, "%s", cfg_host ? cfg_host : "");
  b->port = cfg_port;
  b->mode = cfg_display;
  b->columns = cfg_columns;
  b->echo = cfg_localecho;
  b->activity = 0;
}

static void select_slot(int slot, int fresh, int mode) {
  end_input(!fresh || net_connected());
  net_select_tab(slot);
  cfg_termmode = profile_ansi(mode);
  ansi_select_tab(slot, fresh);
  kernal_select_tab(slot, fresh);
  ++revision;
}

int tabs_activate(int index) {
  if (index < 0 || index >= count) return 0;
  if (index == current) return 1;
  int slot = order[index];
  BoardTab *b = &saved[slot];
  int keep = net_connected();
  if (keep) remember_current();
  net_snapshot_geometry();
  if (!gfx_select_tab(slot, 0, b->columns, b->mode)) return 0;
  if (!keep) {
    /* Closing a call, or leaving a dropped/failed call, removes only that tab. */
    for (int i = current; i < count - 1; ++i) order[i] = order[i + 1];
    if (index > current) --index;
    --count;
  }
  current = index;
  select_slot(slot, 0, b->mode);
  cfg_sethost(b->host);
  cfg_port = b->port;
  cfg_localecho = b->echo;
  snprintf(cfg_connect_name, 128, "%s", b->name);
  net_user_hangup = 0;
  char title[320];
  snprintf(title, sizeof title, "CGTerm - %s [CONNECTED]", tabs_label(current));
  gfx_set_title(title);
  return 1;
}

/* Prepare a clean terminal before dialing. Do not lose a live call if SDL
 * cannot create the requested display geometry. */
int tabs_prepare(int mode, int replace) {
  int slot = order[current];
  int add = net_connected() && !replace;
  if ((unsigned)mode >= PROFILE_COUNT) return 0;
  int columns = mode == C64_ROM && !cfg_termmode ? cfg_columns : profiles[mode].columns;
  if (add) {
    if (count >= MAX_BOARD_TABS) return 0;
    int used[MAX_BOARD_TABS] = {0};
    for (int i = 0; i < count; ++i) used[order[i]] = 1;
    for (slot = 0; slot < MAX_BOARD_TABS && used[slot]; ++slot) {}
    remember_current();
  }
  net_snapshot_geometry();
  if (!gfx_select_tab(slot, 1, columns, mode)) return 0;
  if (add) {
    current = count++;
    order[current] = slot;
  } else if (net_connected()) {
    session_capture_close();
    net_hangup();
  }
  select_slot(slot, 1, mode);
  if (profile_ansi(mode))
    ansi_init();
  else
    kernal_init();
  return 1;
}

void tabs_disconnect(void) {
  if (!net_connected()) return;
  end_input(1);
  net_hangup();
  if (count > 1) tabs_activate(current ? current - 1 : 1);
  if (cfg_recovery) tabs_checkpoint();
}

void tabs_address(int index, char *out, int size) {
  const BoardTab *b = &saved[order[index]];
  snprintf(out, size, "%s:%u", index == current ? (cfg_host ? cfg_host : "") : b->host,
           index == current ? cfg_port : (unsigned)b->port);
}

/* Only change display order. Socket, screen and parser slots stay together. */
void tabs_move(int from, int to) {
  if (from < 0 || from >= count || to < 0 || to >= count || from == to) return;
  int active = order[current], moving = order[from], step = from < to ? 1 : -1;
  for (int i = from; i != to; i += step) order[i] = order[i + step];
  order[to] = moving;
  for (int i = 0; i < count; ++i)
    if (order[i] == active) current = i;
  ++revision;
  if (cfg_recovery) tabs_checkpoint();
  gfx_status_refresh();
}

void tabs_close(int index) {
  if (index < 0 || index >= count) return;
  if (index == current) {
    if (net_connected()) tabs_disconnect();
    else if (count > 1) tabs_activate(current ? current - 1 : 1);
    return;
  }
  net_close_tab(order[index]);
  for (int i = index; i < count - 1; ++i) order[i] = order[i + 1];
  if (current > index) --current;
  --count;
  if (cfg_recovery) tabs_checkpoint();
  ++revision;
  gfx_status_refresh();
}
