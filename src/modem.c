#include <stdio.h>
#include <stdlib.h>
#include <SDL.h>
#include "version.h"
#include "sound.h"
#include "music.h"
#include "kernal.h"
#include "net.h"
#include "config.h"
#include "timer.h"
#include "gfx.h"
#include "modem.h"
#include "radio.h"
#include "signal_logo.h"
#include <string.h>

int modem_playing(const ModemPlayer *p) {
  /* Do not wait indefinitely if the audio device disappears. */
  return p->pcm && timer_get_ticks() - p->started < p->duration + 1000 &&
         (p->mixer ? music_sfx_playing() : sound_is_playing());
}

void modem_stop(ModemPlayer *p) {
  if (!p->pcm) return;
  /* Both backends borrow the PCM. Detach it from the audio thread first. */
  if (p->mixer)
    music_free_sfx(p->slot);
  else if (p->slot >= 0)
    sound_unregister_buffer(p->slot);
  radio_duck(0);
  free(p->pcm);
  p->pcm = NULL;
}

int modem_start(ModemPlayer *p, const char *number, enum ModemTrack track) {
  modem_stop(p);
  p->duration = modem_duration(track);
  const unsigned bytes = p->duration * MODEM_RATE / 1000 * sizeof *p->pcm;
  if (!cfg_sound || !(p->pcm = modem_render(number, track))) return 0;
  radio_duck(1);
  p->slot = music_load_sfx_raw(p->pcm, bytes);
  p->mixer = p->slot >= 0;
  if (p->mixer) {
    music_play_sfx(p->slot);
  } else {
    p->slot = sound_register_buffer((Uint8 *)p->pcm, bytes);
    if (p->slot >= 0) sound_start_sample(p->slot);
  }
  p->started = timer_get_ticks();
  if (p->slot >= 0 && modem_playing(p)) return 1;
  modem_stop(p);
  return 0;
}

/* Keep the cursor and window responsive, including between commands. */
static int pause_dial(unsigned ms) {
  unsigned start = timer_get_ticks();
  do {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_VIDEORESIZE) gfx_handle_resize(ev.resize.w, ev.resize.h);
      if (ev.type == SDL_VIDEOEXPOSE) gfx_force_redraw();
      if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) return 1;
    }
    gfx_vbl();
    timer_delay(10);
  } while (timer_get_ticks() - start < ms);
  return 0;
}

static int type_command(const char *text, int delay) {
  while (*text) {
    ffd2((unsigned char)*text++);
    if (pause_dial(delay + timer_get_ticks() % 37)) return 1;
  }
  ffd2(13);
  gfx_vbl();
  return 0;
}

/* The PETSCII lower/upper font displays ASCII lowercase as capitals. */
static int initialize(const char *command) {
  ffd2(5);
  if (type_command(command, 38) || pause_dial(175)) return 1;
  ffd2(0x1e);
  print("ok\r");
  return pause_dial(200);
}

static void dial_line(int x, int y, int color, const char *s) {
  gfx_setcursxy(x, y);
  gfx_fgcolor(color);
  print_ascii((const unsigned char *)s);
}

/* Draw in the native character plane. The shaded blocks, dial tones and
 * training phases are local effects, never an assertion of carrier. */
static void dial_panel(const ModemPlayer *p, const char *status, const char *hint) {
  int x = gfx_cursx, y = gfx_cursy, fg = gfx_get_fgcolor();
  unsigned ms = p ? timer_get_ticks() - p->started : 0;
  int peak = 0, base = (cfg_columns - 40) / 2;
  if (p) {
    status = ms < MODEM_DIAL     ? "DIAL TONE"
             : ms < MODEM_RING   ? "DTMF"
             : ms < MODEM_ANSWER ? "RINGBACK"
             : ms < MODEM_MENU   ? "ANSWER TONE"
             : ms < MODEM_PROBE  ? "V.8 MENU"
             : ms < MODEM_TRAIN  ? "LINE PROBE"
                                 : "TRAINING";
    if (ms < p->duration) {
      unsigned end = ms * MODEM_RATE / 1000;
      for (unsigned i = end > 800 ? end - 800 : 0; i < end; i++)
        if (abs(p->pcm[i]) > peak) peak = abs(p->pcm[i]);
    }
  }
  char line[48];
  snprintf(line, sizeof line, "%-14.14s", status);
  dial_line(base + 2, 20, COLOR_LTGREEN, line);
  for (int i = 0; i < 20; i++) {
    int lit = peak > i * 1150;
    gfx_fgcolor(!lit ? COLOR_DKGRAY : i < 12 ? COLOR_CYAN : i < 17 ? COLOR_LTGREEN : COLOR_YELLOW);
    gfx_setcursxy(base + 17 + i, 20);
    gfx_draw_char(lit ? 160 : 102);
  }
  snprintf(line, sizeof line, "%-36.36s", hint);
  dial_line(base + 2, 22, COLOR_LTGRAY, line);
  gfx_setcursxy(x, y);
  gfx_fgcolor(fg);
}
static void dial_screen(const char *host, int port) {
  int base = (cfg_columns - 40) / 2;
  static const int colors[] = {COLOR_WHITE, COLOR_LTGRAY, COLOR_CYAN, COLOR_LTBLUE,
                               COLOR_BLUE,  COLOR_PURPLE, COLOR_LTRED};
  gfx_setfont(1);
  gfx_bgcolor(COLOR_BLACK);
  ffd2(147);
  ffd2(0x92);
  for (int shadow = 1; shadow >= 0; shadow--)
    for (int row = 0; row < 7; row++) {
      gfx_fgcolor(shadow ? COLOR_DKGRAY : colors[row]);
      for (int c = 0; c < 6; c++)
        for (int col = 0; col < 5; col++)
          if (signal_letters[c][row] & (16 >> col)) {
            gfx_setcursxy(base + 2 + c * 6 + col + shadow, 1 + row + shadow);
            gfx_draw_char(shadow ? 102 : 160);
          }
    }
  char text[96];
  snprintf(text, sizeof text, " TERMINAL V" CGTERM_VERSION_LABEL " %-7.7s %dx%d ",
           profile_encoding(cfg_display), cfg_columns, cfg_rows);
  rvson = 1;
  dial_line(base + 2, 9, COLOR_CYAN, text);
  rvson = 0;
  char portstr[12];
  snprintf(portstr, sizeof portstr, ":%d", port);
  int limit = cfg_columns - 4 - (int)strlen(portstr);
  int trim = (int)strlen(host) > limit;
  snprintf(text, sizeof text, "%.*s%s%s", limit - (trim ? 3 : 0), host, trim ? "..." : "", portstr);
  dial_line(2, 11, COLOR_LTGRAY, text);
  gfx_setcursxy(0, 13);
  dial_panel(NULL, "INITIALIZING", "ESC  Cancel call");
}

int modem_connect(const char *host, int port, void (*status)(int, char *)) {
  if (!cfg_modem) return net_connect(host, port, status);

  int font = gfx_get_font();
  int color = gfx_get_fgcolor();
  unsigned char reverse = rvson;
  char number[MODEM_DIGITS + 1], command[24];
  ModemPlayer player = {0};
  int failed = 1;

  modem_phone(host, port, number);
  snprintf(command, sizeof command, "atdt%s", number);
  dial_screen(host, port);
  if (pause_dial(250) || initialize("atz") || initialize("ate1v1m1x4")) goto finish;
  ffd2(5);
  dial_panel(NULL, "COMMAND MODE", "ESC  Cancel call");
  if (type_command(command, 67)) goto finish;

  /* Esc during typing cancels. Once ATDT has been submitted, Esc only
   * skips the sound. Opening TCP after playback protects BBS login timers. */
  if (modem_start(&player, number, HANDSHAKE)) {
    while (modem_playing(&player)) {
      dial_panel(&player, NULL, "ESC  Skip modem audio");
      if (pause_dial(40)) break;
    }
    modem_stop(&player);
  }
  dial_panel(NULL, "CONNECTING", "Opening network connection...");
  gfx_vbl();
  failed = net_connect(host, port, status) != 0;
finish:
  dial_panel(NULL, failed ? "NO CARRIER" : "ONLINE", "");
  ffd2(failed ? 0x1c : 0x1e);
  print(failed ? "\rno carrier\r" : "\rconnect\r");
  pause_dial(failed ? 900 : 200);
  gfx_setfont(font);
  gfx_fgcolor(color);
  ffd2(147);
  rvson = reverse;
  gfx_vbl();
  return failed;
}
