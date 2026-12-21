/* Local Signal dialogs. Input is consumed here, never by the terminal. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <ctype.h>
#include "modem.h"
#include "vice.h"
#include "ultimate.h"
#include "radio.h"
#include "music.h"
#include <string.h>
#include <sys/stat.h>
#include <SDL.h>
#include "signal_forms.h"
#include "board_tabs.h"
#include "replay.h"
#include "library.h"
#include "scene_catalog.h"
#include "xfer.h"
#include "releases.h"
#include "config.h"
#include "signal_draw.h"
#include "signal_scene.h"
#include "gfx.h"
#include "clipboard.h"
#include "macro.h"
#include "net.h"
#include "version.h"
#include "paths.h"
#include "menu.h"
#include "keyboard.h"
#include "ui.h"
#include "diskimage.h"
#include "disk_studio.h"
#include "dir.h"
#include "fileselector.h"

#define T(en, sv, de) (cfg_language == 1 ? (sv) : cfg_language == 2 ? (de) : (en))
#define L(x, y, s, n, f, c) label(x, y, s, n, f, c, 810 - (x))
enum { GO_BACK = 1, SAVE, REMOVE, FIRST = 10, PET = 30, ANSI, NOTES };
typedef struct {
  int id, x, y, w, h;
} Area;
static Area areas[48];
static int used, hover;
static int area(int id, int x, int y, int w, int h) {
  if (used < (int)(sizeof areas / sizeof *areas)) areas[used++] = (Area){id, x, y, w, h};
  return id == hover;
}
static int start_dialog(const char *title, int wide) {
  SDL_Surface *s = SDL_GetVideoSurface();
  if (!s || !paint_begin(s->w, s->h, 0)) return 0;
  used = 0;
  scene_backdrop(1);
  logo(wide ? 60 : 148, 39);
  scene_title(wide ? 116 : 204, 51, title, wide ? 510 : 526, MINT);
  right(wide ? 900 : 810, 51, "Esc", 14, MONO, DIM);
  if (wide)
    panel(60, 84, 840, 430, 5, EDGE, PANEL);
  else
    panel(146, 98, 668, 407, 13, EDGE, PANEL);
  return 1;
}
static int start(const char *title) { return start_dialog(title, 0); }
static void button(int id, int x, int w, const char *s, Uint32 fill) {
  int hot = area(id, x, 579, w, 46);
  panel(x, 579, w, 46, 8, hot ? INK : fill == SUBTLE ? EDGE : fill, fill);
  label(x + (w - measure(s, 16, BOLD)) / 2, 602, s, 16, BOLD, fill == SUBTLE ? INK : BLACK, w - 4);
}
static void buttons(const char *msg, const char *save, int danger) {
  if (msg) label(150, 540, msg, 15, UI, danger ? RED : DIM, 660);
  button(GO_BACK, 150, 144, T("Back", "Tillbaka", "Zurück"), SUBTLE);
  if (save) button(SAVE, 580, 230, save, danger ? RED : ACCENT);
}
typedef struct {
  int active, x, y;
} StudioDrag;

enum {
  STUDIO_LEFT = 40,
  STUDIO_RIGHT = 50,
  STUDIO_PARENT = 60,
  STUDIO_WHEEL = 62,
  STUDIO_DROP = 80,
  STUDIO_CANCEL,
  STUDIO_COPY,
  STUDIO_SWAP,
  STUDIO_UNDO,
  STUDIO_QUIT,
  STUDIO_NAME,
  STUDIO_MARK = 100
};
static int studio_target(int x, int y) { return x >= 480 && x < 900 && y >= 84 && y < 514; }

static int form_event_with_drag(SDL_keysym *key, int animate, StudioDrag *drag) {
  SDL_Event ev;
  SDL_Surface *s = SDL_GetVideoSurface();
  paint_end(s, 0);
  memset(key, 0, sizeof *key);
  for (;;) {
    tabs_idle();
    if (animate) {
      if (!SDL_PollEvent(&ev)) {
        SDL_Delay(32);
        return 0;
      }
    } else if (!tabs_wait(&ev))
      return GO_BACK;
    if (drag && drag->active) {
      if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) {
        drag->active = 0;
        return studio_target(ev.button.x * 960 / s->w, ev.button.y * 672 / s->h) ? STUDIO_DROP
                                                                                 : STUDIO_CANCEL;
      }
      if (ev.type == SDL_ACTIVEEVENT && !ev.active.gain &&
          (ev.active.state & (SDL_APPINPUTFOCUS | SDL_APPMOUSEFOCUS | SDL_APPACTIVE))) {
        drag->active = 0;
        return STUDIO_CANCEL;
      }
      if (ev.type == SDL_MOUSEMOTION) {
        drag->x = ev.motion.x * 960 / s->w;
        drag->y = ev.motion.y * 672 / s->h;
        /* Coalesce consecutive movements without jumping past a button release. */
        SDL_Event next;
        if (SDL_PeepEvents(&next, 1, SDL_PEEKEVENT, SDL_ALLEVENTS) == 1 && next.type == SDL_MOUSEMOTION)
          continue;
        return 0;
      }
      if (ev.type == SDL_KEYDOWN) {
        if (ev.key.keysym.sym != SDLK_ESCAPE) continue;
        drag->active = 0;
        return STUDIO_CANCEL;
      }
      if (ev.type == SDL_MOUSEBUTTONDOWN) {
        if (ev.button.button != SDL_BUTTON_LEFT) continue;
        drag->active = 0;
      }
      if (ev.type == SDL_VIDEORESIZE) drag->active = 0;
    }
    if (ev.type == SDL_QUIT) {
      SDL_PushEvent(&ev);
      return drag ? STUDIO_QUIT : GO_BACK;
    }
    if (ev.type == SDL_VIDEORESIZE) {
      gfx_handle_resize(ev.resize.w, ev.resize.h);
      return 0;
    }
    if (ev.type == SDL_VIDEOEXPOSE) return 0;
    if (ev.type == SDL_KEYDOWN) {
      *key = ev.key.keysym;
      if (key->sym == SDLK_ESCAPE) return GO_BACK;
      if (key->sym == SDLK_RETURN || key->sym == SDLK_KP_ENTER) return SAVE;
      return 0;
    }
    if (ev.type == SDL_MOUSEBUTTONDOWN && (ev.button.button == 4 || ev.button.button == 5)) {
      key->sym = ev.button.button == 4 ? SDLK_UP : SDLK_DOWN;
      if (drag) return STUDIO_WHEEL + (ev.button.x * 960 / s->w >= 480);
      return 0;
    }
    int move = ev.type == SDL_MOUSEMOTION;
    if (!move && (ev.type != SDL_MOUSEBUTTONDOWN || ev.button.button != SDL_BUTTON_LEFT)) continue;
    int x = (move ? ev.motion.x : ev.button.x) * 960 / s->w;
    int y = (move ? ev.motion.y : ev.button.y) * 672 / s->h;
    int id = 0;
    for (int i = 0; i < used; i++) {
      Area a = areas[i];
      if (x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h) id = a.id;
    }
    if (drag && !move && id >= FIRST && id < FIRST + STUDIO_ROWS) *drag = (StudioDrag){1, x, y};
    if (move && hover == id) continue;
    hover = id;
    return move ? 0 : id;
  }
}

static int form_event(SDL_keysym *key, int animate) { return form_event_with_drag(key, animate, NULL); }

static int read_event(SDL_keysym *key) { return form_event(key, 0); }

/* Cursor positions are UTF-8 byte offsets, always on character boundaries. */
static size_t prev_char(const char *s, size_t pos) {
  if (pos) --pos;
  while (pos && (s[pos] & 0xc0) == 0x80)
    --pos;
  return pos;
}
static size_t next_char(const char *s, size_t pos) {
  if (s[pos]) ++pos;
  while ((s[pos] & 0xc0) == 0x80)
    ++pos;
  return pos;
}
static int type_text(SDL_keysym key, char *s, size_t size, size_t *cursor) {
  size_t end = strlen(s), pos = *cursor;
  int ctrl = key.mod & (KMOD_CTRL | KMOD_META);
  if (ctrl && (key.sym == SDLK_u || key.sym == SDLK_a)) {
    if (key.sym == SDLK_u) s[0] = 0;
    pos = 0;
  } else if (key.sym == SDLK_HOME)
    pos = 0;
  else if (key.sym == SDLK_END)
    pos = end;
  else if (key.sym == SDLK_LEFT)
    pos = prev_char(s, pos);
  else if (key.sym == SDLK_RIGHT)
    pos = next_char(s, pos);
  else if (key.sym == SDLK_BACKSPACE && pos) {
    size_t before = prev_char(s, pos);
    memmove(s + before, s + pos, end - pos + 1);
    pos = before;
  } else if (key.sym == SDLK_DELETE && pos < end) {
    size_t after = next_char(s, pos);
    memmove(s + pos, s + after, end - after + 1);
  } else {
    char input[2050] = {0};
    unsigned u = key.unicode;
    if (ctrl && key.sym == SDLK_v) {
      if (clipboard_get_field(input, sizeof input) < 0) {
        secret_clear(input, sizeof input);
        return 0;
      }
    } else if (!ctrl && u >= 32 && u < 127)
      input[0] = (char)u;
    else if (!ctrl && u >= 160 && u <= 255) {
      input[0] = (char)(0xc0 | (u >> 6));
      input[1] = (char)(0x80 | (u & 63));
    } else if (!ctrl && size == 2048 && u == '\n')
      input[0] = '\n';
    size_t n = strlen(input);
    if (n + end >= size) {
      secret_clear(input, sizeof input);
      return 0;
    }
    memmove(s + pos + n, s + pos, end - pos + 1);
    memcpy(s + pos, input, n);
    secret_clear(input, sizeof input);
    pos += n;
  }
  *cursor = pos;
  return 1;
}
static void field(int id, int x, int y, int w, const char *title, char *s, int active, size_t pos) {
  int hot = area(id, x, y, w, 44);
  L(x, y - 18, title, 15, UI, active ? ACCENT : DIM);
  panel(x, y, w, 44, 7, active ? ACCENT : hot ? DIM : EDGE, BASE);
  size_t left = 0;
  int caret = 0;
  if (active) {
    char c = s[pos];
    s[pos] = 0;
    while (left < pos && measure(s + left, 16, MONO) > w - 34)
      left = next_char(s, left);
    caret = measure(s + left, 16, MONO);
    s[pos] = c;
  }
  label(x + 12, y + 22, s + left, 16, MONO, INK, w - 24);
  if (active) rect(x + 12 + caret, y + 12, 2, 20, 0, ACCENT);
}
/* Reusable keyboard-first picker. The array and the strings stay owned
 * by the caller. Activating a row still needs an explicit Enter or click. */
static int picker_match(const char *item, const char *filter) {
  if (!*filter) return 1;
  for (; *item; ++item) {
    int i = 0;
    while (filter[i] && item[i] && tolower((unsigned char)item[i]) == tolower((unsigned char)filter[i]))
      ++i;
    if (!filter[i]) return 1;
  }
  return 0;
}

void signal_find_text(void) {
  const int capacity = gfx_history_rows + cfg_rows;
  GfxTextRow *rows = calloc(capacity, sizeof *rows);
  int *matches = malloc(capacity * sizeof *matches);
  if (!rows || !matches) goto finish;
  int count = gfx_history_snapshot(rows, capacity);
  enum { VISIBLE = 8 };
  int first = 0, selected = 0, n = 0, refresh = 1, copied = 0;
  char query[81] = "";
  size_t cursor = 0;
  while (start_dialog(T("Find in terminal", "Sök i terminalen", "Terminal durchsuchen"), 1)) {
    if (refresh) {
      n = first = selected = refresh = 0;
      for (int i = 0; i < count; ++i)
        if (picker_match(rows[i].text, query)) matches[n++] = i;
    }
    if (selected >= n) selected = n - 1;
    if (selected < 0) selected = 0;
    if (selected < first) first = selected;
    if (selected >= first + VISIBLE) first = selected + 1 - VISIBLE;
    field(9, 86, 122, 628, T("Search this tab", "Sök i denna flik", "Diesen Tab durchsuchen"),
          query, 1, cursor);
    char number[48];
    snprintf(number, sizeof number, "%d / %d", n ? selected + 1 : 0, n);
    right(873, 144, number, 15, MONO, MINT);
    for (int j = first; j < n && j < first + VISIBLE; ++j) {
      const GfxTextRow *r = rows + matches[j];
      int y = 178 + 40 * (j - first), active = selected == j;
      int hot = area(FIRST + j - first, 76, y, 806, 39);
      if (active || hot) rect(76, y, 806, 38, 4, active ? SELECTED : SUBTLE);
      if (active) rect(76, y, 3, 38, 0, ACCENT);
      if (r->back > 0)
        snprintf(number, sizeof number, "-%d", r->back);
      else
        strcpy(number, "Live");
      right(151, y + 19, number, 13, MONO, r->back > 0 ? SOFT : MINT);
      label(168, y + 19, r->text, 14, MONO, active ? ACCENT : INK, 703);
    }
    if (!n) label(90, 218, T("No matches", "Inga träffar", "Keine Treffer"), 16, UI, DIM, 690);
    label(64, 544,
          copied ? T("Line copied", "Rad kopierad", "Zeile kopiert")
                 : T("Newest first    Up / Down  Select    Esc  Cancel",
                     "Nyaste först    Upp / ner  Välj    Esc  Avbryt",
                     "Neueste zuerst    Hoch / Runter  Wählen    Esc  Abbrechen"),
          15, MONO, DIM, 830);
    button(GO_BACK, 60, 148, T("Back", "Tillbaka", "Zurück"), SUBTLE);
    if (n) {
      button(REMOVE, 400, 205, T("Copy line", "Kopiera rad", "Zeile kopieren"), SUBTLE);
      button(SAVE, 620, 280, T("Enter  Jump to line", "Enter  Gå till rad", "Enter  Zur Zeile"),
             ACCENT);
    }
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK) break;
    copied = 0;
    if (id >= FIRST && id < FIRST + VISIBLE)
      selected = first + id - FIRST;
    else if (n && id == SAVE) {
      int back = rows[matches[selected]].back;
      gfx_set_offset(gfx_maxoffset - (back > 0 ? back : 0) * cfg_columns);
      break;
    } else if (n && (id == REMOVE || (k.sym == SDLK_c && (k.mod & (KMOD_CTRL | KMOD_META)))))
      copied = clipboard_copy_text(rows[matches[selected]].text);
    else if (k.sym == SDLK_DOWN)
      ++selected;
    else if (k.sym == SDLK_UP)
      --selected;
    else if (k.sym == SDLK_PAGEUP)
      selected -= VISIBLE;
    else if (k.sym == SDLK_PAGEDOWN)
      selected += VISIBLE;
    else if (k.sym != SDLK_UNKNOWN) {
      char old[81];
      strcpy(old, query);
      type_text(k, query, sizeof query, &cursor);
      refresh = strcmp(old, query) != 0;
    }
  }
  secret_clear(rows, capacity * sizeof *rows);
finish:
  free(matches);
  free(rows);
  gfx_set_offset(gfx_offset);
  gfx_vbl();
}

static int choose_items(const char *title, const char *hint, const char *const *items, int count,
                        const char *confirm, int first_folder) {
  enum { VISIBLE = 7 };
  char query[96] = "", number[40];
  int selected = 0, first = 0, result = -1;
  size_t cursor = 0;
  if (count < 0 || count > 1000000) return -1;
  int *matches = calloc(count ? count : 1, sizeof *matches);
  if (!matches) return -1;
  while (start_dialog(title, 1)) {
    int n = 0;
    for (int i = 0; i < count; ++i)
      if (picker_match(items[i], query)) matches[n++] = i;
    if (selected >= n) selected = n ? n - 1 : 0;
    if (selected < 0) selected = 0;
    if (selected < first) first = selected;
    if (selected >= first + VISIBLE) first = selected + 1 - VISIBLE;
    field(9, 88, 124, 704, T("Search", "Sök", "Suchen"), query, 1, cursor);
    snprintf(number, sizeof number, "%d/%d", n ? selected + 1 : 0, n);
    right(873, 146, number, 14, MONO, MINT);
    for (int j = first; j < n && j < first + VISIBLE; ++j) {
      int y = 184 + 45 * (j - first), active = selected == j;
      int hot = area(FIRST + j - first, 84, y, 792, 42);
      if (active || hot) rect(84, y, 792, 42, 4, active ? SELECTED : SUBTLE);
      if (active) rect(84, y, 3, 42, 0, ACCENT);
      int folder = matches[j] >= first_folder;
      if (folder) icon(102, y + 11, FOLDER, PEACH);
      label(folder ? 136 : 103, y + 21, items[matches[j]], 15, active ? CODE : MONO,
            active ? ACCENT : INK, folder ? 696 : 729);
      if (active) icon(841, y + 11, ENTER, ACCENT);
    }
    if (!n) label(104, 221, T("No matches", "Inga träffar", "Keine Treffer"), 16, UI, DIM, 690);
    buttons(hint, n ? confirm : NULL, 0);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK) break;
    if (id >= FIRST && first + id - FIRST < n) {
      result = matches[first + id - FIRST];
      break;
    }
    if (id == SAVE && n) {
      result = matches[selected];
      break;
    }
    if (k.sym == SDLK_DOWN)
      ++selected;
    else if (k.sym == SDLK_UP)
      --selected;
    else if (k.sym == SDLK_PAGEDOWN)
      selected += VISIBLE;
    else if (k.sym == SDLK_PAGEUP)
      selected -= VISIBLE;
    else if (k.sym != SDLK_UNKNOWN && type_text(k, query, sizeof query, &cursor))
      first = selected = 0;
  }
  free(matches);
  return result;
}

int signal_choose(const char *title, const char *hint, const char *const *items, int count,
                  const char *confirm) {
  return choose_items(title, hint, items, count, confirm, count);
}

static const char *invalid(void) {
  return T("Check the value and length.", "Kontrollera värde och längd.", "Wert und Länge prüfen.");
}
static void play_clip(void) {
  Uint32 at = 0, last = SDL_GetTicks(), duration = replay_length();
  int paused = 0;
  while (duration && start_dialog(T("Session replay", "Återuppspelning", "Wiedergabe"), 1)) {
    Uint32 now = SDL_GetTicks();
    if (!paused) at = now - last >= duration - at ? duration : at + now - last;
    if (at == duration) paused = 1;
    last = now;
    const Thumbnail *image = replay_frame(at);
    if (!image) break;
    draw_thumbnail(160, 94, 640, 402, image);
    char clock[64];
    snprintf(clock, sizeof clock, "%u:%02u / %u:%02u", at / 60000, at / 1000 % 60, duration / 60000,
             duration / 1000 % 60);
    rect(160, 505, 640, 4, 0, EDGE);
    if (at) rect(160, 505, 640 * at / duration, 4, 0, ACCENT);
    label(326, 602, clock, 15, MONO, INK, 236);
    buttons(T("Space  Play / Pause       Left / Right  Seek 5 s",
              "Mellanslag  Spela / Pausa      Pilar  Hoppa 5 s",
              "Leertaste  Start / Pause      Pfeile  5 s springen"),
            paused ? T("Play", "Spela", "Start") : T("Pause", "Pausa", "Pause"), 0);
    SDL_keysym key;
    int id = form_event(&key, !paused);
    if (id == GO_BACK) break;
    if (id == SAVE || key.sym == SDLK_SPACE) {
      if (at == duration) at = 0;
      paused = !paused;
    } else if (key.sym == SDLK_LEFT)
      at = at > 5000 ? at - 5000 : 0;
    else if (key.sym == SDLK_RIGHT)
      at = at + 5000 < duration ? at + 5000 : duration;
    if (paused || id == SAVE || key.sym != SDLK_UNKNOWN) last = SDL_GetTicks();
  }
}

int signal_replay(int can_record) {
  const char *names[3];
  int action[3], n = 0;
  if (replay_length()) {
    names[n] = T("Play last recording", "Spela senaste inspelning", "Letzte Aufnahme abspielen");
    action[n++] = 0;
    names[n] = T("Clear recording", "Radera inspelning", "Aufnahme löschen");
    action[n++] = 1;
  }
  if (can_record) {
    names[n] = T("Record terminal screen   /   replaces last recording",
                 "Spela in terminalen   /   ersätter senaste inspelning",
                 "Bildschirm aufnehmen   /   ersetzt letzte Aufnahme");
    action[n++] = 2;
  }
  int id = signal_choose(T("Session replay", "Återuppspelning", "Wiedergabe"),
                         can_record ? T("RAM only. Stop with Esc. Never record private text.",
                                        "Bara i minnet. Esc stoppar. Undvik privat text.",
                                        "Nur im RAM. Esc stoppt. Keine privaten Daten aufnehmen.")
                                    : T("Connect and finish login to start recording.",
                                        "Anslut och logga in innan du spelar in.",
                                        "Zum Aufnehmen verbinden und anmelden."),
                         names, n, T("Select", "Välj", "Auswählen"));
  if (id >= 0) {
    if (action[id] == 0) play_clip();
    if (action[id] == 1) replay_clear();
    if (action[id] == 2) return 1;
  }
  return 0;
}

void signal_notes(const char *name, const char *host, int port) {
  char text[2048];
  snprintf(text, sizeof text, "%s", cfg_get_bookmark_note(host, port));
  size_t pos = strlen(text);
  const char *error = NULL;
  while (start(T("Board notes", "Anteckningar", "Notizen"))) {
    label(174, 134, name, 20, BOLD, ACCENT, 610);
    rect(173, 167, 614, 305, 7, BASE);
    size_t lines[2049], n = 0, focus = 0;
    for (size_t i = 0;;) {
      lines[n] = i;
      if (i <= pos) focus = n;
      n++;
      int width = 0;
      while (text[i] && text[i] != '\n' && width++ < 56)
        i = next_char(text, i);
      if (!text[i]) break;
      if (text[i] == '\n') i++;
    }
    for (size_t i = focus > 10 ? focus - 10 : 0, row = 0; i < n && row < 11; i++, row++) {
      size_t a = lines[i], b = i + 1 < n ? lines[i + 1] : strlen(text);
      if (b > a && text[b - 1] == '\n') --b;
      char last = text[b];
      text[b] = 0;
      int y = 192 + (int)row * 25;
      label(188, y, text + a, 16, MONO, INK, 580);
      if (i == focus) {
        char c = text[pos];
        text[pos] = 0;
        rect(188 + measure(text + a, 16, MONO), y - 10, 2, 20, 0, ACCENT);
        text[pos] = c;
      }
      text[b] = last;
    }
    buttons(error ? error
                  : T("Local notes only. Use F9 for passwords. Ctrl+Enter saves.",
                      "Lokala anteckningar. F9 för lösenord. Ctrl+Enter sparar.",
                      "Lokale Notizen. F9 für Passwörter. Strg+Enter speichert."),
            T("Save notes", "Spara", "Speichern"), 0);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK) break;
    if (id == SAVE && k.sym && !(k.mod & (KMOD_CTRL | KMOD_META))) {
      k.unicode = '\n';
      id = 0;
    }
    if (id == SAVE) {
      int safe = 1;
      for (char *p = text; p;) {
        p += strspn(p, " \t");
        if (!strncmp(p, "login=", 6) || !strncmp(p, "login:", 6) || !strncmp(p, "login-ref=", 10) ||
            !strncmp(p, "login-held=", 11))
          safe = 0;
        p = strchr(p, '\n');
        if (p) ++p;
      }
      if (safe && cfg_set_bookmark_note(host, port, text)) break;
      error = T("Notes could not be saved. Set logins with F9.", "Kunde inte spara. F9 för inloggning.",
                "Speichern fehlgeschlagen. Login mit F9 einrichten.");
    } else if (k.sym == SDLK_UP && focus)
      pos = lines[focus - 1];
    else if (k.sym == SDLK_DOWN && focus + 1 < n)
      pos = lines[focus + 1];
    else if (k.sym)
      error = type_text(k, text, sizeof text, &pos) ? NULL : invalid();
  }
  secret_clear(text, sizeof text);
}

static int next_profile(int current, int delta) {
  int platform = profiles[current].platform;
  do
    current = (current + PROFILE_COUNT + delta) % PROFILE_COUNT;
  while (profiles[current].platform != platform);
  return current;
}
int signal_board_form(int index, const char *name, const char *host, int port, int mode, int remove) {
  enum { PLATFORM_FIRST = 50, PREV_FACE = 54, NEXT_FACE };

  if ((unsigned)mode >= PROFILE_COUNT) mode = C64_ROM;
  char alias[28] = {0}, address[256] = {0}, number[6] = {0};
  int existing = index >= 0 && index < cfg_numbookmarks;
  if (!existing && remove) return -1;
  if (name && strlen(name) < sizeof alias) strcpy(alias, name);
  if (host) snprintf(address, sizeof address, "%s", host);
  snprintf(number, sizeof number, "%u", port > 0 && port <= 65535 ? (unsigned)port : 6400u);
  char *values[] = {alias, address, number};
  size_t limits[] = {sizeof alias, sizeof address, sizeof number};
  int focus = 0, confirm = remove ? REMOVE : 0;
  size_t pos = strlen(alias);
  const char *error = NULL;
  const char *title = existing ? T("Edit board", "Ändra BBS", "Board bearbeiten")
                               : T("Add board", "Lägg till BBS", "Board hinzufügen");
  while (start(title)) {
    field(FIRST, 174, 157, 612, T("Board name", "Namn", "Name"), alias, focus == 0 && !confirm, pos);
    field(FIRST + 1, 174, 250, 456,
          T("Host or IP address", "Värd eller IP-adress", "Host oder IP-Adresse"), address,
          focus == 1 && !confirm, pos);
    field(FIRST + 2, 646, 250, 140, "Port", number, focus == 2 && !confirm, pos);
    L(174, 324,
      T("Use tls:// before the host for direct TLS.", "Skriv tls:// före värdnamnet för TLS.",
        "Für direktes TLS vor dem Host tls:// eingeben."),
      14, UI, DIM);
    const DisplayProfile *p = &profiles[mode];
    for (int i = 0; i < 4; i++) {
      int x = 174 + i * 155, hot = area(PLATFORM_FIRST + i, x, 348, 147, 37);
      int active = p->platform == i;
      panel(x, 348, 147, 37, 6, active ? ACCENT : hot ? MINT : EDGE, active ? SELECTED : BASE);
      const char *name = platform_names[i];
      L(x + 73 - measure(name, 16, BOLD) / 2, 366, name, 16, BOLD, active ? ACCENT : INK);
    }
    int w = existing ? 467 : 612;
    int prev = area(PREV_FACE, 174, 398, 41, 87), next = area(NEXT_FACE, 215, 398, w - 41, 87);
    panel(174, 398, w, 87, 7, focus == 3 ? ACCENT : prev || next ? MINT : EDGE, BASE);
    icon(184, 431, BACK, prev ? INK : ACCENT);
    icon(174 + w - 31, 431, ARROW, next ? INK : ACCENT);
    label(220, 422, p->name, 17, BOLD, INK, w - 92);
    char desc[96];
    snprintf(desc, sizeof desc, "%s %dx%d  /  %dx%d  /  %s", p->face, p->width, p->height, p->columns,
             p->rows, profile_encoding(mode));
    label(220, 458, desc, 13, MONO, MINT, w - 92);
    if (existing && !confirm) {
      int hot = area(NOTES, 652, 398, 134, 87);
      panel(652, 398, 134, 87, 6, hot ? ACCENT : EDGE, SUBTLE);
      L(668, 423, T("Notes", "Anteckningar", "Notizen"), 15, UI, INK);
      L(668, 458, "F6", 14, MONO, ACCENT);
      button(REMOVE, 329, 182, T("Remove board", "Ta bort BBS", "Board entfernen"), SUBTLE);
    }
    const char *hint =
        error ? error
        : confirm == REMOVE
            ? (cfg_board_forgets_login(index, NULL, 0)
                   ? T("Remove this board and its saved login?", "Ta bort BBS och sparad inloggning?",
                       "Board und Login entfernen?")
                   : T("Remove this board from your directory?", "Ta bort från Sparade?",
                       "Aus gespeicherten Boards entfernen?"))
        : confirm ? T("Changing the address removes the previous login. Continue?",
                      "Adressbytet tar bort tidigare inloggning. Fortsätta?",
                      "Neue Adresse löscht den bisherigen Login. Fortfahren?")
                  : T("Tab to profile. Space changes platform. Left / right changes font.",
                      "Tab till profil. Mellanslag byter plattform. Piltangenter byter typsnitt.",
                      "Tab zum Profil. Leertaste wechselt Plattform. Pfeile ändern Schrift.");
    buttons(hint,
            confirm ? T("Confirm", "Bekräfta", "Bestätigen")
                    : T("Save board", "Spara BBS", "Board speichern"),
            !!confirm);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK) {
      if (!confirm || remove) break;
      confirm = 0;
      continue;
    }
    if (confirm && id != SAVE) continue;
    if (k.sym || id) error = NULL;
    if (id == REMOVE || (existing && k.sym == SDLK_DELETE && (k.mod & (KMOD_CTRL | KMOD_META)))) {
      confirm = REMOVE;
    } else if (id == NOTES || (existing && k.sym == SDLK_F6))
      signal_notes(cfg_bookmark_alias[index], cfg_bookmark_host[index], cfg_bookmark_port[index]);
    else if (id == SAVE) {
      int deleting = confirm == REMOVE, p = cfg_parse_port(number);
      int n = cfg_numbookmarks;
      if (!deleting) {
        if (!alias[0] || *alias == ' ' || alias[strlen(alias) - 1] == ' ' || strchr(alias, ',')) {
          error = T("Enter a name without commas or outer spaces.",
                    "Ange namn utan kommatecken eller yttre mellanslag.",
                    "Name ohne Kommas oder äußere Leerzeichen eingeben.");
          focus = 0;
          pos = strlen(alias);
          continue;
        }
        const char *raw = !strncmp(address, "tls://", 6) ? address + 6 : address;
        if (!cfg_valid_host(address) || (strchr(raw, ':') && strchr(raw, ':') == strrchr(raw, ':')) ||
            !p) {
          error =
              T("Check the host and separate port (1–65535).", "Kontrollera värd och port (1–65535).",
                "Host und separaten Port prüfen (1–65535).");
          focus = p ? 1 : 2;
          pos = strlen(values[focus]);
          continue;
        }
        if (!existing && n >= BOOKMARK_LIMIT) {
          error = T("Directory full.", "Katalogen är full.", "Verzeichnis voll.");
          continue;
        }
        if (!confirm && cfg_board_forgets_login(index, address, p)) {
          confirm = SAVE;
          continue;
        }
      }
      if (cfg_update_board(index, alias, deleting ? NULL : address, p, mode, !!confirm))
        return deleting ? -2 : existing ? index : n;
      error = T("Change failed. Check folder permissions and keyring.",
                "Kontrollera behörigheter och nyckelring.", "Berechtigungen und Schlüsselbund prüfen.");
      confirm = 0;
    } else if (id >= PLATFORM_FIRST && id < PREV_FACE) {
      focus = 3;
      if (id - PLATFORM_FIRST != profiles[mode].platform) mode = platform_default(id - PLATFORM_FIRST);
    } else if (id == PREV_FACE || id == NEXT_FACE) {
      focus = 3;
      mode = next_profile(mode, id == PREV_FACE ? -1 : 1);
    } else if (id >= FIRST && id < FIRST + 3) {
      focus = id - FIRST;
      pos = strlen(values[focus]);
    } else if (k.sym == SDLK_TAB || k.sym == SDLK_DOWN || k.sym == SDLK_UP) {
      focus = (focus + (k.sym == SDLK_UP || (k.mod & KMOD_SHIFT) ? 3 : 1)) % 4;
      pos = focus == 3 ? 0 : strlen(values[focus]);
    } else if (focus == 3) {
      if (k.sym == SDLK_SPACE)
        mode = platform_default((profiles[mode].platform + 1) % 4);
      else if (k.sym == SDLK_RIGHT || k.sym == SDLK_LEFT)
        mode = next_profile(mode, k.sym == SDLK_RIGHT ? 1 : -1);
    } else if (!type_text(k, values[focus], limits[focus], &pos))
      error = invalid();
  }
  return -1;
}

int signal_disk_format(void) {
  int choice = 0;
  const char *format[] = {"D64", "D71", "D81"};
  const char *model[] = {"1541   /   35", "1571   /   70", "1581   /   80"};
  while (start(T("New disk image", "Ny diskavbild", "Neues Diskettenimage"))) {
    L(177, 145, T("Choose a disk format", "Välj diskformat", "Format wählen"), 20, BOLD, INK);
    for (int i = 0; i < 3; i++) {
      int y = 191 + 91 * i;
      int hot = area(FIRST + i, 174, y, 612, 72);
      panel(174, y, 612, 72, 8, i == choice ? ACCENT : EDGE, hot ? SUBTLE : BASE);
      disk(199, y + 21, i);
      L(260, y + 36, format[i], 22, BOLD, i == choice ? ACCENT : INK);
      L(383, y + 36, model[i], 16, MONO, DIM);
      L(526, y + 36, T("tracks", "spår", "Spuren"), 16, UI, DIM);
      char num[] = {(char)('1' + i), 0};
      L(738, y + 36, num, 17, MONO, ACCENT);
    }
    buttons(T("Press 1, 2 or 3", "Tryck 1, 2 eller 3", "1, 2 oder 3 drücken"),
            T("Continue", "Fortsätt", "Weiter"), 0);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK) break;
    if (id == SAVE) return choice;
    if (id >= FIRST) return id - FIRST;
    if (k.sym >= SDLK_1 && k.sym <= SDLK_3) return k.sym - SDLK_1;
    if (k.sym == SDLK_DOWN || k.sym == SDLK_UP) choice = (choice + (k.sym == SDLK_DOWN ? 1 : 2)) % 3;
  }
  return -1;
}

static void greetings(unsigned ticks) {
  const char *s =
      "+++ GREETZ TO THE SYSOPS  /  CRACKERS  /  MODEM TRADERS  /  SWAPPERS  /  "
      "CODERS  /  PIXEL ARTISTS  /  TRACKER MUSICIANS  /  AND EVERYONE STILL DIALING IN ...     ";
  int length = (int)strlen(s);
  unsigned shift = ticks / 13;
  for (int i = 0; i < 64; i++) {
    int x = 70 + 13 * i - shift % 13;
    if (x < 62) continue;
    char ch[2] = {s[(i + shift / 13) % length], 0};
    label(x, 547 + (int)(9 * sin(i * .30 + ticks * .004)), ch, 18, CODE, i % 12 < 6 ? ACCENT : MINT,
          15);
  }
}

void signal_about(void) {
  enum { PAUSE = 4, HEAR, NEXT };
  unsigned ticks = 0, last = SDL_GetTicks();
  int page = COVER, paused = 0;
  const char *tabs[] = {"CGTerm", "Modem", "BBS", "Warez", T("Demoscene", "Demoscenen", "Demoszene")};
  const Uint32 colors[] = {ACCENT, MINT, PEACH, 0xff95bc, VIOLET};
  while (start_dialog(T("About CGTerm", "Om CGTerm", "Über CGTerm"), 1)) {
    unsigned now = SDL_GetTicks();
    if (!paused) ticks += now - last;
    last = now;
    right(830, 51, "CGTERM.NFO", 15, CODE, VIOLET);
    for (int i = 0; i < SCENE_PAGES; i++) {
      int x = 61 + i * 168;
      int hot = area(FIRST + i, x, 85, 166, 46);
      char number[] = {'[', (char)('1' + i), ']', 0};
      rect(x, 85, 166, 46, 0, i == page ? SUBTLE : hot ? EDGE : PANEL);
      if (i == page) rect(x, 128, 166, 3, 0, colors[i]);
      label(x + 12, 107, number, 14, CODE, colors[i], 36);
      label(x + 48, 107, tabs[i], 16, BOLD, i == page ? INK : DIM, 116);
    }
    scene_draw(page, ticks);
    if (page == MODEMS) {
      int hot = area(HEAR, 79, 442, 284, 46);
      panel(79, 442, 284, 46, 5, hot ? INK : MINT, BASE);
      icon(96, 455, SPEAKER, MINT);
      label(129, 465, T("[M] Play handshake", "[M] Lyssna på modemet", "[M] Modem anhören"), 16, BOLD,
            INK, 225);
    }
    greetings(ticks);
    button(GO_BACK, 60, 130, T("Back", "Tillbaka", "Zurück"), SUBTLE);
    button(PAUSE, 207, 250,
           paused ? T("Space   Resume", "Mellanslag   Fortsätt", "Leertaste   Weiter")
                  : T("Space   Pause", "Mellanslag   Paus", "Leertaste   Pause"),
           SUBTLE);
    right(658, 602, T("Left / Right", "Vänster / Höger", "Links / Rechts"), 14, MONO, DIM);
    button(NEXT, 681, 219,
           page == SCENE_PAGES - 1 ? T("Cover", "Omslag", "Titelseite")
                                   : T("Next page  >", "Nästa sida  >", "Nächste Seite  >"),
           colors[page]);
    SDL_keysym k;
    int id = form_event(&k, !paused);
    if (id == GO_BACK || id == SAVE) return;
    if (id >= FIRST && id < FIRST + SCENE_PAGES)
      page = id - FIRST;
    else if (k.sym >= SDLK_1 && k.sym <= SDLK_5)
      page = k.sym - SDLK_1;
    else if (id == PAUSE || k.sym == SDLK_SPACE)
      paused = !paused;
    else if (id == NEXT || k.sym == SDLK_RIGHT || k.sym == SDLK_DOWN || k.sym == SDLK_PAGEDOWN ||
             (k.sym == SDLK_TAB && !(k.mod & KMOD_SHIFT)))
      page = (page + 1) % SCENE_PAGES;
    else if (k.sym == SDLK_LEFT || k.sym == SDLK_UP || k.sym == SDLK_PAGEUP || k.sym == SDLK_TAB)
      page = (page + SCENE_PAGES - 1) % SCENE_PAGES;
    else if (page == MODEMS && (id == HEAR || k.sym == SDLK_m)) {
      signal_dialer(1);
      last = SDL_GetTicks();
    }
  }
}

static const char *stage_name(int i) {
  const char *stages[] = {T("Dial tone", "Kopplingston", "Wählton"),
                          "DTMF",
                          T("Ringback", "Rington", "Freiton"),
                          "ANSam",
                          T("V.8 exchange", "V.8-utbyte", "V.8-Austausch"),
                          T("Line probing", "Linjetest", "Leitungstest"),
                          T("Training", "Träning", "Training"),
                          "CONNECT"};
  return stages[i];
}

static const char *result_name(enum ModemTrack track) {
  switch (track) {
  case HANDSHAKE:
    return "CONNECT";
  case BUSY_TONE:
    return "BUSY";
  case VACANT_LINE:
    return "NO CARRIER";
  case RING_OUT:
    return "NO ANSWER";
  }
  return "";
}

static void scope(const ModemPlayer *p, unsigned ms) {
  rect(170, 170, 620, 104, 0, BLACK);
  for (int i = 0; i < 31; i++)
    rect(180 + 20 * i, 173, 1, 98, 0, SELECTED);
  for (int i = 0; i < 5; i++)
    rect(170, 182 + i * 20, 620, 1, 0, SELECTED);
  int end = ms * MODEM_RATE / 1000;
  int last = 222;
  for (int i = 0; i < 610; ++i) {
    int pos = end - 610 + i;
    int y = 222;
    if (p->pcm && pos >= 0 && (unsigned)pos < p->duration * MODEM_RATE / 1000)
      y -= p->pcm[pos] * 47 / 23000;
    rect(175 + i, y < last ? y : last, 1, abs(y - last) + 2, 0, ACCENT);
    last = y;
  }
  if (p->duration) rect(170, 274, 620 * ms / p->duration, 3, 0, MINT);
}

/* This exchange is a fixed playlist of locally synthesized sound effects.
 * No dialing input, directory lookup, device or network access. */
static const enum ModemTrack lines[] = {BUSY_TONE, HANDSHAKE,   VACANT_LINE, RING_OUT,
                                        BUSY_TONE, VACANT_LINE, HANDSHAKE,   BUSY_TONE};
static const unsigned stage_ms[] = {0,          MODEM_DIAL,  MODEM_RING,  MODEM_ANSWER,
                                    MODEM_MENU, MODEM_PROBE, MODEM_TRAIN, MODEM_DURATION};

void signal_dialer(int preview) {
  ModemPlayer p = {0};
  int active = -1, selected = 0, next = 0, done = 0, sweep = 0;
  int play = preview, failed = 0;
  char number[] = "2125550140";
  if (preview) number[9] = '8';
  const char *title = preview ? T("Modem preview", "Modemljud", "Modemvorschau") : "War Dialer";
  while (start(title)) {
    if (play) {
      active = selected;
      if (!preview) number[9] = (char)('0' + active);
      enum ModemTrack track = preview ? HANDSHAKE : lines[active];
      failed = !modem_start(&p, number, track);
      if (failed) {
        /* Still show the scope and the simulated results with audio muted. */
        p.mixer = 0;
        p.slot = -1;
        p.started = SDL_GetTicks();
        p.pcm = modem_render(number, track);
      }
      play = 0;
    }
    unsigned ms = active < 0 ? 0 : SDL_GetTicks() - p.started;
    if (active >= 0 && (ms >= p.duration || (!failed && !modem_playing(&p)))) {
      modem_stop(&p);
      done |= 1 << active;
      active = -1;
      if (sweep && ++next < 8) {
        selected = next;
        play = 1;
        continue;
      }
      sweep = 0;
      ms = 0;
    }
    int stage = 0;
    while (stage < 7 && ms >= stage_ms[stage + 1])
      stage++;
    char text[100];
    snprintf(text, sizeof text, "ATDT%s", number);
    L(170, 136, text, 23, CODE, INK);
    const char *state = active < 0 ? (done ? (preview ? "CONNECT" : "OK") : "READY")
                        : !preview && lines[active] != HANDSHAKE && ms >= MODEM_RING
                            ? (lines[active] == RING_OUT ? stage_name(2) : result_name(lines[active]))
                            : stage_name(stage);
    right(790, 136, state, 18, CODE, ACCENT);
    scope(&p, ms);
    L(170, 305,
      preview ? T("Handshake", "Handskakning", "Handshake")
              : T("Virtual exchange", "Virtuell växel", "Virtuelle Vermittlung"),
      18, BOLD, INK);
    right(790, 305, T("OFFLINE DEMO", "LOKAL DEMO", "OFFLINE-DEMO"), 14, CODE, MINT);
    for (int i = 0; i < 8; ++i) {
      int x = 170 + (i / 4) * 317, y = 328 + (i % 4) * 40;
      int hot = !preview && area(FIRST + i, x, y, 303, 36);
      int current = preview ? (active >= 0 ? i == stage : done && i == 7) : i == selected;
      rect(x, y, 303, 36, 4, current ? SELECTED : hot ? SUBTLE : BASE);
      if (preview) {
        snprintf(text, sizeof text, "%02u.%02u", stage_ms[i] / 1000, stage_ms[i] % 1000 / 10);
        label(x + 12, y + 18, text, 14, MONO, DIM, 65);
        label(x + 90, y + 18, stage_name(i), 16, CODE, current ? ACCENT : INK, 205);
      } else {
        snprintf(text, sizeof text, "212-555-014%d", i);
        label(x + 10, y + 18, text, 15, MONO, current ? ACCENT : INK, 158);
        right(x + 292, y + 18,
              i == active       ? "..."
              : done & (1 << i) ? result_name(lines[i])
                                : "--",
              15, CODE, (done & (1 << i)) && lines[i] == HANDSHAKE ? MINT : DIM);
      }
    }
    const char *msg =
        preview
            ? T("Space plays or stops the preview.", "Mellanslag startar eller stoppar.",
                "Leertaste startet oder stoppt.")
            : T("Space starts or stops the sweep. Click a line to play it. Enter replays.",
                "Mellanslag startar eller stoppar serien. Klicka på en linje. Enter spelar igen.",
                "Leertaste startet oder stoppt die Serie. Klick spielt eine Nummer. Enter wiederholt.");
    if (failed)
      msg = T("Silent demo. Check audio in Settings.", "Tyst demo. Kontrollera ljud i inställningar.",
              "Stumme Demo. Ton in Einstellungen prüfen.");
    buttons(msg,
            active >= 0 ? T("Stop", "Stoppa", "Stopp")
            : preview   ? T("Replay", "Spela igen", "Wiederholen")
                        : T("Start sweep", "Starta serie", "Serie starten"),
            0);
    if (!preview)
      button(REMOVE, 314, 242, T("Play selected", "Spela vald", "Auswahl abspielen"), SUBTLE);
    SDL_keysym key;
    int id = form_event(&key, active >= 0);
    if (id == GO_BACK) break;
    if ((id >= FIRST && id < FIRST + 8) || id == REMOVE || (id == SAVE && key.sym && !preview)) {
      if (id >= FIRST) selected = id - FIRST;
      sweep = 0;
      play = 1;
    } else if (id == SAVE || key.sym == SDLK_SPACE) {
      if (active >= 0) {
        modem_stop(&p);
        active = -1;
        sweep = 0;
      } else {
        if (next == 8) next = done = 0;
        sweep = !preview;
        selected = next;
        play = 1;
      }
    } else if (!preview && (key.sym == SDLK_UP || key.sym == SDLK_DOWN || key.sym == SDLK_LEFT ||
                            key.sym == SDLK_RIGHT)) {
      selected = (selected + (key.sym == SDLK_UP ? 7 : key.sym == SDLK_DOWN ? 1 : 4)) % 8;
    }
  }
  modem_stop(&p);
}

static char local_track[256], local_folder[256];
static int local_paused;
const char *signal_track(void) { return local_track; }
void signal_track_stop(void) {
  if (*local_track) {
    radio_monitor_local(0);
    music_stop();
    local_track[0] = local_folder[0] = 0;
    local_paused = 0;
  }
}
void signal_track_volume(void) {
  if (*local_track) music_set_volume((radio_info().volume * 128 + 50) / 100);
}

enum { NO_TUNE, TRACKER, SID_TUNE };
static int tune_kind(const char *name) {
  if (!name || strpbrk(name, "/\\:\r\n\"")) return NO_TUNE;
  const char *ext = strrchr(name, '.');
  if (!ext) return NO_TUNE;
  if (!SDL_strcasecmp(ext, ".sid")) return SID_TUNE;
  return !SDL_strcasecmp(ext, ".mod") || !SDL_strcasecmp(ext, ".xm") || !SDL_strcasecmp(ext, ".it") ||
                 !SDL_strcasecmp(ext, ".s3m")
             ? TRACKER
             : NO_TUNE;
}

static int play_tune(const char *folder, const char *name) {
  int type = tune_kind(name);
  if (!type || strlen(name) >= sizeof local_track || strlen(folder) >= sizeof local_folder)
    return 0;
  char path[640];
  struct stat st;
  int n = snprintf(path, sizeof path, "%s/%s", folder, name);
  if (n <= 0 || n >= (int)sizeof path || stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
      st.st_size > 16 * 1024 * 1024)
    return 0;
  if (type == SID_TUNE && !music_native_sid()) {
    if (!vice_start_sid(folder, name)) return 0;
    signal_track_stop();
    radio_stop();
    return 1;
  }
  int volume = (radio_info().volume * 128 + 50) / 100;
  if (!music_init_terminal(volume)) return 0;
  if (!(type == SID_TUNE ? music_play_sid(path) : music_play_local(path))) return 0;
  radio_stop();
  if (folder != local_folder) strcpy(local_folder, folder);
  strcpy(local_track, name);
  local_paused = 0;
  music_pause_local(0);
  signal_track_volume();
  radio_monitor_local(1);
  return 1;
}

/* Use a private path while a disk or a transfer selector is open underneath.
 * The selected directory is remembered only for this process. */
enum { MUSIC_CANCEL, MUSIC_PLAYING, MUSIC_VSID, MUSIC_BAD_FILE, MUSIC_BAD_SID, MUSIC_BAD_DIR };

static Dir *music_listing(const char *path) {
  struct stat st;
  if (!path || !*path || stat(path, &st) || !S_ISDIR(st.st_mode)) return NULL;
  Dir *list = dir_read(path);
  if (list && (list->blocksfree >= 0 || list->numentries > 999997)) {
    dir_free(list);
    return NULL;
  }
  return list;
}

static int compare_track(const void *a, const void *b) {
  return SDL_strcasecmp(*(const char *const *)a, *(const char *const *)b);
}

/* Refresh on demand so the next file can be a new download. Never launch
 * a separate player merely by skipping tracks. */
static int change_track(int direction) {
  Dir *dir = music_listing(local_folder);
  if (!dir) return 0;
  const char **tracks = calloc(dir->numentries + 1, sizeof *tracks);
  int ok = 0;
  if (tracks) {
    int count = 0;
    for (DirEntry *e = dir->firstentry; e && count < dir->numentries; e = e->next) {
      int kind = tune_kind(e->name);
      if (!e->pseudo && e->type != T_DIR && kind && (kind != SID_TUNE || music_native_sid()))
        tracks[count++] = e->name;
    }
    qsort(tracks, count, sizeof *tracks, compare_track);
    int current = 0;
    while (current < count && strcmp(tracks[current], local_track)) ++current;
    if (count > (current < count)) {
      int index;
      if (!direction) {
        index = SDL_GetTicks() % (count - (current < count));
        if (index >= current) ++index;
      } else if (current == count)
        index = direction > 0 ? 0 : count - 1;
      else
        index = (current + direction + count) % count;
      ok = play_tune(local_folder, tracks[index]);
    }
    free(tracks);
  }
  dir_free(dir);
  return ok;
}

static int choose_music(void) {
  static char folder[256];
  Dir *list = music_listing(folder);
  if (!list) {
    snprintf(folder, sizeof folder, "%s", cfg_dldir);
    list = music_listing(folder);
  }
  if (!list && cfg_homedir && strlen(cfg_homedir) < sizeof folder) {
    strcpy(folder, cfg_homedir);
    list = music_listing(folder);
  }
  while (list) {
    enum { UP, HOME_DIR, DOWNLOADS, SONGS };
    const char **names = calloc(list->numentries + SONGS, sizeof *names);
    if (!names) {
      dir_free(list);
      break;
    }
    names[UP] = T("[..]  Parent folder", "[..]  En nivå upp", "[..]  Übergeordneter Ordner");
    names[HOME_DIR] = T("[~]   Home", "[~]   Hem", "[~]   Benutzerordner");
    names[DOWNLOADS] = T("[DL]  Downloads", "[DL]  Hämtade filer", "[DL]  Downloads");
    int n = SONGS;
    for (DirEntry *e = list->firstentry; e && n < list->numentries + SONGS; e = e->next)
      if (!e->pseudo && e->type != T_DIR && tune_kind(e->name)) names[n++] = e->name;
    int folders = n;
    for (DirEntry *e = list->firstentry; e && n < list->numentries + SONGS; e = e->next) {
      if (e->pseudo || e->type != T_DIR || !e->name || path_is_disk_image(e->name)) continue;
      names[n++] = e->name;
    }
    int pick = choose_items(T("Open music file", "Öppna musikfil", "Musikdatei öffnen"), folder, names,
                            n, T("Open", "Öppna", "Öffnen"), folders);
    int result = MUSIC_CANCEL;
    if (pick >= SONGS && pick < folders) {
      int sid = tune_kind(names[pick]) == SID_TUNE;
      int ok = play_tune(folder, names[pick]);
      result = sid && !music_native_sid() ? (ok ? MUSIC_VSID : MUSIC_BAD_SID)
                                          : (ok ? MUSIC_PLAYING : MUSIC_BAD_FILE);
    } else if (pick >= 0) {
      char next[sizeof folder];
      strcpy(next, folder);
      int valid;
      if (pick == UP)
        valid = cfg_change_dir(next, "..");
      else if (pick >= folders)
        valid = fs_subfolder(next, names[pick]);
      else {
        const char *target = pick == HOME_DIR ? cfg_homedir : cfg_dldir;
        valid = target && strlen(target) < sizeof next;
        if (valid) strcpy(next, target);
      }
      result = MUSIC_BAD_DIR;
      if (valid) {
        Dir *another = music_listing(next);
        if (another) {
          free(names);
          dir_free(list);
          list = another;
          strcpy(folder, next);
          continue;
        }
      }
    }
    free(names);
    dir_free(list);
    return result;
  }
  return MUSIC_BAD_DIR;
}

void signal_radio(void) {
  enum {
    COPY_URL = 4,
    MUTE,
    OPEN_MUSIC,
    PREVIOUS = 32,
    PAUSE_FILE,
    NEXT_FILE,
    RANDOM_FILE,
    CHANNEL = 40,
    LOCAL = RADIO_STATIONS
  };
  static const char *names[RADIO_STATIONS] = {"Chiptune", "C64 SID", "Amiga MOD", "DOS"};
  int selected = *local_track ? LOCAL : radio_info().station, failed = 0, copied = 0;
  const char *message = NULL;
  while (start("BBS Radio")) {
    RadioInfo r = radio_info();
    int live = r.state == RADIO_LIVE, on = live || r.state == RADIO_BUFFERING;
    int local = !!*local_track, files = selected == LOCAL;
    int switching = (on && selected != r.station) || (local && !files);
    const RadioStation *station = files ? NULL : &stations[selected];
    for (int i = 0; i <= LOCAL; i++) {
      int x = 174 + i * 124, hot = area(CHANNEL + i, x, 117, 116, 40), active = i == selected;
      panel(x, 117, 116, 40, 6,
            active ? ACCENT
            : hot  ? MINT
                   : EDGE,
            active ? SELECTED
            : hot  ? SUBTLE
                   : BASE);
      char n[] = {'1' + i, 0};
      L(x + 8, 137, n, 14, CODE, active ? ACCENT : SOFT);
      label(x + 26, 137, i == LOCAL ? T("Local", "Lokalt", "Lokal") : names[i], 14, BOLD,
            active ? ACCENT : INK, 87);
      if ((on && i == r.station) || (local && i == LOCAL)) rect(x + 16, 153, 84, 3, 0, MINT);
    }
    if (files) {
      if (local) {
        label(174, 185, *music_sid_title() ? music_sid_title() : local_track, 18, CODE, INK, 610);
        const char *names[] = {T("Prev", "Förra", "Zurück"),
                               local_paused ? T("Resume", "Fortsätt", "Weiter")
                                            : T("Pause", "Paus", "Pause"),
                               T("Next", "Nästa", "Nächste"), T("Random", "Slump", "Zufall")};
        for (int i = 0; i < 4; ++i) {
          int x = 174 + i * 155, hot = area(PREVIOUS + i, x, 210, 145, 44);
          panel(x, 210, 145, 44, 5, hot ? MINT : EDGE, local_paused && i == 1 ? SELECTED : SUBTLE);
          label(x + (145 - measure(names[i], 15, CODE)) / 2, 232, names[i], 15, CODE,
                hot || i == 1 ? ACCENT : INK, 140);
        }
        label(174, 277,
              T("PgUp / PgDn   Track     P   Pause     R   Random",
                "PgUp / PgDn   Låt     P   Paus     R   Slump",
                "PgUp / PgDn   Titel     P   Pause     R   Zufall"),
              14, MONO, DIM, 606);
      } else {
        L(174, 184, T("Music files", "Musikfiler", "Musikdateien"), 21, BOLD, INK);
        L(174, 220, "MOD   XM   S3M   IT   SID", 16, CODE, MINT);
        if (music_native_sid()) {
          L(174, 257,
            T("Built-in C64 playback   /   libsidplayfp", "Inbyggd C64-spelare   /   libsidplayfp",
              "Integrierter C64-Player   /   libsidplayfp"),
            15, UI, DIM);
          L(174, 279,
            T("Choose a local file with O.", "Välj en lokal fil med O.",
              "Mit O eine lokale Datei wählen."),
            14, MONO, PEACH);
        } else {
          L(174, 257,
            T("Tracker modules play here. SID files open in VSID.",
              "Moduler spelas här. SID-filer öppnas i VSID.",
              "Module spielen hier. SID-Dateien öffnen sich in VSID."),
            15, UI, DIM);
          L(174, 278,
            T("For SID, install VSID alongside VICE.", "För SID, installera VSID bredvid VICE.",
              "Für SID bitte VSID neben VICE installieren."),
            15, UI, DIM);
        }
      }
    } else {
      L(174, 184, station->name, 21, BOLD, INK);
      right(786, 184, "MP3  /  HTTPS", 14, MONO, DIM);
      label(174, 220, station->url, 14, MONO, MINT, 482);
      int hot = area(COPY_URL, 662, 202, 124, 36);
      panel(662, 202, 124, 36, 6, hot ? ACCENT : EDGE, SUBTLE);
      const char *copy = copied > 0   ? T("Copied", "Kopierad", "Kopiert")
                         : copied < 0 ? T("Copy failed", "Misslyckades", "Fehler")
                                      : T("Copy URL", "Kopiera URL", "URL kopieren");
      L(724 - measure(copy, 14, BOLD) / 2, 220, copy, 14, BOLD,
        copied > 0   ? ACCENT
        : copied < 0 ? RED
                     : INK);
      L(174, 257,
        T("Playback shares your IP address and player ID with the station.",
          "Vid uppspelning ser stationen din IP-adress och spelarens namn.",
          "Der Sender sieht beim Abspielen Ihre IP-Adresse und den Playernamen."),
        15, UI, DIM);
      L(174, 278,
        T("CGTerm sends no BBS data or logins.", "CGTerm skickar inga BBS-data eller inloggningar.",
          "CGTerm sendet keine BBS- oder Anmeldedaten."),
        15, UI, DIM);
    }
    panel(174, 302, 612, 120, 4, SELECT_EDGE, BASE);
    copper(174, 302, 612, VIOLET);
    int error = failed || (!files && r.state == RADIO_ERROR);
    const char *state = error ? T("Unavailable", "Ej tillgänglig", "Nicht verfügbar")
                        : local && local_paused ? T("Paused", "Pausad", "Pausiert")
                        : local                 ? T("Playing", "Spelar", "Wiedergabe")
                        : live                  ? "LIVE"
                        : on                    ? T("Buffering", "Buffrar", "Puffern")
                                                : T("Stopped", "Stoppad", "Gestoppt");
    L(190, 324, state, 14, CODE, error ? RED : live || local ? ACCENT : SOFT);
    const RadioStation *display = on || error ? &stations[r.station] : station;
    right(768, 324, local || !display ? T("LOCAL", "LOKALT", "LOKAL") : display->host, 14, MONO, MINT);
    label(190, 352,
          local              ? local_track
          : live && *r.title ? r.title
          : display          ? display->name
                             : T("Choose a music file", "Välj en musikfil", "Musikdatei auswählen"),
          17, BOLD, INK, 580);
    draw_spectrum(190, 364, 580, 45);
    int hot = area(MUTE, 174, 438, 125, 48);
    icon(174, 451, r.volume ? SPEAKER : MUTED, hot ? INK : ACCENT);
    L(202, 461, T("Volume", "Volym", "Lautstärke"), 16, BOLD, INK);
    char vol[12];
    snprintf(vol, sizeof vol, "%d%%", r.volume);
    right(786, 461, vol, 17, MONO, INK);
    for (int i = 0; i <= 20; i++) {
      int over = area(FIRST + i, 300 + i * 19, 438, 19, 48);
      rect(300 + i * 19, 451, 16, 20, 2, over ? INK : i * 5 <= r.volume && r.volume ? MINT : EDGE);
    }
    const char *hint =
        failed == 2 ? T("Audio output unavailable. Check your sound device and retry.",
                        "Ingen ljudutgång. Kontrollera ljudenheten och försök igen.",
                        "Kein Audioausgang. Audiogerät prüfen und erneut versuchen.")
        : error     ? T("Stream unavailable. Retry or select another station.",
                        "Strömmen är inte tillgänglig. Försök igen eller byt station.",
                        "Stream nicht verfügbar. Erneut versuchen oder Sender wechseln.")
        : (on || local) && !r.volume
            ? T("Muted. Press M for sound.", "Tyst. Tryck M för ljud.", "Stumm. M für Ton.")
        : cfg_sound || on || files || local
            ? T("1-4  Station      Left / Right  Volume      M  Mute      Esc  Back",
                "1-4  Station      Vänster / höger  Volym      M  Tyst      Esc  Tillbaka",
                "1-4  Sender      Links / rechts  Lautstärke      M  Stumm      Esc  Zurück")
            : T("Play starts the radio only. Terminal sounds stay off.",
                "Spela startar bara radion. Terminalljud är avstängda.",
                "Wiedergabe startet nur das Radio. Terminaltöne bleiben aus.");
    const char *open_label = T("[O] Open music file", "[O] Öppna musikfil", "[O] Musikdatei öffnen");
    buttons(message ? message : hint,
            files       ? (local ? T("Stop file", "Stoppa fil", "Datei stoppen") : open_label)
            : switching ? T("Switch station", "Byt station", "Sender wechseln")
            : on        ? T("Stop radio", "Stoppa radio", "Radio stoppen")
                        : T("Play radio", "Spela radio", "Radio starten"),
            0);
    if (!files || local) button(OPEN_MUSIC, 311, 251, open_label, SUBTLE);
    SDL_keysym key;
    int id = form_event(&key, on || local);
    if (id == GO_BACK) return;
    int activate = id == SAVE || key.sym == SDLK_SPACE;
    if (id || key.sym != SDLK_UNKNOWN) message = NULL;
    if (local && files && (id == PAUSE_FILE || key.sym == SDLK_p)) {
      local_paused = !local_paused;
      music_pause_local(local_paused);
    } else if (local && files &&
               (id == PREVIOUS || id == NEXT_FILE || id == RANDOM_FILE || key.sym == SDLK_PAGEUP ||
                key.sym == SDLK_PAGEDOWN || key.sym == SDLK_r)) {
      int direction = id == PREVIOUS || key.sym == SDLK_PAGEUP      ? -1
                      : id == NEXT_FILE || key.sym == SDLK_PAGEDOWN ? 1
                                                                    : 0;
      if (!change_track(direction))
        message = T("No other playable track at that position.",
                    "Ingen spelbar låt på den platsen.", "Kein spielbarer Titel an dieser Stelle.");
    } else if (id == OPEN_MUSIC || key.sym == SDLK_o || (activate && files && !local)) {
      int result = choose_music();
      if (result == MUSIC_CANCEL) continue;
      failed = copied = 0;
      if (result == MUSIC_PLAYING || result == MUSIC_VSID) selected = LOCAL;
      if (result == MUSIC_VSID)
        message = T("Opened in VSID.", "Öppnad i VSID.", "In VSID geöffnet.");
      else if (result == MUSIC_BAD_SID)
        message = T("Could not start SID. Check VSID and VICE.",
                    "Kunde inte spela SID. Kontrollera VSID och VICE.",
                    "SID-Start fehlgeschlagen. VSID und VICE prüfen.");
      else if (result == MUSIC_BAD_DIR)
        message = T("Cannot open folder.", "Kan inte öppna mappen.", "Ordner nicht verfügbar.");
      else if (result == MUSIC_BAD_FILE)
        message = T("Cannot play this module. Maximum size is 16 MB.",
                    "Kan inte spela modulen. Högsta storlek är 16 MB.",
                    "Modul nicht abspielbar. Maximal 16 MB.");
    } else if (activate) {
      if (files)
        signal_track_stop();
      else if (on && !switching)
        radio_stop();
      else if (!music_init_terminal(cfg_sound ? cfg_musicvolume : 0) ||
               SDL_GetAudioStatus() != SDL_AUDIO_PLAYING)
        failed = 2;
      else {
        signal_track_stop();
        failed = !radio_start(selected);
      }
    } else if (station &&
               (id == COPY_URL || (key.sym == SDLK_c && key.mod & (KMOD_CTRL | KMOD_META)))) {
      copied = clipboard_copy_text(station->url) ? 1 : -1;
    } else if (id == MUTE || key.sym == SDLK_m)
      radio_toggle_mute();
    else if (id >= CHANNEL || (key.sym >= SDLK_1 && key.sym <= SDLK_5)) {
      selected = id >= CHANNEL ? id - CHANNEL : (int)key.sym - SDLK_1;
      failed = copied = 0;
    } else if (id >= FIRST)
      radio_volume((id - FIRST) * 5);
    else if (key.sym == SDLK_LEFT || key.sym == SDLK_DOWN)
      radio_volume(r.volume - 5);
    else if (key.sym == SDLK_RIGHT || key.sym == SDLK_UP)
      radio_volume(r.volume + 5);
    if (local && r.volume != radio_info().volume) signal_track_volume();
  }
}

void signal_macros(int send) {
  int slot = 0;
  char value[256] = {0};
  strcpy(value, cfg_macros[0]);
  size_t pos = strlen(value);
  const char *error = NULL;
  while (start(send ? T("Send text macro", "Skicka textmakro", "Textmakro senden")
                    : T("Text macros", "Textmakron", "Textmakros"))) {
    for (int i = 0; i < 10; ++i) {
      int x = 174 + i % 5 * 124, y = 135 + i / 5 * 57;
      int hot = area(FIRST + i, x, y, 112, 44);
      panel(x, y, 112, 44, 7, i == slot ? ACCENT : EDGE, hot ? SUBTLE : BASE);
      char n[] = {(char)('0' + i), 0};
      L(x + 47, y + 22, n, 17, MONO, i == slot ? ACCENT : INK);
      if (cfg_macros[i][0]) rect(x + 87, y + 19, 7, 7, 4, MINT);
    }
    field(PET, 174, 308, 612, T("Macro text", "Makrotext", "Makrotext"), value, !send, pos);
    label(
        174, 414,
        send
            ? T("Enter sends the selected text.", "Enter skickar vald text.", "Enter sendet den Text.")
            : T("Stored as plain text. Use F9 for passwords.",
                "Sparas i klartext. Använd F9 för lösenord.", "Klartext. F9 für Passwörter verwenden."),
        15, UI, DIM, 610);
    buttons(error ? error : T("Tab changes slot.", "Tab byter plats.", "Tab wechselt den Platz."),
            send ? T("Send", "Skicka", "Senden") : T("Save", "Spara", "Speichern"), 0);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK) break;
    if (id == SAVE) {
      if (send) {
        if (net_connected() && *value) {
          macro_send_slot(slot);
          break;
        }
        error = T("Connect and select a saved macro.", "Anslut och välj ett sparat makro.",
                  "Verbinden und ein Makro wählen.");
      } else {
        char key[] = "macro0";
        key[5] = (char)('0' + slot);
        if (!strpbrk(value, "\r\n") && cfg_save_setting(key, value)) {
          strcpy(cfg_macros[slot], value);
          break;
        }
        error = invalid();
      }
    } else if ((id >= FIRST && id < FIRST + 10) || k.sym == SDLK_TAB) {
      int next = id >= FIRST ? id - FIRST : (slot + (k.mod & KMOD_SHIFT ? 9 : 1)) % 10;
      if (!send && strcmp(value, cfg_macros[slot])) {
        error = T("Save this macro first.", "Spara makrot först.", "Zuerst speichern.");
        continue;
      }
      slot = next;
      strcpy(value, cfg_macros[slot]);
      pos = strlen(value);
      error = NULL;
    } else if (!send && k.sym)
      error = type_text(k, value, sizeof value, &pos) ? NULL : invalid();
  }
  secret_clear(value, sizeof value);
}

/* These views share the same focus handlers as keyboard input. They render
 * directly at the window's resolution, including inside the disk browser. */
static const SDLKey protocol_keys[] = {SDLK_x, SDLK_c, SDLK_1, SDLK_p, SDLK_w, SDLK_m, SDLK_z};
static void menu_button(int x, int y, int w, const char *name, int primary) {
  panel(x, y, w, 42, 7, primary ? ACCENT : EDGE, primary ? ACCENT : SUBTLE);
  label(x + (w - measure(name, 16, BOLD)) / 2, y + 21, name, 16, BOLD, primary ? BLACK : INK, w - 8);
}
static const char *back_text(void) { return T("Esc   Back", "Esc   Tillbaka", "Esc   Zurück"); }
/* Shared geometry keeps the labels and click targets aligned at every zoom. */
static SDLKey browser_actions(int image, int pointer) {
  const SDLKey keys[] = {SDLK_i, SDLK_x, SDLK_r, SDLK_l, SDLK_v, SDLK_d};
  const SDLKey folder_keys[] = {SDLK_r, SDLK_d, SDLK_x, SDLK_F2};
  const char *disk_labels[] = {T("I   Info", "I   Info", "I   Info"),
                               T("X   Extract", "X   Extrahera", "X   Extrahieren"),
                               T("R   Rename", "R   Byt namn", "R   Umbenennen"),
                               T("L   Lock", "L   Lås", "L   Sperren"),
                               T("V   Validate", "V   Validera", "V   Prüfen"),
                               T("D   Delete", "D   Radera", "D   Löschen")};
  const char *folder_labels[] = {disk_labels[2], disk_labels[5],
                                 T("X   Insert into disk", "X   Lägg på disk", "X   Einfügen"),
                                 T("F2   Set default path", "F2   Spara sökväg", "F2   Standardpfad")};
  int w = image ? 128 : 190;
  for (int i = 0; i < (image ? 6 : 4); ++i) {
    int x = 30 + i * w;
    if (pointer >= 0) {
      if (pointer >= x && pointer < x + w - 6) return image ? keys[i] : folder_keys[i];
    } else {
      const char *text = image ? disk_labels[i] : folder_labels[i];
      int size = measure(text, 14, UI) > w - 16 ? 13 : 14;
      panel(x, 544, w - 6, 36, 6, EDGE, PANEL);
      label(x + (w - 6 - measure(text, size, UI)) / 2, 562, text, size, UI, text[0] == 'D' ? RED : DIM,
            w - 12);
    }
  }
  return SDLK_UNKNOWN;
}

static const char *link_error(UltimateResult result) {
  switch (result) {
  case U_AUTH:
    return T("Check the network password.", "Kontrollera nätverkslösenordet.",
             "Netzwerkpasswort prüfen.");
  case U_FILE:
    return T("Cannot read this file or it exceeds the size limit.",
             "Filen kan inte läsas eller är för stor.", "Datei nicht lesbar oder zu groß.");
  case U_DEVICE:
    return T("The Ultimate rejected the request. Check the drive and file.",
             "Enheten avvisade begäran. Kontrollera enhet och fil.",
             "Anfrage abgelehnt. Laufwerk und Datei prüfen.");
  case U_FAILED:
    return T("No reply. Check the address and the device before retrying.",
             "Inget svar. Kontrollera adress och enhet före nytt försök.",
             "Keine Antwort. Vor neuem Versuch Gerät und Adresse prüfen.");
  default:
    return T("No valid Ultimate API response.", "Inget giltigt svar från Ultimate.",
             "Keine gültige Ultimate-API-Antwort.");
  }
}

static int choose_ultimate(char *address) {
  enum { REFRESH = 4, VISIBLE = 5 };
  UltimateList list = {0};
  UltimateSearch *search = ultimate_find();
  int selected = 0, first = 0, state = 1, chosen = 0;
  while (start(T("Find C64s", "Hitta C64:or", "C64 suchen"))) {
    if (state > 0) state = ultimate_collect(search, &list);
    L(174, 132, T("Ultimate devices", "Ultimate-enheter", "Ultimate-Geräte"), 20, BOLD, INK);
    char count[24];
    snprintf(count, sizeof count, "%d / %d", list.count ? selected + 1 : 0, list.count);
    right(784, 132, state > 0 ? T("Searching...", "Söker...", "Suche...") : count, 15, CODE, MINT);
    if (!list.count) {
      L(174, 219,
        state > 0   ? T("Listening on this local network", "Söker i det lokala nätverket",
                        "Suche im lokalen Netzwerk")
        : state < 0 ? T("Discovery unavailable", "Sökning inte tillgänglig", "Suche nicht verfügbar")
                    : T("No Ultimate devices replied", "Inga Ultimate-enheter svarade",
                        "Keine Antwort von einem Ultimate"),
        20, BOLD, state > 0 ? MINT : PEACH);
      L(174, 273,
        T("Connect the Ultimate to the same LAN. Check local network access.",
          "Anslut till samma nätverk och kontrollera nätverksbehörighet.",
          "Gleiches LAN verwenden und lokalen Netzwerkzugriff prüfen."),
        16, UI, INK);
      L(174, 308,
        T("Enable Ultimate Ident Service in Network Settings on the device.",
          "Aktivera Ultimate Ident Service under Network Settings på enheten.",
          "Am Gerät Ultimate Ident Service unter Network Settings einschalten."),
        16, UI, INK);
      L(174, 401,
        T("Esc returns to manual address entry.", "Esc återgår till manuell inmatning.",
          "Esc zur manuellen Adresseingabe."),
        16, UI, DIM);
    }
    if (selected < first) first = selected;
    if (selected >= first + VISIBLE) first = selected - VISIBLE + 1;
    for (int i = first; i < list.count && i < first + VISIBLE; i++) {
      int y = 164 + 66 * (i - first);
      UltimateDevice *d = &list.devices[i];
      int hot = area(FIRST + i, 172, y, 616, 60);
      panel(172, y, 616, 60, 6,
            i == selected ? ACCENT
            : hot         ? MINT
                          : EDGE,
            i == selected ? SELECTED : BASE);
      label(188, y + 19, *d->hostname ? d->hostname : "Ultimate", 16, BOLD,
            i == selected ? ACCENT : INK, 382);
      right(769, y + 19, d->address, 16, CODE, MINT);
      label(188, y + 43, d->product, 14, MONO, DIM, 578);
    }
    buttons(T("Verify the device and IP. Selecting a row fills in the address only.",
              "Kontrollera enhet och IP. Valet fyller bara i adressen.",
              "Gerät und IP prüfen. Die Auswahl übernimmt nur die Adresse."),
            list.count ? T("Use address", "Använd adress", "Adresse verwenden") : NULL, 0);
    if (state <= 0)
      button(REFRESH, 310, 204, T("F5   Find again", "F5   Sök igen", "F5   Erneut suchen"), SUBTLE);
    SDL_keysym k;
    int id = form_event(&k, state > 0);
    if (id == GO_BACK) break;
    if (state <= 0 && (id == REFRESH || k.sym == SDLK_F5)) {
      ultimate_close_search(search);
      search = ultimate_find();
      selected = first = list.count = 0;
      state = 1;
    } else if (list.count) {
      if (id >= FIRST && id < FIRST + list.count) selected = id - FIRST;
      if (id == SAVE || (id >= FIRST && id < FIRST + list.count)) {
        strcpy(address, list.devices[selected].address);
        chosen = 1;
        break;
      }
      if (k.sym == SDLK_DOWN && selected + 1 < list.count) selected++;
      if (k.sym == SDLK_UP && selected > 0) selected--;
    }
  }
  ultimate_close_search(search);
  return chosen;
}

/* A selected disk entry is kept in memory through confirmation. Its
 * display name never becomes a path or a network header. */
static void device_dialog(const char *dir, const char *name, const char *upload,
                          const unsigned char *data, size_t bytes) {
  enum { SETUP, CHECKING, READY, SENDING, FINISHED };
  enum { SEND_FILE = 5, OPTION_A, OPTION_B, FIND };
  UltimateMedia media = ultimate_media(upload);
  if (name && !media) return;
  int phase = SETUP, focus = 0, alt = 0;
  char addr[sizeof cfg_ultimate], pass[129] = {0}, masked[129], version[32] = {0};
  snprintf(addr, sizeof addr, "%s", cfg_ultimate);
  size_t cursor[] = {strlen(addr), 0};
  const char *error = NULL;
  Ultimate *request = NULL;
  while (start("C64 Ultimate")) {
    if (request) {
      UltimateResult r = ultimate_poll(request);
      if (r != U_BUSY) {
        if (r != U_OK) {
          error = link_error(r);
          phase = SETUP;
        } else if (phase == SENDING)
          phase = FINISHED;
        else {
          snprintf(version, sizeof version, "%s", ultimate_version(request));
          if (strcmp(addr, cfg_ultimate)) {
            if (!cfg_save_setting("ultimate", addr))
              error = T("Address saved for this session only.", "Adressen sparades bara för sessionen.",
                        "Adresse nur für diese Sitzung gespeichert.");
            strcpy(cfg_ultimate, addr);
          }
          phase = name ? READY : FINISHED;
        }
        ultimate_free(request);
        request = NULL;
      }
    }
    int busy = request != NULL;
    L(174, 140, "1541 Ultimate   /   Ultimate 64", 21, BOLD, INK);
    right(784, 140,
          busy             ? T("Working...", "Arbetar...", "Bitte warten...")
          : phase >= READY ? T("Connected", "Ansluten", "Verbunden")
                           : "HTTP  /  LAN",
          14, CODE, phase >= READY ? ACCENT : DIM);
    if (phase <= CHECKING) {
      field(FIRST, 174, 204, 290, T("Local IPv4 address", "Lokal IPv4-adress", "Lokale IPv4-Adresse"),
            addr, !busy && !focus, cursor[0]);
      memset(masked, '*', strlen(pass));
      masked[strlen(pass)] = 0;
      field(FIRST + 1, 482, 204, 304,
            T("Network password (optional)", "Nätverkslösenord (valfritt)",
              "Netzwerkpasswort (optional)"),
            masked, !busy && focus, cursor[1]);
      L(174, 280,
        T("Use a trusted LAN. HTTP sends files and passwords in clear text.",
          "Använd ett säkert nätverk. HTTP skickar filer och lösenord i klartext.",
          "Nur im vertrauten LAN. HTTP sendet Dateien und Passwort im Klartext."),
        15, UI, INK);
      L(174, 309,
        T("Only the address is saved after a successful check.",
          "Endast adressen sparas efter godkänt test.",
          "Nur die Adresse wird nach erfolgreichem Test gespeichert."),
        15, UI, DIM);
      rect(174, 345, 612, 1, 0, EDGE);
      L(174, 382,
        data   ? T("File inside disk image", "Fil på diskavbild", "Datei im Diskettenimage")
        : name ? T("Selected file", "Vald fil", "Ausgewählte Datei")
               : T("Files   /   Browse files   /   F9", "Filer   /   Bläddra bland filer   /   F9",
                   "Dateien   /   Dateien durchsuchen   /   F9"),
        16, BOLD, INK);
      label(174, 419, name ? name : "D64   D71   D81   G64   G71   PRG   SID   MOD", 16, CODE, MINT,
            600);
      L(174, 464,
        T("Check reads the API version. No file is sent.",
          "Testet läser API-versionen. Ingen fil skickas.",
          "Test liest die API-Version. Kein Dateiversand."),
        15, UI, DIM);
    } else {
      char line[96];
      snprintf(line, sizeof line, "%s    /    REST API %s", addr, version);
      L(174, 193, line, 17, CODE, MINT);
      rect(174, 221, 612, 1, 0, EDGE);
      if (phase == FINISHED) {
        L(174, 284,
          name ? T("File accepted by the Ultimate", "Filen togs emot av Ultimate",
                   "Datei von Ultimate angenommen")
               : T("C64 link ready", "C64-anslutningen är klar", "C64-Verbindung bereit"),
          22, BOLD, ACCENT);
        label(174, 338,
              name ? name
                   : T("Select a file or disk entry in Files and press F9.",
                       "Välj en fil i en mapp eller på disk och tryck F9.",
                       "Datei im Ordner oder Image wählen und F9 drücken."),
              17, UI, INK, 600);
        if (media == U_DISK)
          L(174, 402, alt ? "Drive B  /  Read only" : "Drive A  /  Read only", 16, CODE, MINT);
      } else {
        label(174, 255, name, 18, BOLD, ACCENT, 600);
        label(174, 289, dir, 14, MONO, DIM, 600);
        if (data && media == U_DISK)
          right(785, 255, T("One-file disk", "Disk med en fil", "Diskette mit einer Datei"), 14, CODE,
                MINT);
        const char *warning;
        if (media == U_DISK || media == U_PROGRAM) {
          for (int i = 0; i < 2; i++) {
            int x = 174 + i * 312;
            int hot = area(OPTION_A + i, x, 324, 300, 46);
            const char *text = media == U_DISK ? (i ? "Drive B" : "Drive A")
                               : i ? T("Load and run", "Läs in och kör", "Laden und starten")
                                   : T("Load only", "Läs bara in", "Nur laden");
            panel(x, 324, 300, 46, 6,
                  i == alt ? ACCENT
                  : hot    ? MINT
                           : EDGE,
                  i == alt ? SELECTED : BASE);
            L(x + 18, 347, text, 16, BOLD, i == alt ? ACCENT : INK);
          }
          warning = media == U_DISK
                        ? T("Replaces the mounted disk. The new image is read-only.",
                            "Ersätter disken i enheten. Den nya disken är skrivskyddad.",
                            "Ersetzt die eingelegte Diskette. Das neue Image ist schreibgeschützt.")
                        : T("Resets the C64. Unsaved work will be lost.",
                            "Startar om C64. Osparat arbete går förlorat.",
                            "C64 wird zurückgesetzt. Ungespeicherte Daten gehen verloren.");
        } else {
          L(174, 347, media == U_SID ? "SID  /  Play" : "MOD  /  Play", 18, CODE, MINT);
          warning = T("Starts playback on the Ultimate. Save your work first.",
                      "Startar uppspelning på Ultimate. Spara först.",
                      "Startet die Wiedergabe auf dem Ultimate. Vorher speichern.");
        }
        L(174, 408, warning, 15, UI, INK);
        L(174, 450,
          T("Only send files you trust.", "Skicka bara filer du litar på.",
            "Nur vertrauenswürdige Dateien senden."),
          15, UI, DIM);
      }
    }
    if (error)
      label(150, 540, error, 15, UI, RED, 660);
    else if (phase == READY)
      L(150, 540,
        T("F9 confirms the transfer. Esc cancels.", "F9 bekräftar överföringen. Esc avbryter.",
          "F9 bestätigt die Übertragung. Esc bricht ab."),
        15, UI, DIM);
    else if (phase == SENDING)
      L(150, 540,
        T("Stopping cannot undo a request already delivered.", "Stopp ångrar inte en mottagen begäran.",
          "Abbrechen macht eine empfangene Anfrage nicht rückgängig."),
        15, UI, DIM);
    else if (phase == SETUP)
      L(150, 540,
        T("Example  192.168.1.64     Tab  Switch field", "Exempel  192.168.1.64     Tab  Byt fält",
          "Beispiel  192.168.1.64     Tab  Feld wechseln"),
        15, MONO, DIM);
    button(GO_BACK, 150, 144,
           busy ? T("Cancel", "Avbryt", "Abbrechen") : T("Back", "Tillbaka", "Zurück"), SUBTLE);
    if (phase == SETUP)
      button(FIND, 310, 237, T("F5   Find C64s", "F5   Hitta C64:or", "F5   C64 suchen"), SUBTLE);
    if (phase == SETUP)
      button(SAVE, 580, 230, T("Check connection", "Testa anslutning", "Verbindung testen"), ACCENT);
    if (phase == READY)
      button(SEND_FILE, 580, 230, T("F9  Send to C64", "F9  Skicka till C64", "F9  An C64 senden"),
             ACCENT);
    if (phase == FINISHED) button(SAVE, 580, 230, T("Done", "Klar", "Fertig"), ACCENT);
    SDL_keysym k;
    int id = form_event(&k, busy);
    if (id == GO_BACK || (id == SAVE && phase == FINISHED)) break;
    if (busy) continue;
    if (phase == READY) {
      if (id == SEND_FILE || k.sym == SDLK_F9) {
        error = NULL;
        request = data ? ultimate_upload(addr, pass, upload, data, bytes, alt)
                       : ultimate_start(addr, pass, dir, name, alt);
        if (request)
          phase = SENDING;
        else
          error = link_error(U_INVALID);
      } else if (media == U_DISK || media == U_PROGRAM) {
        if (id == OPTION_A || k.sym == SDLK_LEFT)
          alt = 0;
        else if (id == OPTION_B || k.sym == SDLK_RIGHT)
          alt = 1;
        else if (k.sym == SDLK_TAB || k.sym == SDLK_SPACE)
          alt ^= 1;
      }
    } else if (phase == SETUP) {
      if (id == FIND || k.sym == SDLK_F5) {
        if (choose_ultimate(addr)) {
          secret_clear(pass, sizeof pass);
          cursor[0] = strlen(addr);
          cursor[1] = 0;
          alt = focus = 0;
          error = NULL;
        }
      } else if (id == SAVE) {
        if (!ultimate_address(addr)) {
          error = T("Enter a private IPv4 address, optionally with a port.",
                    "Ange en privat IPv4-adress och eventuell port.",
                    "Private IPv4-Adresse mit optionalem Port eingeben.");
          continue;
        }
        request = ultimate_start(addr, pass, NULL, NULL, 0);
        if (request) {
          phase = CHECKING;
          error = NULL;
        } else
          error = invalid();
      } else if (id == FIRST || id == FIRST + 1)
        focus = id - FIRST;
      else if (k.sym == SDLK_TAB || k.sym == SDLK_UP || k.sym == SDLK_DOWN)
        focus ^= 1;
      else if (k.sym) {
        char old[sizeof addr];
        strcpy(old, addr);
        error = type_text(k, focus ? pass : addr, focus ? sizeof pass : sizeof addr, &cursor[focus])
                    ? NULL
                    : invalid();
        if (strcmp(old, addr)) {
          secret_clear(pass, sizeof pass);
          cursor[1] = 0;
        }
      }
    }
  }
  ultimate_free(request);
  secret_clear(pass, sizeof pass);
}

void signal_ultimate(const char *dir, const char *name) { device_dialog(dir, name, name, NULL, 0); }

void signal_releases(void) {
  const char *message = NULL;
  while (start(T("Updates", "Uppdateringar", "Updates"))) {
    ReleaseState state = releases_state();
    const Releases found = *releases_latest();
    const char *status = message;
    if (!status) {
      if (state == RELEASE_CHECKING)
        status = T("Checking GitHub...", "Söker på GitHub...", "Prüfe GitHub...");
      else if (state == RELEASE_FAILED)
        status = T("Could not check releases. Try again later.",
                   "Kunde inte söka efter versioner. Försök igen senare.",
                   "Abruf fehlgeschlagen. Später erneut versuchen.");
      else if (found.newer_stable || found.newer_beta)
        status = T("New version available on GitHub.", "Ny version finns på GitHub.",
                   "Neue Version auf GitHub verfügbar.");
      else if (state == RELEASE_READY)
        status = T("No newer version in the release feed.", "Ingen nyare version i flödet.",
                   "Keine neuere Version im Feed.");
    }
    const char *labels[] = {T("Installed", "Installerad", "Installiert"),
                            T("Stable", "Stabil", "Stabil"), "Beta"};
    const char *versions[] = {CGTERM_VERSION_LABEL, found.stable, found.beta};
    for (int i = 0; i < 3; i++) {
      int y = 150 + i * 54;
      int newer = i == 1 ? found.newer_stable : i == 2 && found.newer_beta;
      if (newer) rect(168, y - 22, 622, 44, 4, SELECTED);
      label(184, y, labels[i], 17, UI, INK, 300);
      right(769, y, *versions[i] ? versions[i] : "-", 17, CODE, newer ? ACCENT : SOFT);
    }
    int over = area(FIRST + 1, 173, 294, 614, 46);
    rect(173, 294, 614, 46, 4, over ? SELECTED : SUBTLE);
    label(188, 317,
          T("A  Check GitHub at startup", "A  Sök på GitHub vid start",
            "A  Beim Start auf GitHub prüfen"),
          15, CODE, INK, 485);
    right(770, 317, cfg_check_updates ? T("On", "På", "An") : T("Off", "Av", "Aus"), 15, CODE,
          cfg_check_updates ? ACCENT : SOFT);
    label(174, 365,
          T("Only the public release list is fetched. Install updates manually.",
            "Bara den publika versionslistan hämtas. Du installerar själv.",
            "Nur die öffentliche Versionsliste wird geladen. Installation manuell."),
          14, UI, DIM, 610);
    int hot = area(FIRST, 173, 408, 614, 54);
    rect(173, 408, 614, 54, 4, hot ? SELECTED : SUBTLE);
    label(188, 435, T("C  Copy link", "C  Kopiera länk", "C  Link kopieren"), 14, CODE, ACCENT, 176);
    right(770, 435, RELEASE_PAGE, 13, MONO, INK);
    buttons(status, state == RELEASE_CHECKING ? NULL : T("Check now", "Sök nu", "Jetzt prüfen"), 0);
    SDL_keysym k;
    int id = form_event(&k, state == RELEASE_CHECKING);
    if (id == GO_BACK) break;
    if (id == SAVE && state != RELEASE_CHECKING) {
      message = NULL;
      releases_check();
    } else if (id == FIRST + 1 || k.sym == SDLK_a) {
      if (cfg_save_setting("checkupdates", cfg_check_updates ? "0" : "1")) {
        cfg_check_updates = !cfg_check_updates;
        message = NULL;
      } else {
        message = T("Could not save setting.", "Kunde inte spara inställningen.",
                    "Einstellung nicht gespeichert.");
      }
    } else if (id == FIRST || k.sym == SDLK_c) {
      message = clipboard_copy_text(RELEASE_PAGE)
                    ? T("Link copied.", "Länken kopierades.", "Link kopiert.")
                    : T("Clipboard unavailable.", "Urklipp ej tillgängligt.",
                        "Zwischenablage nicht verfügbar.");
    }
  }
}

void signal_library(int restore) {
  char path[768], summary[192];
  snprintf(path, sizeof path, "%s/CGTerm-Signal.cgtb", cfg_dldir);
  size_t cursor = strlen(path);
  const char *status = NULL;
  int done = 0, prefs = 0;
  Library *lib = NULL;
  while (start(restore ? T("Restore library", "Återställ bibliotek", "Bibliothek laden")
                       : T("Back up library", "Säkerhetskopiera", "Sicherung erstellen"))) {
    if (!lib && !done)
      field(8, 174, 158, 612, T("Backup file", "Säkerhetskopia", "Sicherungsdatei"), path, 1, cursor);
    else
      label(174, 172, path, 15, MONO, MINT, 609);
    if (lib)
      snprintf(summary, sizeof summary,
               T("%d boards  /  %d new  /  %d pictures", "%d BBS:er  /  %d nya  /  %d bilder",
                 "%d Boards  /  %d neu  /  %d Bilder"),
               library_count(lib), library_missing(lib), library_pictures(lib));
    else
      snprintf(summary, sizeof summary,
               T("%d boards  /  favorites, themes and thumbnails",
                 "%d BBS:er  /  favoriter, teman och bilder",
                 "%d Boards  /  Favoriten, Farben und Bilder"),
               cfg_numbookmarks);
    label(174, 246, summary, 16, CODE, INK, 610);
    if (lib) {
      int hot = area(FIRST, 173, 280, 610, 44);
      rect(173, 280, 610, 44, 4, hot ? SELECTED : SUBTLE);
      label(189, 302, prefs ? "[x]" : "[ ]", 16, CODE, ACCENT, 44);
      label(236, 302,
            T("Restore appearance and language", "Återställ utseende och språk",
              "Aussehen und Sprache laden"),
            16, UI, INK, 536);
    }
    label(174, 365,
          restore ? T("Existing boards and welcome pictures stay in place.",
                      "Befintliga BBS:er och bilder behålls.",
                      "Bestehende Boards und Bilder bleiben erhalten.")
                  : T("Pictures can contain private text. Keep this file safe.",
                      "Bilder kan innehålla privat text. Förvara filen säkert.",
                      "Bilder können private Texte enthalten. Datei sicher aufbewahren."),
          15, UI, DIM, 610);
    label(174, 399,
          T("Excludes passwords, notes, macros and history.",
            "Lösenord, anteckningar, makron och historik utelämnas.",
            "Ohne Passwörter, Notizen, Makros und Verlauf."),
          15, UI, DIM, 610);
    if (!done && !lib)
      label(174, 453,
            T("Ctrl+U clears the path. Use a .cgtb file.",
              "Ctrl+U rensar sökvägen. Använd en .cgtb-fil.",
              "Strg+U leert den Pfad. Datei mit .cgtb wählen."),
            14, MONO, SOFT, 610);
    buttons(status,
            done      ? T("Done", "Klar", "Fertig")
            : lib     ? T("Merge", "Slå ihop", "Übernehmen")
            : restore ? T("Review", "Granska", "Prüfen")
                      : T("Create", "Skapa", "Erstellen"),
            0);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK || (id == SAVE && done)) break;
    if (done) continue;
    if (lib && (id == FIRST || k.sym == SDLK_SPACE)) {
      prefs = !prefs;
      continue;
    }
    if (id != SAVE) {
      if (!lib && k.sym) {
        type_text(k, path, sizeof path, &cursor);
        status = NULL;
      }
      continue;
    }
    const char *ext = strrchr(path, '.');
    if (!path_is_absolute(path) || !ext || SDL_strcasecmp(ext, ".cgtb")) {
      status = T("Use a full path ending in .cgtb.", "Ange hela sökvägen till en .cgtb-fil.",
                 "Vollständigen Pfad mit .cgtb angeben.");
    } else if (!restore) {
      done = library_save(path);
      status = done ? T("Backup saved.", "Säkerhetskopian har sparats.", "Sicherung gespeichert.")
                    : T("Cannot save. Use a new filename in a writable folder.",
                        "Välj ett nytt namn i en skrivbar mapp.",
                        "Neuen Namen und beschreibbaren Ordner wählen.");
    } else if (!lib) {
      lib = library_load(path);
      status = lib ? NULL
                   : T("Unreadable or damaged backup.", "Oläslig eller skadad kopia.",
                       "Sicherung unlesbar oder beschädigt.");
    } else {
      int ok = library_merge(lib, prefs);
      done = ok != 0;
      status = ok > 0   ? T("Library restored.", "Biblioteket är återställt.", "Bibliothek geladen.")
               : ok < 0 ? T("Boards restored. A picture or setting failed.",
                            "BBS:er återställda. Fel på bild eller inställning.",
                            "Boards geladen. Bild oder Einstellung fehlt.")
                        : T("Merge failed. Check directory space and permissions.",
                            "Kunde inte slå ihop. Kontrollera utrymme och behörighet.",
                            "Speicherplatz und Rechte prüfen.");
    }
  }
  library_free(lib);
}

void signal_vice(void) {
  char value[sizeof cfg_vice];
  snprintf(value, sizeof value, "%s", vice_path());
  size_t pos = strlen(value);
  const char *error = NULL;
  while (start("VICE")) {
    L(174, 151, T("Commodore 64 emulator", "Commodore 64-emulator", "Commodore 64-Emulator"), 21, BOLD,
      INK);
    L(174, 194,
      T("Use the full path to x64sc or x64. Leave empty for automatic detection.",
        "Ange hela sökvägen till x64sc eller x64. Lämna tomt för automatisk sökning.",
        "Pfad zu x64sc oder x64 eingeben. Leer lassen für die automatische Suche."),
      15, UI, DIM);
    field(FIRST, 174, 276, 612, T("Executable", "Programfil", "Programm"), value, 1, pos);
    L(174, 385,
      T("Select a local disk, tape or program in Files and press F8.",
        "Välj en lokal disk, ett band eller program i Filer och tryck F8.",
        "Lokales Medium oder Programm unter Dateien auswählen und F8 drücken."),
      16, UI, INK);
    L(174, 431, "D64   D71   D81   G64   T64   TAP   PRG   P00", 15, CODE, MINT);
    buttons(error ? error
                  : T("Ctrl+U clears the path.", "Ctrl+U rensar sökvägen.", "Strg+U leert den Pfad."),
            T("Save", "Spara", "Speichern"), 0);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK) return;
    if (id == SAVE) {
      if ((*value && !vice_valid(value)) || strpbrk(value, "\n\r") ||
          !cfg_save_setting("vice", *value ? value : "auto")) {
        error = T("Check the path to the VICE executable.", "Kontrollera sökvägen till VICE.",
                  "Pfad zu VICE prüfen.");
        continue;
      }
      strcpy(cfg_vice, value);
      return;
    }
    if (k.sym) error = type_text(k, value, sizeof value, &pos) ? NULL : invalid();
  }
}

static DirEntry *selected_media(FileSelector *fs) {
  if (!fs || !fs->dir || !fs->numentries) return NULL;
  DirEntry *file = dir_find(fs->dir, fs->current + fs->offset);
  if (!file || file->pseudo || !file->name) return NULL;
  if (fs->dir->blocksfree >= 0 && (!file->closed || !file->track || !file->size)) return NULL;
  return file;
}
static DirEntry *vice_media(FileSelector *fs) {
  DirEntry *file = selected_media(fs);
  if (!file) return NULL;
  if (fs->dir->blocksfree < 0) return vice_format(file->name) ? file : NULL;
  UltimateMedia kind = ultimate_media(file->name);
  return file->type == T_PRG && kind != U_SID && kind != U_MOD ? file : NULL;
}
static DirEntry *c64_media(FileSelector *fs) {
  DirEntry *file = selected_media(fs);
  if (!file) return NULL;
  if (fs->dir->blocksfree < 0) return ultimate_media(file->name) ? file : NULL;
  return file->type == T_PRG || file->type == T_SEQ || file->type == T_USR ? file : NULL;
}

static int read_selected_entry(DirEntry *file, unsigned char **data) {
  *data = NULL;
  DiskImage *di = di_load_image(fsel->path);
  if (!di) return -1;
  int n = di_read_entry(di, file->rawname, file->type, (TrackSector){file->track, file->sector},
                        file->size, data);
  di_free_image(di);
  return n;
}
static int tune_type(FileSelector *fs) {
  DirEntry *file = selected_media(fs);
  if (!file || fs->dir->blocksfree >= 0 || file->type == T_DIR) return NO_TUNE;
  return tune_kind(file->name);
}

static void open_tune(void) {
  int type = tune_type(fsel);
  if (!type) return;
  if (!play_tune(fsel->path, selected_media(fsel)->name))
    menu_draw_message_timed(
        type == SID_TUNE && !music_native_sid()
            ? T("VSID not found. Check the VICE installation.", "VSID saknas. Kontrollera VICE.",
                "VSID fehlt. VICE prüfen.")
            : T("Cannot play this module.", "Kan inte spela modulen.", "Modul nicht abspielbar."),
        1900);
  fs_draw(fsel);
  gfx_set_offset(gfx_offset);
  gfx_vbl();
}

static const char *file_leaf(const char *path) {
  const char *leaf = path;
  for (; *path; ++path)
    if (*path == '/' || *path == '\\') leaf = path + 1;
  return leaf;
}

static void studio_pointer_label(StudioDrag drag, const DirEntry *entry) {
  int x = drag.x + 12, y = drag.y + 16;
  if (x + 211 > 948) x = drag.x - 223;
  if (y + 36 > 660) y = drag.y - 52;
  char file[64];
  fs_petscii_name_to_display(entry->name, file, sizeof file);
  Uint32 tint = studio_target(drag.x, drag.y) ? ACCENT : SOFT;
  panel(x, y, 211, 36, 4, tint, BASE);
  icon(x + 8, y + 7, COPY, tint);
  label(x + 39, y + 18, file, 15, CODE, INK, 165);
}

static int studio_available(FileSelector *fs) {
  return fs && fs->dir && select_mode != SEL_MULTIFILE &&
         (fs->dir->blocksfree >= 0 || (select_mode == SEL_DIR && fs->images_first));
}

static int studio_parent(DiskStudio *s, int side) {
  StudioPane *p = &s->pane[side];
  char folder[256];
  strcpy(folder, p->folder);
  if (!p->disk && !cfg_change_dir(folder, "..")) return 0;
  return studio_folder(s, side, folder);
}

static int studio_enter(DiskStudio *s, int side) {
  StudioPane *p = &s->pane[side];
  if (!p->count || p->disk) return 0;
  DirEntry *e = p->rows[p->selected];
  if (e->pseudo)
    return !strcmp(e->name, FS_HOME_ENTRY) ? studio_folder(s, side, cfg_homedir)
                                           : studio_parent(s, side);
  if (studio_format(e->name)) return studio_image(s, side, p->folder, e->name);
  char folder[256];
  strcpy(folder, p->folder);
  return fs_subfolder(folder, e->name) && studio_folder(s, side, folder);
}

/* Never lend the transfer selector to a pane. Esc restores the original
 * directory, scroll position and selected file even after browsing elsewhere. */
static int studio_begin(DiskStudio *s, FileSelector *fs) {
  char folder[256];
  strcpy(folder, fs->path);
  DirEntry *entry = selected_media(fs);
  const char *image = NULL;
  int inside_image = fs->dir->blocksfree >= 0;
  if (inside_image) {
    image = file_leaf(fs->path);
    if (image == fs->path)
      strcpy(folder, ".");
    else if (!cfg_change_dir(folder, ".."))
      return 0;
  } else if (entry && studio_format(entry->name))
    image = entry->name;

  if (!image || !studio_image(s, 0, folder, image)) {
    if (!studio_folder(s, 0, folder)) return 0;
  } else if (inside_image && entry) {
    StudioPane *p = &s->pane[0];
    for (int i = 0; i < p->count; i++)
      if (p->rows[i]->track == entry->track && p->rows[i]->sector == entry->sector) p->selected = i;
  }
  return studio_folder(s, 1, folder);
}

static void studio_selection(StudioPane *p) {
  if (p->selected >= p->count) p->selected = p->count - 1;
  if (p->selected < 0) p->selected = 0;
  if (p->selected < p->first) p->first = p->selected;
  if (p->selected >= p->first + STUDIO_ROWS) p->first = p->selected - STUDIO_ROWS + 1;
}

static const char *browser_path(const char *path, char abbreviated[280]) {
  size_t home = cfg_homedir ? strlen(cfg_homedir) : 0;
  if (home && !strncmp(path, cfg_homedir, home) &&
      (!path[home] || path[home] == '/' || path[home] == '\\')) {
    snprintf(abbreviated, 280, "~%s", path + home);
    return abbreviated;
  }
  return path;
}

static void studio_pane(DiskStudio *s, int side, int focus, int dropping) {
  StudioPane *p = &s->pane[side];
  int x = side ? 480 : 60, active = focus == side;
  Uint32 tint = side ? ACCENT : MINT;
  studio_selection(p);
  panel(x, 84, 420, 430, 5, dropping ? ACCENT : active ? tint : EDGE, dropping ? SUBTLE : PANEL);
  if (active || dropping) rect(x + 2, 84, 416, 3, 0, tint);
  if (p->disk)
    disk(x + 17, 100, side ? 1 : 2);
  else
    icon(x + 22, 107, FOLDER, PEACH);
  label(x + 59, 106,
        side ? T("COPY TO", "KOPIERA TILL", "ZIEL") : T("COPY FROM", "KOPIERA FRÅN", "QUELLE"), 13,
        CODE, tint, 181);
  char abbreviated[280];
  const char *location = p->disk ? p->name : browser_path(p->folder, abbreviated);
  while (*location && measure(location, 16, BOLD) > 331)
    location += next_char(location, 0);
  label(x + 59, 130, location, 16, BOLD, INK, 335);
  if (!s->additions) {
    const char *choose = p->disk ? T("Change", "Byt disk", "Wechseln") : T("Up", "Upp", "Hoch");
    int hot = area(STUDIO_PARENT + side, x + 290, 92, 113, 28);
    rect(x + 290, 92, 113, 28, 4, hot ? SELECTED : SUBTLE);
    icon(x + 296, 96, BACK, hot ? INK : tint);
    label(x + 321, 106, choose, 13, CODE, hot ? INK : tint, 81);
  }
  char line[128];
  if (p->disk) {
    snprintf(line, sizeof line, "%d %s", p->disk->blocksfree,
             T("blocks free", "lediga block", "Blöcke frei"));
    if (side && s->additions) {
      char delta[32];
      snprintf(delta, sizeof delta, "+%d", s->additions);
      right(x + 399, 154, delta, 14, CODE, ACCENT);
    }
  } else if (p->query[0])
    snprintf(line, sizeof line, "/ %s_", p->query);
  else
    snprintf(line, sizeof line, "%s",
             T("Type to filter disks and folders", "Skriv för att filtrera diskar och mappar",
               "Disks und Ordner durch Tippen filtern"));
  label(x + 20, 154, line, 13, MONO, SOFT, 323);
  if (!side || !s->additions) {
    snprintf(line, sizeof line, "%d/%d", p->count ? p->selected + 1 : 0, p->count);
    right(x + 399, 154, line, 13, MONO, DIM);
  }
  rect(x + 16, 168, 388, 1, 0, EDGE);
  for (int i = 0; i < STUDIO_ROWS && i + p->first < p->count; ++i) {
    DirEntry *e = p->rows[i + p->first];
    int y = 172 + i * 40, selected = p->selected == p->first + i;
    int draggable = !side && p->disk && s->pane[1].disk && studio_source(e);
    int id = draggable ? FIRST : side ? STUDIO_RIGHT : STUDIO_LEFT;
    int hot = area(id + i, x + 14, y, 392, 40);
    if (selected || hot) rect(x + 14, y, 392, 37, 3, selected && active ? SELECTED : SUBTLE);
    if (selected) rect(x + 14, y, 3, 37, 0, active ? tint : SELECT_EDGE);
    Uint32 ink = selected && active ? tint : INK;
    if (p->disk) {
      char file[64], size[48];
      fs_petscii_name_to_display(e->name, file, sizeof file);
      snprintf(size, sizeof size, "%s  %u", dir_type[e->type & 7], e->size);
      if (draggable) {
        int over = area(STUDIO_MARK + i, x + 17, y, 34, 39);
        panel(x + 24, y + 11, 16, 16, 3, over || e->tagged ? ACCENT : OUTLINE, BASE);
        if (e->tagged) rect(x + 27, y + 14, 10, 10, 2, ACCENT);
      }
      label(x + (draggable ? 52 : 27), y + 19, file, 15, CODE,
            e->tagged                    ? ACCENT
            : !side && !studio_source(e) ? SOFT
                                         : ink,
            230);
      right(x + 395, y + 19, size, 14, MONO, SOFT);
    } else {
      int image = studio_format(e->name);
      const char *name = !e->pseudo ? e->name
                         : !strcmp(e->name, FS_BACK_ENTRY)
                             ? T("Parent folder", "Överordnad mapp", "Übergeordneter Ordner")
                             : T("Home folder", "Hemmapp", "Benutzerordner");
      if (image)
        disk(x + 22, y + 3, 1);
      else
        icon(x + 27, y + 9, e->pseudo ? BACK : FOLDER, PEACH);
      label(x + 62, y + 19, name, 15, CODE, ink, 307);
      icon(x + 377, y + 9, ARROW, selected ? tint : DIM);
    }
  }
  if (!p->count)
    label(x + 30, 292,
          !p->disk ? T("No matches", "Inga träffar", "Keine Treffer")
          : side   ? T("Drop files here", "Släpp filer här", "Dateien hier ablegen")
                   : T("Empty disk", "Tom disk", "Leere Disk"),
          16, CODE, tint, 358);
  if (p->count > STUDIO_ROWS) {
    int thumb = 320 * STUDIO_ROWS / p->count;
    if (thumb < 14) thumb = 14;
    rect(x + 410, 172, 3, 320, 1, EDGE);
    rect(x + 410, 172 + (320 - thumb) * p->first / (p->count - STUDIO_ROWS), 3, thumb, 1, tint);
  }
}

static void studio_saved(FileSelector *fs, const char *folder, const char *path) {
  if (fs->dir->blocksfree >= 0 || strcmp(fs->path, folder)) return;
  Dir *updated = fs_listing(fs, fs->path);
  if (!updated) return;
  int pos = 0;
  for (DirEntry *e = updated->firstentry; e; e = e->next, ++pos) {
    if (!e->name || e->pseudo || strcmp(e->name, file_leaf(path))) continue;
    dir_free(fs->dir);
    fs->dir = updated;
    fs->selectedfile = NULL;
    fs->numentries = updated->numentries;
    fs->offset = pos >= fs->filesperpage ? pos - fs->filesperpage + 1 : 0;
    fs->current = pos - fs->offset;
    return;
  }
  dir_free(updated);
}

static void studio_edit_name(DiskStudio *s) {
  char stem[256], path[544];
  if (!studio_output(s, path)) return;
  const char *leaf = file_leaf(path), *ext = strrchr(leaf, '.');
  if (!ext) return;
  snprintf(stem, sizeof stem, "%.*s", (int)(ext - leaf), leaf);
  size_t cursor = strlen(stem);
  int invalid = 0;
  while (start(T("Save copy as", "Spara kopia som", "Kopie speichern unter"))) {
    field(9, 174, 231, 540, T("Disk name", "Disknamn", "Diskname"), stem, 1, cursor);
    L(722, 253, ext, 16, CODE, MINT);
    L(174, 307, s->pane[1].folder, 14, MONO, DIM);
    buttons(invalid ? T("Choose a valid filename.", "Välj ett giltigt namn.", "Ungültiger Name.")
                    : T("Files are never overwritten.", "Filer skrivs aldrig över.",
                        "Dateien werden nie überschrieben."),
            T("Use name", "Använd namn", "Übernehmen"), invalid);
    SDL_keysym key;
    int id = read_event(&key);
    if (id == GO_BACK) break;
    if (id == SAVE) {
      if (studio_name(s, stem)) break;
      invalid = 1;
    } else if (key.sym != SDLK_UNKNOWN)
      type_text(key, stem, sizeof stem, &cursor);
  }
}

static void disk_studio(FileSelector *browser) {
  DiskStudio s = {0};
  if (!studio_begin(&s, browser)) {
    menu_draw_message_timed(
        T("Cannot open folder.", "Kan inte läsa mappen.", "Ordner nicht verfügbar."), 1200);
    goto finish;
  }
  int focus = !!s.pane[0].disk;
  StudioDrag drag = {0};
  const char *status = NULL;
  int confirm = 0;
  char output[544] = "";
  while (start_dialog("Disk Studio", 1)) {
    StudioPane *left = &s.pane[0], *right_pane = &s.pane[1];
    int ready = left->disk && right_pane->disk;
    int dropping = drag.active && studio_target(drag.x, drag.y);
    studio_pane(&s, 0, focus, 0);
    studio_pane(&s, 1, focus, dropping);
    int marked = studio_marked(&s);
    int can_copy = ready && left->count && (marked || studio_source(left->rows[left->selected]));
    if (ready && !s.additions && !confirm) {
      int hot = area(STUDIO_SWAP, 602, 31, 218, 38);
      panel(602, 31, 218, 38, 5, hot ? MINT : EDGE, SUBTLE);
      label(615, 50, T("F7   Swap sides", "F7   Byt plats", "F7   Seiten tauschen"), 15, CODE,
            hot ? MINT : INK, 197);
    } else if (s.additions) {
      studio_output(&s, output);
      int hot = area(STUDIO_NAME, 321, 29, 515, 42);
      panel(321, 29, 515, 42, 4, hot ? MINT : EDGE, SUBTLE);
      right(477, 50, T("F2  Save as", "F2  Spara som", "F2  Speichern als"), 14, MONO, SOFT);
      label(492, 50, file_leaf(output), 15, CODE, ACCENT, 343);
    }
    char instruction[160] = "";
    if (marked) {
      snprintf(instruction, sizeof instruction,
               T("%d marked    M  Toggle    Ctrl+A  All / none    Space  Copy batch",
                 "%d valda    M  Markera    Ctrl+A  Alla / inga    Mellanslag  Kopiera",
                 "%d markiert    M  Markieren    Ctrl+A  Alle / keine    Leertaste  Kopieren"),
               marked);
    } else if (can_copy) {
      char file[64];
      fs_petscii_name_to_display(left->rows[left->selected]->name, file, sizeof file);
      snprintf(instruction, sizeof instruction,
               T("M  Mark files     Space  Copy     or drag %s to the right.",
                 "M  Markera     Mellanslag  Kopiera     eller dra %s åt höger.",
                 "M  Markieren     Leertaste  Kopieren     oder %s ziehen."),
               file);
    }
    const char *hint =
        dropping ? T("Release to copy", "Släpp för att kopiera", "Zum Kopieren loslassen")
        : drag.active
            ? T("Drag onto the right disk. Esc cancels.", "Dra till höger disk. Esc avbryter.",
                "Auf die rechte Disk ziehen. Esc bricht ab.")
        : status    ? status
        : !ready    ? T("Choose a disk on each side. Tab switches panes.",
                        "Välj en disk på varje sida. Tab byter panel.",
                        "Je eine Disk wählen. Tab wechselt die Seite.")
        : !can_copy ? T("Select a closed PRG, SEQ or USR on the left.",
                        "Välj en stängd PRG, SEQ eller USR till vänster.",
                        "Geschlossene PRG, SEQ oder USR links wählen.")
                    : instruction;
    if (confirm) {
      used = 0;
      label(86, 542,
            T("Discard changes to the new copy?", "Kasta ändringarna i den nya kopian?",
              "Änderungen an der Kopie verwerfen?"),
            16, CODE, PEACH, 785);
      button(GO_BACK, 85, 306,
             T("Esc   Keep editing", "Esc   Fortsätt redigera", "Esc   Weiter bearbeiten"), SUBTLE);
      button(REMOVE, 574, 300, T("D   Discard", "D   Kasta ändringar", "D   Verwerfen"), RED);
      SDL_keysym k;
      int answer = read_event(&k);
      if (answer == REMOVE || k.sym == SDLK_d) break;
      if (answer == GO_BACK) {
        SDL_Event quit;
        if (SDL_PeepEvents(&quit, 1, SDL_PEEKEVENT, SDL_QUITMASK) == 1) break;
        confirm = 0;
      }
      continue;
    }
    label(85, 542, hint, 15, UI, dropping ? ACCENT : DIM, 795);
    button(GO_BACK, 66, 182, T("F6   Single view", "F6   Enkel vy", "F6   Einzelansicht"), SUBTLE);
    if (!ready) {
      button(SAVE, 599, 294, T("Enter   Open", "Enter   Öppna", "Enter   Öffnen"), ACCENT);
    } else {
      if (can_copy)
        button(STUDIO_COPY, 261, 223,
               T("Space   Copy  >", "Mellanslag   Kopiera", "Leertaste   Kopieren"),
               s.additions ? SUBTLE : ACCENT);
      if (s.depth) button(STUDIO_UNDO, 497, 144, T("Undo", "Ångra", "Zurück"), SUBTLE);
      if (s.additions)
        button(SAVE, 654, 239, T("Enter   Save copy", "Enter   Spara kopia", "Enter   Kopie sichern"),
               ACCENT);
    }
    if (drag.active) studio_pointer_label(drag, left->rows[left->selected]);
    SDL_keysym k;
    int id = form_event_with_drag(&k, 0, &drag);
    if (id == STUDIO_QUIT) break;
    if (id == GO_BACK || k.sym == SDLK_F6) {
      if (id == GO_BACK && s.pane[focus].query[0] && k.sym == SDLK_ESCAPE) {
        s.pane[focus].query[0] = 0;
        studio_filter(&s, focus);
        status = NULL;
        continue;
      }
      if (!s.additions) break;
      confirm = 1;
      continue;
    }
    if (id == STUDIO_CANCEL) {
      status = NULL;
      continue;
    }
    if (id == STUDIO_WHEEL || id == STUDIO_WHEEL + 1) focus = id - STUDIO_WHEEL;
    if (k.sym == SDLK_TAB || k.sym == SDLK_LEFT || k.sym == SDLK_RIGHT) {
      focus = k.sym == SDLK_TAB ? !focus : k.sym == SDLK_RIGHT;
      status = NULL;
      continue;
    }
    if ((id == STUDIO_SWAP || k.sym == SDLK_F7) && ready) {
      if (studio_swap(&s)) {
        focus = 0;
        status = NULL;
      } else
        status = T("Save or discard the copy before swapping.",
                   "Spara eller kasta kopian innan du byter plats.",
                   "Kopie vor dem Tauschen speichern oder verwerfen.");
      continue;
    }
    if (s.additions && (id == STUDIO_NAME || k.sym == SDLK_F2)) {
      studio_edit_name(&s);
      status = NULL;
      continue;
    }
    if (ready && k.sym == SDLK_a && (k.mod & (KMOD_CTRL | KMOD_META))) {
      int all = 1;
      for (int i = 0; i < left->count; ++i)
        if (studio_source(left->rows[i]) && !left->rows[i]->tagged) all = 0;
      for (int i = 0; i < left->count; ++i)
        left->rows[i]->tagged = !all && studio_source(left->rows[i]);
      focus = 0;
      status = NULL;
      continue;
    }
    if (ready && ((id >= STUDIO_MARK && id < STUDIO_MARK + STUDIO_ROWS) || k.sym == SDLK_m)) {
      focus = 0;
      if (id >= STUDIO_MARK) left->selected = left->first + id - STUDIO_MARK;
      if (left->count && studio_source(left->rows[left->selected]))
        left->rows[left->selected]->tagged ^= 1;
      status = NULL;
      continue;
    }
    if (s.depth && (id == STUDIO_UNDO || k.sym == SDLK_BACKSPACE ||
                    (k.sym == SDLK_z && (k.mod & (KMOD_CTRL | KMOD_META))))) {
      status =
          studio_undo(&s) ? NULL : T("Cannot undo.", "Kan inte ångra.", "Rückgängig nicht möglich.");
      continue;
    }
    if (id == SAVE && s.additions) {
      if (studio_output(&s, output) && di_export_new(right_pane->disk, output)) {
        studio_saved(browser, right_pane->folder, output);
        break;
      }
      status = T("Cannot save. Try F2 for another name or check folder permissions.",
                 "Kan inte spara. Finns kopian redan eller är mappen skrivskyddad?",
                 "Kopie bereits vorhanden oder Ordner schreibgeschützt.");
      continue;
    }
    if (ready && (id == STUDIO_COPY || id == STUDIO_DROP || k.sym == SDLK_SPACE)) {
      if (!can_copy) continue;
      StudioResult result = studio_copy(&s);
      focus = 0;
      status = result == STUDIO_ADDED ? T("Ready. F2 changes the name. Enter saves the copy.",
                                          "Klart. F2 byter namn. Enter sparar kopian.",
                                          "Fertig. F2  Name ändern. Enter  Kopie speichern.")
               : result == STUDIO_DUPLICATE
                   ? T("This name already exists on the right disk.",
                       "Namnet finns redan på höger disk.",
                       "Name auf der rechten Disk bereits vorhanden.")
                   : T("Cannot copy. Check source and free space.",
                       "Kan inte kopiera. Kontrollera källan och ledigt utrymme.",
                       "Kopieren fehlgeschlagen. Quelle und Platz prüfen.");
      continue;
    }
    if (id == STUDIO_PARENT || id == STUDIO_PARENT + 1 ||
        (k.sym == SDLK_BACKSPACE && !s.pane[focus].query[0])) {
      if (id >= STUDIO_PARENT) focus = id - STUDIO_PARENT;
      status = studio_parent(&s, focus)
                   ? NULL
                   : T("Cannot open folder.", "Kan inte öppna mappen.", "Ordner nicht verfügbar.");
      continue;
    }
    int row = -1;
    if (id >= FIRST && id < FIRST + STUDIO_ROWS) {
      focus = 0;
      row = id - FIRST;
    } else if (id >= STUDIO_LEFT && id < STUDIO_LEFT + STUDIO_ROWS) {
      focus = 0;
      row = id - STUDIO_LEFT;
    } else if (id >= STUDIO_RIGHT && id < STUDIO_RIGHT + STUDIO_ROWS) {
      focus = 1;
      row = id - STUDIO_RIGHT;
    }
    StudioPane *p = &s.pane[focus];
    if (row >= 0) p->selected = p->first + row;
    if (row >= 0 || k.sym != SDLK_UNKNOWN) status = NULL;
    if (!ready && (row >= 0 || id == SAVE)) {
      if (p->disk) {
        if (id == SAVE) focus = !focus;
      } else if (studio_enter(&s, focus)) {
        if (p->disk) focus = left->disk && right_pane->disk ? 0 : !focus;
      } else
        status = T("Choose another folder or a readable D64, D71 or D81.",
                   "Välj en annan mapp eller en läsbar D64, D71 eller D81.",
                   "Ordner oder lesbare D64, D71 oder D81 wählen.");
    } else if (k.sym == SDLK_UP)
      --p->selected;
    else if (k.sym == SDLK_DOWN)
      ++p->selected;
    else if (k.sym == SDLK_PAGEUP)
      p->selected -= STUDIO_ROWS;
    else if (k.sym == SDLK_PAGEDOWN)
      p->selected += STUDIO_ROWS;
    else if (k.sym == SDLK_HOME)
      p->selected = 0;
    else if (k.sym == SDLK_END)
      p->selected = p->count - 1;
    else if (!p->disk && k.sym != SDLK_UNKNOWN) {
      size_t cursor = strlen(p->query);
      if (type_text(k, p->query, sizeof p->query, &cursor)) studio_filter(&s, focus);
    }
    studio_selection(p);
  }
finish:
  studio_close(&s);
  if (browser != fsel) return;
  fs_draw(browser);
  gfx_set_offset(gfx_offset);
  gfx_vbl();
}

static void open_c64(void) {
  DirEntry *file = c64_media(fsel);
  if (!file) return;
  if (fsel->dir->blocksfree < 0)
    signal_ultimate(fsel->path, file->name);
  else {
    unsigned char *data;
    int bytes = read_selected_entry(file, &data);
    const char *upload = ultimate_entry(file->rawname, file->type, &data, &bytes);
    if (upload) {
      char name[64], title[96];
      fs_petscii_name_to_display(file->name, name, sizeof name);
      snprintf(title, sizeof title, "%s    /    %s", *name ? name : "FILE", dir_type[file->type & 7]);
      device_dialog(fsel->path, title, upload, data, (size_t)bytes);
    } else
      menu_draw_message_timed(T("Cannot read this disk entry. Reopen the image.",
                                "Kan inte läsa filen. Öppna diskavbilden igen.",
                                "Datei nicht lesbar. Image erneut öffnen."),
                              2000);
    free(data);
  }
  fs_draw(fsel);
  gfx_set_offset(gfx_offset);
  gfx_vbl();
}
static void confirm_vice(const char *folder, DirEntry *file, int image) {
  char name[64];
  if (image) fs_petscii_name_to_display(file->name, name, sizeof name);
  if (!vice_valid(vice_path())) signal_vice();
  int failed = 0;
  while (vice_valid(vice_path()) && start("VICE")) {
    L(174, 153, T("Open in VICE?", "Öppna i VICE?", "In VICE öffnen?"), 23, BOLD, INK);
    label(174, 214, image ? name : file->name, 17, CODE, ACCENT, 610);
    label(174, 254, folder, 14, MONO, DIM, 610);
    if (image)
      L(174, 365,
        T("Run this PRG with the disk attached read-only.", "Kör programmet med skrivskyddad disk.",
          "PRG mit schreibgeschützter Diskette starten."),
        15, CODE, MINT);
    label(174, 320, vice_path(), 15, MONO, MINT, 610);
    L(174, 402,
      T("VICE will try to run this file. Only open software you trust.",
        "VICE försöker köra filen. Öppna bara program du litar på.",
        "VICE startet diese Datei. Nur vertrauenswürdige Programme öffnen."),
      16, UI, INK);
    buttons(failed && image ? T("Cannot autostart this entry. Check the disk or extract the PRG.",
                                "Kan inte starta. Kontrollera disken eller extrahera programmet.",
                                "Kein Autostart. Diskette prüfen oder PRG extrahieren.")
            : failed
                ? T("Could not start VICE.", "Kunde inte starta VICE.", "VICE konnte nicht starten.")
                : NULL,
            T("Open in VICE", "Öppna i VICE", "In VICE öffnen"), 0);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK) break;
    if (id == SAVE) {
      if (image) {
        unsigned char *data;
        int n = read_selected_entry(file, &data);
        int valid =
            n >= 3 && n <= 65538 && (n < 4 || (memcmp(data, "PSID", 4) && memcmp(data, "RSID", 4)));
        free(data);
        if (valid && vice_start_member(folder, file->rawname)) break;
      } else if (vice_start(folder, file->name))
        break;
      failed = 1;
    }
  }
}

static void open_vice(void) {
  DirEntry *file = vice_media(fsel);
  if (!file) return;
  confirm_vice(fsel->path, file, fsel->dir->blocksfree >= 0);
  fs_draw(fsel);
  gfx_set_offset(gfx_offset);
  gfx_vbl();
}

/* Keep the local text preview separate from the live terminal and SEQ sender. */
static void scene_text(const SceneCatalog *c, const DirEntry *file) {
  char path[512];
  snprintf(path, sizeof path, "%s/%s", c->folder, file->name);
  FILE *fp = fopen(path, "rb");
  if (!fp) return;
  enum { LIMIT = 4096, PAGE = 24 };
  unsigned char (*lines)[81] = calloc(LIMIT, 81);
  if (!lines) {
    fclose(fp);
    return;
  }
  int pet = !SDL_strcasecmp(strrchr(file->name, '.'), ".seq");
  int row = 0, col = 0, prev = 0, b, offset = 0, budget = 256 * 1024;
  while (row < LIMIT && budget-- && (b = fgetc(fp)) != EOF) {
    if (b == '\r' || b == '\n') {
      if (!(b == '\n' && prev == '\r')) ++row;
      col = 0;
    } else if (b >= 32 && (!pet || b < 128 || b >= 160)) {
      if (col == (pet ? 40 : 80)) {
        col = 0;
        if (++row == LIMIT) break;
      }
      lines[row][col++] = (unsigned char)b;
    }
    prev = b;
  }
  fclose(fp);
  int count = row + (col > 0);
  while (start_dialog(pet ? "PETSCII   /   SEQ" : "CP437   /   NFO", 1)) {
    if (offset > count - PAGE) offset = count - PAGE;
    if (offset < 0) offset = 0;
    rect(136, 96, 688, 406, 4, pet ? 0x26206b : BLACK);
    for (int i = 0; i < PAGE && offset + i < count; ++i)
      draw_scene_line(160, 107 + 16 * i, lines[offset + i], pet);
    label(64, 545, file->name, 15, MONO, MINT, 580);
    if (row >= LIMIT || budget < 0)
      right(897, 545, T("Preview truncated", "Förkortad visning", "Vorschau gekürzt"), 14, MONO,
            PEACH);
    button(GO_BACK, 60, 170, back_text(), SUBTLE);
    button(8, 553, 166, "PgUp", SUBTLE);
    button(9, 734, 166, "PgDn", SUBTLE);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK) break;
    if (id == 8 || k.sym == SDLK_PAGEUP) offset -= PAGE;
    if (id == 9 || k.sym == SDLK_PAGEDOWN) offset += PAGE;
    if (k.sym == SDLK_UP) --offset;
    if (k.sym == SDLK_DOWN) ++offset;
    if (k.sym == SDLK_HOME) offset = 0;
    if (k.sym == SDLK_END) offset = count;
  }
  free(lines);
}

static int scene_note_form(SceneCatalog *c, SceneEntry *e) {
  SceneNote *saved = e->mark >= 0 ? &c->notes[e->mark] : NULL;
  char value[192] = "";
  if (saved) strcpy(value, saved->note);
  size_t cursor = strlen(value);
  while (start(T("File note", "Filanteckning", "Dateinotiz"))) {
    label(174, 170, e->file->name, 17, CODE, ACCENT, 610);
    field(9, 174, 257, 610, T("Note", "Anteckning", "Notiz"), value, 1, cursor);
    buttons(T("Saved locally in your Signal profile.", "Sparas lokalt i din Signal-profil.",
              "Lokal im Signal-Profil gespeichert."),
            T("Save", "Spara", "Speichern"), 0);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK) break;
    if (id == SAVE) return scene_annotate(c, e, saved && saved->star, value);
    if (k.sym != SDLK_UNKNOWN) type_text(k, value, sizeof value, &cursor);
  }
  return 1;
}

static int scene_change_folder(char folder[256]) {
  char path[256];
  strcpy(path, folder);
  for (;;) {
    Dir *dir = music_listing(path);
    if (!dir) return 0;
    const char **names = calloc(dir->numentries + 4, sizeof *names);
    if (!names) {
      dir_free(dir);
      return 0;
    }
    names[0] = T("Use this folder", "Använd mappen", "Ordner verwenden");
    names[1] = T("[..]  Parent folder", "[..]  En nivå upp", "[..]  Übergeordneter Ordner");
    names[2] = T("[~]   Home", "[~]   Hem", "[~]   Benutzerordner");
    int n = 3;
    for (DirEntry *e = dir->firstentry; e && n < dir->numentries + 3; e = e->next)
      if (!e->pseudo && e->type == T_DIR && e->name && !path_is_disk_image(e->name))
        names[n++] = e->name;
    int id = choose_items(T("Choose folder", "Välj mapp", "Ordner wählen"), path, names, n,
                          T("Open", "Öppna", "Öffnen"), 1);
    int ok = 1;
    if (id == 0) strcpy(folder, path);
    if (id == 1) ok = cfg_change_dir(path, "..");
    if (id == 2) {
      ok = cfg_homedir && strlen(cfg_homedir) < sizeof path;
      if (ok) strcpy(path, cfg_homedir);
    }
    if (id >= 3) ok = fs_subfolder(path, names[id]);
    free(names);
    dir_free(dir);
    if (id <= 0 || !ok) return id == 0;
  }
}

static void catalog_disk(SceneCatalog *c, SceneEntry *e) {
  FileSelector *browser = fs_new("Disk Studio", c->folder, 1);
  if (!browser) return;
  if (browser->dir && !strcmp(browser->path, c->folder)) {
    int pos = 0;
    for (DirEntry *f = browser->dir->firstentry; f; f = f->next, ++pos) {
      if (!f->pseudo && f->name && !strcmp(f->name, e->file->name)) {
        browser->current = pos;
        disk_studio(browser);
        break;
      }
    }
  }
  fs_free(browser);
}

static const char *scene_action(enum SceneKind kind) {
  switch (kind) {
  case SCENE_DISK:
    return "Disk Studio";
  case SCENE_RUN:
    return T("Open in VICE", "Öppna i VICE", "In VICE öffnen");
  case SCENE_SOUND:
    return T("Play music", "Spela musik", "Musik spielen");
  default:
    return T("Preview", "Förhandsvisa", "Vorschau");
  }
}

static int catalog_offset(const char *text, int size, enum Face face, int width, Uint32 since) {
  int distance = measure(text, size, face) - width;
  if (distance <= 0) return 0;
  int phase = ((SDL_GetTicks() - since) / 32) % (2 * distance + 80);
  int offset = phase <= distance + 40 ? phase - 40 : 2 * distance + 80 - phase;
  return offset < 0 ? 0 : offset > distance ? distance : offset;
}

void signal_catalog(void) {
  enum { GROUP = 40, CHANGE = 50, RELOAD, STAR, NOTE, VICE_OPEN, SEND, VISIBLE = 7 };
  const char *groups[] = {T("All", "Alla", "Alle"),
                          T("Disks", "Diskar", "Disks"),
                          T("Programs", "Program", "Programme"),
                          T("Music", "Musik", "Musik"),
                          T("Text", "Text", "Text"),
                          T("Favorites", "Favoriter", "Favoriten")};
  const Uint32 colors[] = {INK, MINT, VIOLET, ACCENT, PEACH, ACCENT};
  char folder[256], query[80] = "", path[280];
  snprintf(folder, sizeof folder, "%s", cfg_dldir);
  if (path_is_disk_image(folder)) cfg_change_dir(folder, "..");
  SceneCatalog *c = scene_load(folder);
  if (!c && cfg_homedir) {
    c = scene_load(cfg_homedir);
    if (c) strcpy(folder, c->folder);
  }
  if (!c) {
    menu_draw_message_timed(T("Cannot read folder", "Kan inte läsa mapp", "Ordner nicht lesbar"),
                            1200);
    return;
  }
  size_t cursor = 0;
  int selected = 0, first = 0, group = SCENE_ALL;
  int last = -1;
  Uint32 since = SDL_GetTicks();
  const char *status = NULL;
  while (start_dialog(T("Scene Library", "Scenbibliotek", "Scene-Bibliothek"), 1)) {
    const char *where = browser_path(c->folder, path);
    while (*where && measure(where, 14, MONO) > 324) where += next_char(where, 0);
    int over = area(CHANGE, 440, 29, 379, 43);
    panel(440, 29, 379, 43, 4, over ? MINT : EDGE, PANEL);
    icon(451, 40, FOLDER, PEACH);
    label(483, 51, where, 14, MONO, over ? ACCENT : INK, 326);
    for (int i = 0; i < SCENE_KINDS; ++i) {
      int x = 70 + 137 * i, hot = area(GROUP + i, x, 93, 134, 43);
      if (hot || i == group) rect(x, 93, 134, 43, 4, i == group ? SELECTED : SUBTLE);
      if (i == group) rect(x + 11, 133, 112, 3, 0, colors[i]);
      label(x + (134 - measure(groups[i], 15, CODE)) / 2, 114, groups[i], 15, CODE,
            i == group ? colors[i] : DIM, 131);
    }
    field(9, 83, 171, 423,
          T("Find a file or note", "Sök fil eller anteckning", "Datei oder Notiz suchen"), query, 1,
          cursor);
    char info[96];
    if (selected >= c->visible) selected = c->visible - 1;
    if (selected < 0) selected = 0;
    if (selected < first) first = selected;
    if (selected >= first + VISIBLE) first = selected - VISIBLE + 1;
    snprintf(info, sizeof info, "%d/%d", c->visible ? selected + 1 : 0, c->visible);
    right(595, 193, info, 13, MONO, MINT);
    for (int i = first; i < c->visible && i < first + VISIBLE; ++i) {
      SceneEntry *item = c->entries + c->rows[i];
      DirEntry *f = item->file;
      const char *ext = strrchr(f->name, '.') + 1;
      int y = 225 + 39 * (i - first), active = selected == i;
      int hot = area(FIRST + i - first, 80, y, 520, 38);
      if (active || hot) rect(80, y, 520, 38, 4, active ? SELECTED : SUBTLE);
      Uint32 tint = colors[item->kind];
      if (active) rect(80, y + 3, 3, 32, 0, tint);
      char type[6] = {0};
      for (int j = 0; ext[j] && j < 5; j++) type[j] = toupper((unsigned char)ext[j]);
      label(94, y + 19, type, 14, CODE, tint, 47);
      label(148, y + 19, f->name, 15, MONO, active ? INK : DIM, 414);
      if (item->mark >= 0 && c->notes[item->mark].star) icon(568, y + 9, FLOPPY_FILLED, ACCENT);
    }
    if (!c->visible) {
      label(92, 276, T("No matching files", "Inga matchande filer", "Keine passenden Dateien"), 17,
            BOLD, INK, 450);
      label(92, 313,
            T("Choose another folder above.", "Välj en annan mapp ovan.",
              "Oben einen anderen Ordner wählen."),
            14, MONO, SOFT, 470);
    }
    if (last != selected) {
      last = selected;
      since = SDL_GetTicks();
    }
    SceneEntry *e = c->visible ? c->entries + c->rows[selected] : NULL;
    DirEntry *file = e ? e->file : NULL;
    SceneNote *saved = e && e->mark >= 0 ? c->notes + e->mark : NULL;
    int star = saved && saved->star;
    rect(613, 153, 1, 340, 0, EDGE);
    if (e) {
      Uint32 tint = colors[e->kind];
      if (e->kind == SCENE_DISK)
        disk(633, 158, 1);
      else if (e->kind == SCENE_RUN)
        computer_icon(633, 157, PLATFORM_C64);
      else
        icon(639, 164, e->kind == SCENE_SOUND ? RADIO_ICON : TERMINAL, tint);
      label(681, 175, groups[e->kind], 15, CODE, tint, 145);
      int hot = area(STAR, 828, 147, 54, 53);
      favorite_disk(836, 155, star, hot);
      scrolling_label(636, 215, file->name, 16, BOLD, INK, 238,
                      catalog_offset(file->name, 16, BOLD, 238, since));
      snprintf(info, sizeof info, "%u B", file->size);
      label(636, 242, info, 14, MONO, SOFT, 232);
      const char *source = xfer_origin(c->folder, file->name);
      label(636, 270, source ? source : T("Local file", "Lokal fil", "Lokale Datei"), 14, MONO,
            MINT, 235);
      rect(636, 292, 237, 1, 0, EDGE);
      hot = area(NOTE, 627, 302, 252, 71);
      label(636, 319, T("F3   Edit note", "F3   Anteckning", "F3   Notiz ändern"), 14, CODE,
            hot ? ACCENT : PEACH, 236);
      if (saved && *saved->note)
        scrolling_label(636, 349, saved->note, 14, MONO, DIM, 236,
                        catalog_offset(saved->note, 14, MONO, 236, since));
      if (vice_format(file->name)) {
        hot = area(VICE_OPEN, 633, 390, 240, 40);
        panel(633, 390, 240, 40, 4, hot ? ACCENT : EDGE, SUBTLE);
        label(648, 410, "F8   VICE", 15, CODE, INK, 206);
      }
      if (ultimate_media(file->name)) {
        hot = area(SEND, 633, 444, 240, 40);
        panel(633, 444, 240, 40, 4, hot ? ACCENT : EDGE, SUBTLE);
        label(648, 464, T("F9   Send to C64", "F9   Skicka till C64", "F9   An C64 senden"), 15,
              CODE, INK, 213);
      }
    }
    label(62, 543,
          status ? status
                 : T("Tab  Filter     F2  Favorite     F5  Refresh     F6  Folder",
                     "Tab  Filter     F2  Favorit     F5  Läs om     F6  Mapp",
                     "Tab  Filter     F2  Favorit     F5  Aktualisieren     F6  Ordner"),
          14, MONO, status ? PEACH : DIM, 826);
    button(GO_BACK, 60, 170, back_text(), SUBTLE);
    button(RELOAD, 245, 180, T("F5  Refresh", "F5  Läs om", "F5  Neu laden"), SUBTLE);
    if (e) button(SAVE, 607, 293, scene_action(e->kind), ACCENT);
    SDL_keysym k;
    int id = form_event(&k, e && (measure(file->name, 16, BOLD) > 238 ||
                                  (saved && measure(saved->note, 14, MONO) > 236)));
    if (!id && k.sym == SDLK_UNKNOWN) continue;
    status = NULL;
    int reload = 0, filter = 0;
    if (id == GO_BACK) {
      if (k.sym != SDLK_ESCAPE || !*query) break;
      query[0] = 0;
      cursor = 0;
      filter = 1;
    } else if (id == CHANGE || k.sym == SDLK_F6) {
      strcpy(folder, c->folder);
      reload = scene_change_folder(folder);
      if (reload) {
        query[0] = 0;
        cursor = selected = first = 0;
      }
    } else if (k.sym == SDLK_F5 || id == RELOAD)
      reload = 1;
    else if (k.sym == SDLK_TAB || (id >= GROUP && id < GROUP + SCENE_KINDS)) {
      group = id >= GROUP ? id - GROUP
                          : (group + ((k.mod & KMOD_SHIFT) ? SCENE_KINDS - 1 : 1)) % SCENE_KINDS;
      filter = 1;
    } else if (id >= FIRST && id < FIRST + VISIBLE)
      selected = first + id - FIRST;
    else if (k.sym == SDLK_UP)
      --selected;
    else if (k.sym == SDLK_DOWN)
      ++selected;
    else if (k.sym == SDLK_PAGEUP)
      selected -= VISIBLE;
    else if (k.sym == SDLK_PAGEDOWN)
      selected += VISIBLE;
    else if (e && (id == STAR || k.sym == SDLK_F2 || id == NOTE || k.sym == SDLK_F3)) {
      int ok = (id == STAR || k.sym == SDLK_F2)
                   ? scene_annotate(c, e, !star, saved ? saved->note : "")
                   : scene_note_form(c, e);
      if (!ok)
        status =
            T("Could not save library details.", "Kunde inte spara.", "Speichern fehlgeschlagen.");
      scene_filter(c, group, query);
    } else if (e && (id == VICE_OPEN || k.sym == SDLK_F8) && vice_format(file->name))
      confirm_vice(c->folder, file, 0);
    else if (e && (id == SEND || k.sym == SDLK_F9) && ultimate_media(file->name))
      signal_ultimate(c->folder, file->name);
    else if (e && id == SAVE) {
      switch (e->kind) {
      case SCENE_RUN:
        confirm_vice(c->folder, file, 0);
        break;
      case SCENE_DISK:
        catalog_disk(c, e);
        reload = 1;
        break;
      case SCENE_TEXT:
        scene_text(c, file);
        break;
      case SCENE_SOUND:
        status = play_tune(c->folder, file->name)
                     ? T("Playback started", "Uppspelning startad", "Wiedergabe gestartet")
                     : T("Cannot play this file", "Kan inte spela filen", "Datei nicht abspielbar");
        break;
      default:
        break;
      }
    } else if (k.sym != SDLK_UNKNOWN) {
      char old[80];
      strcpy(old, query);
      type_text(k, query, sizeof query, &cursor);
      filter = strcmp(query, old);
    }
    if (reload || filter) last = -1;
    if (reload) {
      SceneCatalog *next = scene_load(folder);
      if (next) {
        scene_free(c);
        c = next;
      } else {
        strcpy(folder, c->folder);
        status = T("Cannot read folder", "Kan inte läsa mapp", "Ordner nicht lesbar");
      }
      scene_filter(c, group, query);
    }
    if (filter) {
      scene_filter(c, group, query);
      selected = first = 0;
    }
  }
  scene_free(c);
}

/* The map is a snapshot from the same directory read as the file list.
 * Columns represent tracks. A row is a sector on that track. */
static void disk_map(Dir *dir, DirEntry *file) {
  char name[64], meta[80], id[4], dos[4];
  fs_petscii_name_to_display(dir->title ? dir->title : "", name, sizeof name);
  fs_petscii_name_to_display((char *)dir->id, id, sizeof id);
  fs_petscii_name_to_display((char *)dir->dostype, dos, sizeof dos);
  disk(639, 148, 2);
  label(683, 151, *name ? name : "DISK", 17, CODE, INK, 220);
  snprintf(meta, sizeof meta, "%s   /   %s   %s",
           dir->tracks == 80   ? "D81"
           : dir->tracks == 70 ? "D71"
                               : "D64",
           id, dos);
  label(683, 178, meta, 14, MONO, VIOLET, 222);
  rect(640, 209, 264, 135, 5, BASE);
  int h = dir->tracks == 80 ? 3 : 6;
  for (int t = 0; t < dir->tracks; t++) {
    int x = 651 + 242 * t / dir->tracks;
    for (int s = 0; s < dir->sectors[t]; s++) {
      int active = file && !file->pseudo && file->track == t + 1 && file->sector == s;
      rect(x, 216 + s * h, 242 / dir->tracks - 1, h - 1, 0,
           active                 ? PEACH
           : dir->allocated[t][s] ? MINT
                                  : 0x303d61);
    }
  }
  snprintf(meta, sizeof meta, "%d %s", dir->tracks, T("tracks", "spår", "Spuren"));
  label(642, 368, meta, 14, MONO, DIM, 118);
  snprintf(meta, sizeof meta, "%d %s", dir->blocksfree, T("free", "lediga", "frei"));
  right(901, 368, meta, 15, CODE, ACCENT);
  if (file && !file->pseudo) {
    fs_petscii_name_to_display(file->name ? file->name : "", name, sizeof name);
    label(641, 402, name, 17, CODE, INK, 260);
    snprintf(meta, sizeof meta, "T%02d  S%02d     %s    %u BLK", file->track, file->sector,
             dir_type[file->type & 7], file->size);
    label(641, 432, meta, 14, MONO, PEACH, 265);
    if (vice_media(fsel)) menu_button(640, 468, 120, "F8  VICE", 0);
    if (c64_media(fsel))
      menu_button(770, 468, 136, "F9  C64", 1);
    else
      label(641, 488,
            T("Mount the disk to use this file.", "Montera disken för att läsa filen.",
              "Diskette für diese Datei einlegen."),
            14, UI, DIM, 266);
  } else {
    rect(643, 394, 10, 10, 1, MINT);
    label(662, 399, T("Used", "Använda", "Belegt"), 14, UI, INK, 108);
    rect(775, 394, 10, 10, 1, 0x303d61);
    label(794, 399, T("Free blocks", "Lediga block", "Freie Blöcke"), 14, UI, INK, 115);
    rect(637, 428, 270, 1, 0, EDGE);
    label(641, 456, T("Select a file to see its", "Välj en fil för att se", "Datei auswählen, um den"),
          15, UI, DIM, 265);
    label(641, 483,
          T("first sector in orange.", "första sektorn i orange.", "Startsektor zu markieren."), 15, UI,
          DIM, 265);
  }
}
static void file_inspector(FileSelector *fs) {
  Dir *dir = fs->dir;
  DirEntry *file = dir && fs->numentries ? dir_find(dir, fs->current + fs->offset) : NULL;
  panel(616, 123, 314, 409, 10, EDGE, PANEL);
  if (dir && dir->blocksfree >= 0) {
    disk_map(dir, file);
    return;
  }
  if (!file || !file->name) return;
  const char *name = file->name;
  int real = !file->pseudo, medium = real && (vice_media(fs) || c64_media(fs));
  if (!real)
    name = !strcmp(name, FS_BACK_ENTRY) ? T("Parent folder", "Överordnad mapp", "Übergeordneter Ordner")
           : !strcmp(name, FS_HOME_ENTRY) ? T("Home folder", "Hemmapp", "Heimordner")
                                          : T("Current location", "Aktuell plats", "Aktueller Ort");
  if (medium)
    disk(641, 151, 1);
  else
    icon(645, 155, file->type == T_DIR ? FOLDER : COPY, PEACH);
  const char *ext = real ? strrchr(name, '.') : NULL;
  label(688, 165,
        medium && ext         ? ext + 1
        : file->type == T_DIR ? T("Folder", "Mapp", "Ordner")
                              : T("File", "Fil", "Datei"),
        18, CODE, MINT, 207);
  label(640, 221, name, 18, BOLD, INK, 265);
  char value[64];
  if (real && file->type != T_DIR)
    snprintf(value, sizeof value, "%u bytes", file->size);
  else
    snprintf(value, sizeof value, "%s", T("Browse", "Bläddra", "Durchsuchen"));
  label(640, 252, value, 15, MONO, DIM, 265);
  rect(638, 281, 270, 1, 0, EDGE);
  menu_button(640, 304, 266, T("C    New folder", "C    Ny mapp", "C    Neuer Ordner"), 0);
  if (tune_type(fs))
    menu_button(640, 366, 266,
                tune_type(fs) == SID_TUNE
                    ? (music_native_sid()
                           ? T("F5    Play SID", "F5    Spela SID", "F5    SID abspielen")
                           : "F5    VSID")
                    : T("F5    Play module", "F5    Spela modul", "F5    Modul abspielen"),
                0);
  else if (vice_media(fs))
    menu_button(640, 366, 266, T("F8    Open in VICE", "F8    Öppna i VICE", "F8    In VICE öffnen"),
                0);
  if (c64_media(fs))
    menu_button(640, 428, 266, T("F9    Send to C64", "F9    Skicka till C64", "F9    An C64 senden"),
                1);
  if (!medium && !tune_type(fs)) {
    label(641, 392,
          T("Select a disk or program", "Välj en disk eller ett program", "Disk oder Programm wählen"),
          15, UI, DIM, 266);
    label(641, 417, T("for VICE and C64 actions.", "för VICE och C64.", "für VICE- und C64-Aktionen."),
          15, UI, DIM, 266);
  }
}
static void jump_folder(FileSelector *fs, int place) {
  const char *places[] = {cfg_homedir, cfg_dldir, cfg_xferdir, cfg_seqdir};
  const char *path = places[place];
  if (!path || !*path || strlen(path) >= sizeof fs->path || !strcmp(fs->path, path)) return;
  /* Retain the current listing when a bookmark points to removable media
   * which is no longer available. */
  Dir *next = fs_listing(fs, path);
  if (!next || !next->numentries) {
    if (next) dir_free(next);
    menu_draw_message_timed(
        T("Location unavailable", "Platsen är inte tillgänglig", "Pfad nicht verfügbar"), 1200);
  } else {
    if (fs->dir) dir_free(fs->dir);
    fs->dir = next;
    fs->current = fs->offset = fs->numtagged = 0;
    fs->selectedfile = NULL;
    fs->numentries = next->numentries;
    strcpy(fs->path, path);
  }
  fs_draw(fs);
  gfx_vbl();
}

static void browser(const char *title) {
  FileSelector *fs = fsel;
  if (!fs) return;
  int image = fs->dir && fs->dir->blocksfree >= 0;
  char info[280];
  const char *heading = select_mode == SEL_MULTIFILE ? T("Send files", "Skicka filer", "Dateien senden")
                        : select_mode == SEL_FILE    ? T("Select file", "Välj fil", "Datei auswählen")
                                                     : title;
  icon(33, 26, FOLDER, PEACH);
  if (!strcmp(heading, "Browse / set download target"))
    heading = T("Disk browser", "Diskhantering", "Diskettenbrowser");
  scene_title(69, 36, heading, 306, PEACH);
  const char *places[] = {T("Home", "Hem", "Home"), T("Downloads", "Hämtade", "Downloads"),
                          T("Uploads", "Skickade", "Uploads"), "SEQ"};
  for (int i = 0; i < 4; i++)
    menu_button(390 + i * 137, 15, 129, places[i], 0);
  file_inspector(fs);
  panel(30, 69, 900, 40, 7, EDGE, PANEL);
  icon(43, 79, BACK, ACCENT);
  const char *path = browser_path(fs->path, info);
  while (*path && measure(path, 15, MONO) > 823)
    path += next_char(path, 0);
  label(79, 89, path, 15, MONO, INK, 835);
  DirEntry *de = fs->dir ? dir_find(fs->dir, fs->offset) : NULL;
  for (int i = 0; de && i < fs->filesperpage; i++, de = de->next) {
    int y = 123 + 41 * i, active = i == fs->current;
    const char *name = de->name ? de->name : "";
    int directory = de->type == T_DIR, media = !image && !de->pseudo && path_is_media_image(name);
    char display[64], size[48] = "", type[60] = "";
    int back = de->pseudo && !strcmp(name, FS_BACK_ENTRY);
    int use = de->pseudo && !strcmp(name, FS_SELECT_ENTRY);
    if (use)
      name = select_mode != SEL_DIR ? T("Current location", "Aktuell plats", "Aktueller Ort")
             : image                ? T("Use this disk", "Använd denna disk", "Disk verwenden")
                                    : T("Use this folder", "Använd denna mapp", "Ordner verwenden");
    else if (back)
      name = T("Parent folder", "Överordnad mapp", "Übergeordneter Ordner");
    else if (de->pseudo && !strcmp(name, FS_HOME_ENTRY))
      name = T("Home folder", "Hemmapp", "Heimordner");
    else if (image && !de->pseudo) {
      fs_petscii_name_to_display(name, display, sizeof display);
      name = display;
      snprintf(type, sizeof type, "%s%s%s", de->closed ? "" : "*", dir_type[de->type & 7],
               de->locked ? T("  Locked", "  Låst", "  Gesperrt") : "");
      snprintf(size, sizeof size, "%u %s", de->size,
               de->size == 1 ? T("block", "block", "Block") : T("blocks", "block", "Blöcke"));
    } else if (media)
      snprintf(type, sizeof type, "%s", strrchr(name, '.') + 1);
    else if (!directory && !de->pseudo) {
      const char *ext = strrchr(name, '.');
      if (ext) snprintf(type, sizeof type, "%.10s", ext + 1);
      if (de->size >= 1048576)
        snprintf(size, sizeof size, "%.1f MiB", de->size / 1048576.);
      else if (de->size >= 1024)
        snprintf(size, sizeof size, "%.1f KiB", de->size / 1024.);
      else
        snprintf(size, sizeof size, "%u B", de->size);
    }
    if (active)
      panel(30, y, 563, 40, 7, SELECT_EDGE, SELECTED);
    else
      rect(42, y + 40, 538, 1, 0, EDGE);
    icon(44, y + 10,
         use         ? ENTER
         : back      ? BACK
         : media     ? FLOPPY_FILLED
         : directory ? FOLDER
                     : COPY,
         active      ? ACCENT
         : media     ? VIOLET
         : directory ? MINT
                     : SOFT);
    if (!image || de->pseudo || !draw_disk_name(80, y + 20, de->rawname, active ? ACCENT : 0xc2baff))
      label(80, y + 20, name, 17, active ? BOLD : UI,
            active                          ? ACCENT
            : use && select_mode != SEL_DIR ? SOFT
                                            : INK,
            306);
    if (de->tagged) {
      rect(386, y + 9, 27, 22, 4, MINT);
      label(393, y + 20, "+", 17, CODE, BLACK, 18);
    }
    if (media || (!image && vice_format(name))) {
      for (char *p = type; *p; p++)
        *p = SDL_toupper(*p);
      panel(419, y + 7, 64, 26, 4, media ? 0x664a88 : SELECT_EDGE, media ? 0x261d39 : SELECTED);
      label(429, y + 20, type, 14, CODE, media ? VIOLET : ACCENT, 52);
    } else
      label(423, y + 20, type, 13, MONO, DIM, 65);
    if (directory || use)
      icon(558, y + 10, ARROW, active ? ACCENT : DIM);
    else
      right(580, y + 20, size, 13, MONO, DIM);
  }
  if (fs->numentries > fs->filesperpage) {
    int bar = fs->filesperpage * 41;
    int thumb = bar * fs->filesperpage / fs->numentries;
    if (thumb < 15) thumb = 15;
    rect(600, 123, 3, bar, 1, EDGE);
    rect(600, 123 + (bar - thumb) * fs->offset / (fs->numentries - fs->filesperpage), 3, thumb, 1,
         MINT);
  }
  if (!fs->numentries)
    label(42, 160, T("Cannot open folder", "Kan inte läsa mapp", "Ordner nicht verfügbar"), 17, UI, RED,
          870);
  snprintf(info, sizeof info, "%d / %d", fs->numentries ? fs->offset + fs->current + 1 : 0,
           fs->numentries);
  right(920, 563, info, 15, MONO, DIM);
  browser_actions(image, -1);
  rect(0, 590, 960, 1, 0, EDGE);
  menu_button(30, 610, 151, back_text(), 0);
  if (select_mode == SEL_MULTIFILE) {
    snprintf(info, sizeof info, "%s (%d)",
             T("Space   Tag", "Mellanslag   Markera", "Leertaste   Wählen"), fs->numtagged);
    menu_button(195, 610, 230, info, 0);
  }
  if (studio_available(fs)) {
    menu_button(195, 610, 314, T("F6   Split view", "F6   Delad vy", "F6   Geteilte Ansicht"), 0);
    rect(212, 622, 23, 18, 2, MINT);
    rect(214, 624, 9, 14, 0, SUBTLE);
    rect(225, 624, 8, 14, 0, SUBTLE);
  }
  menu_button(552, 610, 68, "<", 0);
  menu_button(628, 610, 68, ">", 0);
  menu_button(710, 610, 220,
              fs->numtagged ? T("Enter   Send", "Enter   Skicka", "Enter   Senden")
                            : T("Enter   Select", "Enter   Välj", "Enter   Auswählen"),
              1);
}
static void choose_transfer(int dir, int protocol) {
  const char *items[] = {"Xmodem",  "Xmodem / CRC", "Xmodem 1K",     "Punter",
                         "Rainbow", "Multi Punter", "Zmodem (batch)"};
  icon(65, 49, DOWNLINK, MINT);
  scene_title(102, 59, T("File transfer", "Filöverföring", "Dateiübertragung"), 630, ACCENT);
  label(66, 126, T("Direction", "Riktning", "Richtung"), 16, UI, DIM, 292);
  label(416, 126, T("Protocol", "Protokoll", "Protokoll"), 16, UI, DIM, 360);
  for (int i = 0; i < 9; i++) {
    int left = i < 2, x = left ? 65 : 416, y = 155 + (left ? i : i - 2) * 56, w = left ? 318 : 480;
    int active = left ? dir == i + 1 : protocol == i - 1;
    panel(x, y, w, 48, 8, active ? ACCENT : EDGE, active ? SELECTED : PANEL);
    char key[2] = {left ? (i ? 'R' : 'S') : "XC1PWMZ"[i - 2], 0};
    label(x + 20, y + 24, key, 16, MONO, active ? ACCENT : SOFT, 24);
    label(x + 62, y + 24,
          !i       ? T("Send file", "Skicka fil", "Datei senden")
          : i == 1 ? T("Receive file", "Ta emot fil", "Datei empfangen")
                   : items[i - 2],
          17, BOLD, active ? ACCENT : INK, w - 85);
    if (active) rect(x + w - 30, y + 20, 8, 8, 4, MINT);
  }
  menu_button(65, 586, 165, back_text(), 0);
  menu_button(667, 586, 229, T("Enter   Continue", "Enter   Fortsätt", "Enter   Weiter"), 1);
}
static void progress(const char *file, const char *protocol, int bytes, int total) {
  const TransferView *view = &menu_transfer;
  char info[160], amount[80];
  const char *verb =
      view->sending ? T("Sending", "Skickar", "Senden") : T("Receiving", "Tar emot", "Empfang");
  icon(40, 34, DOWNLINK, MINT);
  scene_title(79, 44, verb, 500, ACCENT);
  right(916, 44, view->seq ? "PETSCII  /  SEQ" : protocol, 17, MONO, ACCENT);
  label(42, 104, file, 20, BOLD, INK, 675);
  if (total > 0) {
    snprintf(amount, sizeof amount, "%d%%", (int)(100LL * bytes / total));
    right(916, 104, amount, 20, MONO, MINT);
  }
  rect(42, 141, 876, 9, 4, SUBTLE);
  if (total > 0 && bytes > 0) rect(42, 141, (int)(876LL * bytes / total), 9, 4, MINT);
  if (total > 0)
    snprintf(amount, sizeof amount, "%d / %d B", bytes, total);
  else
    snprintf(amount, sizeof amount, "%d B", bytes);
  snprintf(info, sizeof info, "%s    %lld %s    %d B/s", amount, (bytes + 253LL) / 254,
           T("blocks", "block", "Blöcke"), view->bytes_per_sec);
  label(42, 188, info, 15, MONO, DIM, 750);
  if (view->bytes_per_sec > 0 && total > 0) {
    int t = (total - bytes) / view->bytes_per_sec;
    snprintf(info, sizeof info, "ETA  %d:%02d", t / 60, t % 60);
    right(916, 188, info, 15, MONO, DIM);
  }
  panel(42, 226, 876, 420, 9, EDGE, PANEL);
  if (!view->seq) {
    for (int i = 0; i < view->count; i += 16) {
      char hex[49] = {0}, ascii[17] = {0};
      for (int j = 0; j < 16 && i + j < view->count; j++) {
        unsigned char ch = view->data[i + j];
        snprintf(hex + j * 3, 4, "%02X ", ch);
        ascii[j] = ch >= 32 && ch < 127 ? ch : '.';
      }
      int y = 256 + i / 16 * 24;
      snprintf(info, sizeof info, "%08X",
               (unsigned)(bytes >= view->count ? bytes - view->count + i : i));
      label(64, y, info, 14, MONO, SOFT, 106);
      label(195, y, hex, 15, MONO, INK, 465);
      label(688, y, ascii, 15, MONO, MINT, 212);
    }
  }
  label(42, 657, menu_xfer_last_message(), 14, UI, DIM, 691);
  right(918, 657, T("Esc   Cancel", "Esc   Avbryt", "Esc   Abbrechen"), 14, UI, ACCENT);
}
static const char *dialog_title(const char *title) {
  /* Classic callbacks supply stable titles. Translate the shared file flows here. */
  static const char *names[][3] = {
      {"Browse / set download target", "Välj nedladdningsmål", "Downloadziel auswählen"},
      {"Save where?", "Välj plats", "Speicherort auswählen"},
      {"Save screen where?", "Spara skärmbild i", "Bildschirm speichern in"},
      {"Image filename (auto extension):", "Avbildens filnamn (automatiskt filtillägg)",
       "Dateiname (automatische Endung)"},
      {"Disk label:", "Disknamn", "Diskettenname"},
      {"Filename:", "Filnamn", "Dateiname"},
      {"New disk ID:", "Nytt disk-ID", "Neue Disk-ID"},
      {"New disk name:", "Nytt disknamn", "Neuer Diskettenname"},
      {"New name:", "Nytt namn", "Neuer Name"},
      {"New folder name:", "Nytt mappnamn", "Neuer Ordnername"},
      {"Upload folder", "Uppladdningar", "Upload-Ordner"},
      {"Download folder", "Nedladdningar", "Download-Ordner"},
      {"SEQ folder", "SEQ-mapp", "SEQ-Ordner"},
      {"Screenshot folder", "Skärmbilder", "Screenshot-Ordner"},
      {"Enter file name:", "Ange filnamn", "Dateinamen eingeben"},
      {"Not connected.", "Inte ansluten.", "Nicht verbunden."}};
  if (cfg_language == 1 || cfg_language == 2)
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i)
      if (!strcmp(title, names[i][0])) return names[i][cfg_language];
  return title;
}
static void paint_dialog(enum MenuPage page, const char *title, const char *text, int a, int b) {
  if (!paint_begin(menu_composite->w, menu_composite->h, 0)) return;
  scene_backdrop(page != PAGE_BROWSER);
  if (page != PAGE_PROGRESS) title = dialog_title(title);
  if (page == PAGE_BROWSER)
    browser(title);
  else if (page == PAGE_TRANSFER)
    choose_transfer(a, b);
  else if (page == PAGE_PROGRESS)
    progress(title, text, a, b);
  else if (page == PAGE_INPUT) {
    panel(93, 187, 774, 296, 14, EDGE, PANEL);
    label(123, 245, title, 21, BOLD, INK, 712);
    char input[256];
    snprintf(input, sizeof input, "%s", text);
    field(0, 123, 292, 714, "", input, 1, (size_t)a > strlen(input) ? strlen(input) : (size_t)a);
    menu_button(123, 400, 159, back_text(), 0);
    menu_button(597, 400, 240, T("Enter   Continue", "Enter   Fortsätt", "Enter   Weiter"), 1);
  } else {
    panel(78, 182, 804, 310, 14, EDGE, PANEL);
    logo(114, 217);
    label(173, 229, "CGTerm", 20, BOLD, INK, 680);
    for (int y = 292; *title && y <= 460; y += 30) {
      char line[512];
      size_t n = strcspn(title, "\n");
      if (n >= sizeof line) n = sizeof line - 1;
      memcpy(line, title, n);
      line[n] = 0;
      while (n && measure(line, 17, UI) > 716) {
        n = prev_char(line, n);
        line[n] = 0;
      }
      label(115, y, line, 17, UI, INK, 730);
      title += n;
      if (*title == '\n') title++;
    }
  }
  paint_end(menu_composite, 0);
  if (page == PAGE_PROGRESS && menu_transfer.seq) {
    /* Keep using the PETSCII renderer, including reverse and colour control bytes. */
    SDL_Rect from = {15, 154, 320, 184};
    int w = menu_composite->w * 3 / 5;
    SDL_Rect to = {(menu_composite->w - w) / 2, menu_composite->h * 235 / 600, w, w * 184 / 320};
    SDL_SoftStretch(menu_surface, &from, menu_composite, &to);
  }
}
void signal_menu_init(void) { menu_painter = paint_dialog; }
static int inside(int x, int y, int left, int top, int width, int height) {
  return x >= left && x < left + width && y >= top && y < top + height;
}
int signal_menu_event(SDL_Event *event) {
  static int last = -1;
  static Uint32 when;
  if (event->type == SDL_KEYDOWN) {
    last = -1;
    if (kbd_focus == FOCUS_SELECTDIR && studio_available(fsel) && event->key.keysym.sym == SDLK_F6) {
      disk_studio(fsel);
      return 1;
    }
    if (kbd_focus == FOCUS_SELECTDIR && fsel && event->key.keysym.sym == SDLK_F5 && tune_type(fsel)) {
      open_tune();
      return 1;
    }
    if (kbd_focus == FOCUS_SELECTDIR && fsel && event->key.keysym.sym == SDLK_F9) {
      open_c64();
      return 1;
    }
    if (kbd_focus == FOCUS_SELECTDIR && fsel && event->key.keysym.sym == SDLK_F8) {
      open_vice();
      return 1;
    }
  }
  if (event->type != SDL_MOUSEBUTTONDOWN || !menu_visible || !menu_composite) return 0;
  int x = event->button.x * 960 / menu_composite->w;
  int row = event->button.y - gfx_terminal_top();
  if (row < 0 || row >= menu_composite->h) return 0;
  int y = row * 672 / menu_composite->h;
  int left = event->button.button == SDL_BUTTON_LEFT;
  SDL_keysym sym = {0};
  if (kbd_focus == FOCUS_SELECTDIR && fsel) {
    if (event->button.button == 4)
      sym.sym = SDLK_UP;
    else if (event->button.button == 5)
      sym.sym = SDLK_DOWN;
    else if (!left)
      return 0;
    else if (inside(x, y, 195, 610, 314, 42) && studio_available(fsel)) {
      last = -1;
      disk_studio(fsel);
      return 1;
    } else if (inside(x, y, 30, 69, 900, 40))
      sym.sym = SDLK_BACKSPACE;
    else if (inside(x, y, 390, 15, 548, 42) && (x - 390) % 137 < 129) {
      last = -1;
      jump_folder(fsel, (x - 390) / 137);
      return 1;
    } else if (inside(x, y, 640, 366, 266, 42) && tune_type(fsel)) {
      last = -1;
      open_tune();
      return 1;
    } else if (fsel->dir &&
               (fsel->dir->blocksfree >= 0 ? inside(x, y, 770, 468, 136, 42)
                                           : inside(x, y, 640, 428, 266, 42)) &&
               c64_media(fsel)) {
      last = -1;
      open_c64();
      return 1;
    } else if (fsel->dir &&
               (fsel->dir->blocksfree >= 0 ? inside(x, y, 640, 468, 120, 42)
                                           : inside(x, y, 640, 366, 266, 42)) &&
               vice_media(fsel)) {
      last = -1;
      open_vice();
      return 1;
    } else if (inside(x, y, 640, 304, 266, 42) && fsel->dir && fsel->dir->blocksfree < 0)
      sym.sym = SDLK_c;
    else if (inside(x, y, 30, 123, 563, 410)) {
      int i = (y - 123) / 41;
      if (i + fsel->offset >= fsel->numentries) return 1;
      Uint32 now = SDL_GetTicks();
      if (last == i && fsel->current == i && now - when < 400)
        sym.sym = SDLK_RETURN;
      else {
        fsel->current = i;
        last = i;
        when = now;
        fs_draw(fsel);
        gfx_vbl();
        return 1;
      }
    } else if (inside(x, y, 30, 544, 768, 36) && fsel->dir)
      sym.sym = browser_actions(fsel->dir->blocksfree >= 0, x);
    else if (inside(x, y, 30, 610, 151, 42))
      sym.sym = SDLK_ESCAPE;
    else if (inside(x, y, 195, 610, 230, 42) && select_mode == SEL_MULTIFILE)
      sym.sym = SDLK_SPACE;
    else if (inside(x, y, 552, 610, 68, 42))
      sym.sym = SDLK_LEFT;
    else if (inside(x, y, 628, 610, 68, 42))
      sym.sym = SDLK_RIGHT;
    else if (inside(x, y, 710, 610, 220, 42))
      sym.sym = SDLK_RETURN;
    last = -1;
    if (sym.sym) ui_selectdirkey(&sym);
  } else if (left && kbd_focus == FOCUS_XFER) {
    if (inside(x, y, 65, 155, 318, 48)) sym.sym = SDLK_s;
    if (inside(x, y, 65, 211, 318, 48)) sym.sym = SDLK_r;
    for (int i = 0; i < 7; i++)
      if (inside(x, y, 416, 155 + i * 56, 480, 48)) sym.sym = protocol_keys[i];
    if (inside(x, y, 65, 586, 165, 42)) sym.sym = SDLK_ESCAPE;
    if (inside(x, y, 667, 586, 229, 42)) sym.sym = SDLK_RETURN;
    if (sym.sym) ui_xferkey(&sym);
  } else if (left && kbd_focus == FOCUS_INPUTCALL) {
    if (inside(x, y, 123, 400, 159, 42)) sym.sym = SDLK_ESCAPE;
    if (inside(x, y, 597, 400, 240, 42)) sym.sym = SDLK_RETURN;
    if (sym.sym) ui_inputkey(&sym);
  } else if (left && kbd_focus == FOCUS_REQUESTER)
    ui_requestkey(&sym);
  else
    return 0;
  gfx_vbl();
  return sym.sym == SDLK_ESCAPE ? 2 : 1;
}

int signal_post_speed(const char *file) {
  const char *speeds[] = {"300", "1200", "2400", "4800", "9600"};
  int selected = 0;
  while (start(T("Post SEQ to BBS", "Skicka SEQ till BBS", "SEQ an BBS senden"))) {
    label(174, 142, file, 19, BOLD, INK, 610);
    for (int i = 0; i < 5; i++) {
      int y = 184 + 60 * i;
      int hot = area(FIRST + i, 174, y, 612, 50);
      panel(174, y, 612, 50, 7, selected == i ? ACCENT : EDGE, hot ? SUBTLE : BASE);
      label(194, y + 25, speeds[i], 17, MONO, selected == i ? ACCENT : INK, 110);
      label(303, y + 25, "bps", 15, UI, DIM, 50);
      if (!i) right(762, y + 25, T("Default", "Standard", "Standard"), 15, UI, MINT);
    }
    buttons(T("Check the board is ready. Esc stops posting.",
              "Kontrollera att BBS:en är redo. Esc avbryter.",
              "Ist das Board bereit? Esc bricht den Versand ab."),
            T("Post SEQ", "Skicka SEQ", "SEQ senden"), 0);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK) break;
    if (id == SAVE) return selected;
    if (id >= FIRST) selected = id - FIRST;
    if (k.sym == SDLK_UP && selected > 0) selected--;
    if (k.sym == SDLK_DOWN && selected < 4) selected++;
  }
  return -1;
}

int signal_script(const char *host, int port, int state) {
  char script[LOGIN_SIZE] = {0}, masked[LOGIN_SIZE];
  int restore = state == LOGIN_HELD || state == LOGIN_LEGACY;
  int confirm = 0, saved = 0;
  size_t cursor = 0;
  const char *error = NULL;
  while (start(T("Login script", "Inloggningsskript", "Anmeldeskript"))) {
    char address[280];
    snprintf(address, sizeof address, "%s  /  %d", host, port);
    label(174, 151, address, 18, MONO, ACCENT, 613);
    if (restore) {
      L(174, 237,
        T("Restore the previous login for this address?", "Återställ tidigare inloggning för adressen?",
          "Bisherige Anmeldung für diese Adresse wiederherstellen?"),
        19, BOLD, INK);
      L(174, 306,
        T("Only restore a login you trust.", "Återställ bara en inloggning du litar på.",
          "Nur vertraute Anmeldungen aktivieren."),
        16, UI, DIM);
    } else {
      memset(masked, '*', strlen(script));
      masked[strlen(script)] = 0;
      field(FIRST, 174, 238, 612, T("New script", "Nytt skript", "Neues Skript"), masked, !confirm,
            cursor);
      L(174, 333, T("Example", "Exempel", "Beispiel"), 15, UI, DIM);
      L(174, 370, "w:Handle;s:USER;cr;w:Password;s:PASS;cr", 16, MONO, MINT);
      L(174, 432,
        T("Ctrl/Cmd+U clears this field.", "Ctrl/Cmd+U rensar fältet.", "Strg/Cmd+U leert das Feld."),
        15, UI, DIM);
    }
    buttons(error ? error
            : confirm
                ? T("Replace this saved login?", "Ersätt sparad inloggning?", "Anmeldung ersetzen?")
                : NULL,
            confirm   ? T("Confirm", "Bekräfta", "Bestätigen")
            : restore ? T("Restore", "Återställ", "Aktivieren")
                      : T("Save script", "Spara skript", "Speichern"),
            confirm);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK) {
      if (confirm) {
        confirm = 0;
        continue;
      }
      break;
    }
    if (id == SAVE) {
      if (!restore && state == LOGIN_SAVED && !confirm) {
        confirm = 1;
        continue;
      }
      const char *value = !strncmp(script, "login=", 6) ? script + 6 : script;
      saved = restore ? cfg_migrate_login(host, port) : cfg_store_login(host, port, value);
      if (saved) break;
      error = T("Check the script and system keyring.", "Kontrollera skript och nyckelring.",
                "Skript und Schlüsselbund prüfen.");
      confirm = 0;
    } else if (!confirm && !restore && k.sym) {
      error = type_text(k, script, sizeof script, &cursor) ? NULL : invalid();
    }
  }
  secret_clear(script, sizeof script);
  return saved;
}

/* Translate the action beside its key, so a change of language or zoom
 * cannot split one command over two pages of a fixed-width text file. */
void signal_help(void) {
  typedef struct {
    const char *key, *text;
  } HelpRow;
  const char *titles[] = {
      T("Boards", "BBS:er", "Boards"),
      T("During a call", "Under ett samtal", "Während der Verbindung"),
      T("Tabs and history", "Flikar och historik", "Tabs und Verlauf"),
      T("Files", "Filer", "Dateien"),
      T("Disk browser", "Diskhantering", "Diskettenbrowser"),
      T("Tools and settings", "Verktyg och inställningar", "Tools und Einstellungen"),
      T("Radio and hardware", "Radio och hårdvara", "Radio und Hardware"),
      T("C64 keyboard", "C64-tangentbord", "C64-Tastatur"),
      T("Signal shortcuts", "Genvägar i Signal", "Signal-Kurzbefehle"),
      T("Library and search", "Bibliotek och sökning", "Bibliothek und Suche")};
  enum { PAGES = sizeof titles / sizeof *titles, ITEMS = 9 };
  HelpRow pages[PAGES][ITEMS] = {
      {{"[+]   Ctrl+N", T("Add a board and choose its platform", "Lägg till BBS och välj plattform",
                          "Board und Plattform hinzufügen")},
       {"Ctrl+D", T("Toggle the favorite floppy", "Växla favoritdisketten", "Favorit umschalten")},
       {"Ctrl+E", T("Board notes. Ctrl+Enter saves", "Anteckningar. Ctrl+Enter sparar",
                    "Notizen. Strg+Enter speichert")},
       {"F3", T("Edit board or save a recent call", "Ändra BBS eller spara ett samtal",
                "Board bearbeiten oder Anruf speichern")},
       {"F6", T("Manage the welcome picture", "Hantera miniatyr", "Vorschaubild verwalten")},
       {"F9", T("Auto-login in the system keyring", "Autoinloggning i nyckelringen",
                "Auto-Login im Schlüsselspeicher")},
       {"F10", T("Quick dial without saved logins", "Direktanslut utan sparad inloggning",
                 "Direktwahl ohne gespeicherten Login")},
       {"Ctrl+I  /  Esc", T("Show details or go back", "Visa detaljer eller gå tillbaka",
                            "Details anzeigen oder zurück")},
       {"F12", T("Open the terminal from the desktop", "Öppna terminalen från menyn",
                 "Terminal vom Menü aus öffnen")}},
      {{"Esc  T", T("Transfer files. R receives, S sends", "Överför filer. R tar emot, S skickar",
                    "Dateitransfer. R empfängt, S sendet")},
       {"Esc  N", T("Create a new disk image", "Skapa ny diskavbild", "Neues Diskettenimage")},
       {"Esc  L / P",
        T("Load locally or post a SEQ", "Läs in eller skicka SEQ", "SEQ öffnen oder senden")},
       {"Esc  S / I", T("Save screen as SEQ or PNG", "Spara skärmen som SEQ eller PNG",
                        "Bildschirm als SEQ oder PNG speichern")},
       {"Esc  F", T("Toggle fullscreen", "Växla helskärm", "Vollbild umschalten")},
       {"Esc  /", T("Search the directory", "Sök i katalogen", "Verzeichnis durchsuchen")},
       {"Esc  D", T("Confirm disconnect", "Bekräfta frånkoppling", "Trennen bestätigen")},
       {"Ctrl+Shift+T",
        T("Preview a board thumbnail", "Förhandsvisa miniatyr", "Vorschaubild prüfen")},
       {"Alt+Esc", T("Send Esc to the BBS", "Skicka Esc till BBS", "Esc an das Board senden")}},
      {{"Ctrl+Tab", T("Next call. Add Shift for previous", "Nästa samtal. Skift går bakåt",
                      "Nächster Tab. Mit Umschalt zurück")},
       {"Ctrl+Shift+Left",
        T("Move tab left. Right moves it right", "Flytta flik åt vänster eller höger",
          "Tab nach links oder rechts bewegen")},
       {"+  /  x", T("Open Boards or close a tab", "Öppna BBS:er eller stäng en flik",
                     "Boards öffnen oder Tab schließen")},
       {"Shift+PgUp", T("Scroll up. Shift+PgDn scrolls down", "Rulla upp. Skift+PgDn rullar ned",
                        "Hochscrollen. Umschalt+PgDn abwärts")},
       {"Ctrl+Shift+Home",
        T("Oldest retained line", "Äldsta sparade raden", "Älteste gespeicherte Zeile")},
       {"Ctrl+Shift+End",
        T("Return to live text", "Tillbaka till aktuell text", "Zurück zur Live-Anzeige")},
       {"Esc  Y", T("Recent calls", "Senaste samtal", "Letzte Verbindungen")},
       {"Esc  R", T("Reconnect", "Återanslut", "Erneut verbinden")},
       {"Esc  X", T("Copy screen text", "Kopiera text", "Bildschirmtext kopieren")}},
      {{"F7", T("Open Files from the desktop", "Öppna Filer från menyn", "Dateien im Menü öffnen")},
       {"1  2  3", "D64   /   D71   /   D81"},
       {"N", T("Choose a disk format", "Välj diskformat", "Diskettenformat wählen")},
       {"B",
        T("Browse or mount a disk", "Bläddra eller montera disk", "Disk öffnen oder einbinden")},
       {"U", T("Unmount the download disk", "Mata ut disken", "Disk auswerfen")},
       {"L", T("View a SEQ locally", "Visa en SEQ lokalt", "SEQ lokal anzeigen")},
       {"P", T("Post SEQ after choosing a speed", "Skicka SEQ efter val av hastighet",
               "SEQ mit gewähltem Tempo senden")},
       {"S", T("Save the screen as SEQ", "Spara skärmen som SEQ", "Bildschirm als SEQ speichern")},
       {"C", T("Test the Ultimate connection", "Testa Ultimate-anslutning",
               "Ultimate-Verbindung prüfen")}},
      {{"Backspace", T("Parent folder", "Överordnad mapp", "Übergeordneter Ordner")},
       {"Space", T("Tag files for a batch upload", "Markera flera filer för sändning",
                   "Dateien für Stapelversand wählen")},
       {"C", T("Create a folder", "Ny mapp", "Ordner erstellen")},
       {"R  /  D", T("Rename or delete", "Byt namn eller radera", "Umbenennen oder löschen")},
       {"I  /  L", T("Disk info or toggle a file lock", "Diskinfo eller växla fillås",
                     "Disk-Info oder Dateisperre umschalten")},
       {"X", T("Extract or insert a file", "Extrahera eller lägg till en fil",
               "Datei extrahieren oder einfügen")},
       {"V", T("Validate disk. Back it up first", "Validera disk. Säkerhetskopiera först",
               "Disk prüfen. Zuerst Sicherung erstellen")},
       {"F8", T("Run a file or a PRG inside a disk in VICE", "Kör fil eller PRG på disk i VICE",
                "Datei oder PRG im Image in VICE starten")},
       {"F9", T("Send a file or disk entry to C64", "Skicka fil från mapp eller disk till C64",
                "Datei aus Ordner oder Image an C64 senden")}},
      {{"Tab", T("Switch desktop pages", "Växla vy", "Ansicht wechseln")},
       {"PgUp  /  PgDn",
        T("Switch tool or settings categories", "Byt verktyg eller inställningsgrupp",
          "Werkzeug- oder Einstellungsgruppe wählen")},
       {"F2", T("Quick dial offline or disconnect", "Direktanslut eller koppla från",
                "Direktwahl oder trennen")},
       {"F4", T("File transfers", "Filöverföring", "Dateitransfer")},
       {"F5", T("Language, keyboard, CRT and devices", "Språk, tangentbord, CRT och enheter",
                "Sprache, Tastatur, CRT und Geräte")},
       {"F11", T("Updates and startup check", "Uppdateringar och startkontroll",
                 "Updates und Prüfung beim Start")},
       {"F8  O", T("Classic Options menu", "Klassiska alternativ", "Klassische Optionen")},
       {"K  /  M", T("Keyboard test / send macro in Tools", "Tangenttest / skicka makro i Verktyg",
                     "Tastaturtest / Makro in Tools")},
       {"Esc  ?", T("Show this guide", "Visa den här guiden", "Diese Hilfe anzeigen")}},
      {{"B",
        T("In Tools, open BBS Radio", "Öppna BBS Radio i Verktyg", "BBS Radio in Tools öffnen")},
       {"1-4  /  Enter",
        T("Choose a station, then play or stop", "Välj station, spela eller stoppa",
          "Sender wählen, starten oder stoppen")},
       {"5  /  O", T("Local music / Open module or SID", "Lokal musik / Öppna modul eller SID",
                     "Lokale Musik / Modul oder SID öffnen")},
       {"Left  /  Right", T("Adjust the radio volume", "Ändra radiovolymen", "Lautstärke regeln")},
       {"M  /  Esc", T("Mute or leave Radio playing", "Tysta eller lämna radion på",
                       "Stummschalten oder weiterspielen")},
       {"F5", T("Devices sets VICE and the C64 address", "Enheter för VICE och C64-adress",
                "Geräte für VICE und C64-Adresse")},
       {"F9", T("C64 link. F5 finds local Ultimates", "C64-länk. F5 hittar enheter på nätverket",
                "C64-Link. F5 sucht Geräte im LAN")},
       {"Left  /  Right",
        T("Drive A or B, load or run PRG", "Enhet A eller B, läs in eller kör PRG",
          "Laufwerk A oder B, PRG laden oder starten")},
       {"F9", T("Confirm sending on a trusted LAN", "Bekräfta på ett säkert lokalt nätverk",
                "Im vertrauten LAN bestätigen")}},
      {{"Left Alt", T("Commodore key", "Commodore-tangent", "Commodore-Taste")},
       {"Alt+Shift", T("Switch case", "Växla skiftläge", "Zeichensatz umschalten")},
       {"Ctrl+1 ... 8", T("Choose a C64 text color", "Välj textfärg", "C64-Textfarbe wählen")},
       {"Ctrl+9  /  0", T("Reverse on or off", "Invertering på eller av", "Invers ein oder aus")},
       {"Tab", "RUN / STOP"},
       {"Home  /  Shift+Home", "HOME   /   CLR"},
       {"Backspace  /  Del", "DEL   /   INST"},
       {"F1 ... F8",
        T("Send C64 function keys", "Skicka C64-funktionstangenter", "C64-Funktionstasten senden")},
       {"Ctrl+V", T("Paste from the clipboard", "Klistra in", "Aus Zwischenablage einfügen")}},
      {{"Ctrl+K", T("Find a command or setting", "Sök kommando eller inställning",
                    "Befehl oder Einstellung suchen")},
       {"Ctrl+G", T("Switch directory layout", "Växla mellan lista och galleri",
                    "Liste oder Galerie wählen")},
       {"F5", T("Files: play a module or open a SID", "Filer: spela en modul eller öppna SID",
                "Dateien: Modul spielen oder SID öffnen")},
       {"F6", T("Split view in the disk browser", "Delad vy i diskhanteringen",
                "Geteilte Ansicht im Diskettenbrowser")},
       {T("Drag  /  Space", "Dra  /  Mellanslag", "Ziehen / Leertaste"),
        T("Copy right. F7 swaps disks", "Kopiera åt höger. F7 byter plats",
          "Nach rechts kopieren. F7 tauscht Disks")},
       {"Enter", T("Save the disk as a new copy", "Spara disken som en ny kopia",
                   "Disk als neue Kopie speichern")},
       {T("Tools", "Verktyg", "Tools"),
        T("Record and replay up to 3 minutes", "Spela in och visa upp till 3 minuter",
          "Bis zu 3 Minuten Bildschirm aufnehmen")},
       {T("Sessions", "Sessioner", "Sitzungen"),
        T("Resume tabs and view transfers", "Återuppta flikar och se överföringar",
          "Tabs fortsetzen und Transfers ansehen")},
       {T("Devices", "Enheter", "Geräte"),
        T("Back up or restore the directory", "Kopiera eller återställ katalogen",
          "Verzeichnis sichern oder laden")}},
      {{"Ctrl+F",
        T("Search the current terminal tab", "Sök i terminalfliken", "Aktiven Tab durchsuchen")},
       {"F7  G", T("Open Scene Library", "Öppna scenbibliotek", "Scene-Bibliothek öffnen")},
       {"F2 / F3",
        T("Library favorite / file note", "Favorit / filanteckning", "Favorit / Dateinotiz")},
       {"Tab / F6",
        T("Filter library / choose folder", "Filtrera / välj mapp", "Filter / Ordner wählen")},
       {"M / Ctrl+A", T("Mark one / all in Disk Studio", "Markera en / alla i Disk Studio",
                        "Eine / alle markieren")},
       {"Space", T("Copy marked files as one edit", "Kopiera alla valda i ett steg",
                   "Markierte Dateien kopieren")},
       {"F2", T("Name the new disk copy", "Namnge diskkopian", "Disk-Kopie benennen")},
       {"PgUp / PgDn",
        T("Local radio track selection", "Låtval i lokal radio", "Lokalen Titel wechseln")},
       {"P / R", T("Pause / random local track", "Paus / slumpad låt", "Pause / Zufallstitel")}}};
  int page = 0;
  while (start(T("Signal help", "Signal-hjälp", "Signal-Hilfe"))) {
    char num[12];
    snprintf(num, sizeof num, "%d / %d", page + 1, PAGES);
    L(172, 134, titles[page], 22, BOLD, INK);
    right(784, 134, num, 15, CODE, MINT);
    for (int i = 0; i < ITEMS; i++) {
      HelpRow r = pages[page][i];
      int y = 184 + 35 * i;
      if (!(i % 2)) rect(163, y - 17, 634, 34, 4, BASE);
      label(174, y, r.key, 15, CODE, ACCENT, 188);
      label(374, y, r.text, measure(r.text, 16, UI) > 407 ? 14 : 16, UI, INK, 412);
    }
    buttons(T("On Mac, use Cmd for desktop shortcuts. Arrows change pages.",
              "På Mac används Cmd för menykommandon. Byt sida med piltangenter.",
              "Am Mac Cmd für Menübefehle verwenden. Pfeiltasten wechseln Seiten."),
            NULL, 0);
    button(FIRST, 458, 160, "<  PgUp", SUBTLE);
    button(FIRST + 1, 632, 178, "PgDn  >", SUBTLE);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK || id == SAVE) break;
    if (id == FIRST || k.sym == SDLK_PAGEUP || k.sym == SDLK_UP || k.sym == SDLK_LEFT)
      page = (page + PAGES - 1) % PAGES;
    if (id == FIRST + 1 || k.sym == SDLK_PAGEDOWN || k.sym == SDLK_DOWN || k.sym == SDLK_RIGHT)
      page = (page + 1) % PAGES;
    if (k.sym == SDLK_HOME) page = 0;
    if (k.sym == SDLK_END) page = PAGES - 1;
  }
}

/* The default stays cancel. Only Y or an explicit click approves a write. */
int signal_disk_prompt(const char *question, const char *info) {
  while (start(info ? T("Disk information", "Diskinformation", "Diskinformationen")
                    : T("Confirm file action", "Bekräfta filåtgärd", "Dateiaktion bestätigen"))) {
    label(174, 217, question, 18, BOLD, INK, 610);
    if (info) label(174, 277, info, 16, MONO, MINT, 610);
    buttons(NULL,
            info ? T("Y   Rename disk", "Y   Byt disknamn", "Y   Umbenennen")
                 : T("Y   Confirm", "Y   Bekräfta", "Y   Bestätigen"),
            !info);
    SDL_keysym k;
    int id = read_event(&k);
    if (id == GO_BACK || k.sym == SDLK_n || k.sym == SDLK_RETURN || k.sym == SDLK_KP_ENTER) break;
    if (id == SAVE || k.sym == SDLK_y) return 1;
  }
  return 0;
}
