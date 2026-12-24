/* Exercise the real SDL shell and input queue, offline with the dummy driver. */
#include <assert.h>
#ifndef WINDOWS
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#endif
#include "../src/orbit.c"
#include "ansi.h"
#include "sound.h"
#include "music.h"
#include "library.h"
#include "releases.h"
#include "diskimage.h"
#include "disk_studio.h"
#include "fileselector.h"
extern FileSelector *fsel;
int sendcrlf;
static void key(SDLKey code, int unicode) {
  SDL_Event ev;
  memset(&ev, 0, sizeof(ev));
  ev.type = SDL_KEYDOWN;
  ev.key.keysym.sym = code;
  ev.key.keysym.unicode = unicode;
  assert(SDL_PushEvent(&ev) == 0);
}
/* Documentation pictures. CGTERM_SHOT_DIR names an existing folder and gets
 * one PNG per docs/signal-*.png. A positional path still saves its own view. */
static const char *shot_dir;
static void shot(const char *name) {
  char path[640];
  if (!shot_dir) return;
  assert(snprintf(path, sizeof path, "%s/%s.png", shot_dir, name) < (int)sizeof path);
  assert(!gfx_save_screenshot(path));
}
static void picture(int argc, char **argv, int n, const char *name) {
  if (argc > n) assert(!gfx_save_screenshot(argv[n]));
  shot(name);
}
static void click_at(int x, int y) {
  SDL_Event ev;
  SDL_Surface *screen = SDL_GetVideoSurface();
  memset(&ev, 0, sizeof(ev));
  ev.type = SDL_MOUSEBUTTONDOWN;
  ev.button.button = SDL_BUTTON_LEFT;
  ev.button.x = x * screen->w / 960;
  ev.button.y = y * screen->h / 672;
  assert(SDL_PushEvent(&ev) == 0);
}
#ifndef WINDOWS
static unsigned char seq[] = {147, 5, 'A', 13, 0, 'B', 0xff};
static SDL_keysym enter = {.sym = SDLK_RETURN};
static SDL_keysym down = {.sym = SDLK_DOWN};

static void form_click(int x, int y) {
  SDL_Event ev = {0};
  ev.type = SDL_MOUSEBUTTONDOWN;
  ev.button.button = SDL_BUTTON_LEFT;
  ev.button.x = x * menu_composite->w / 960;
  ev.button.y = gfx_terminal_top() + y * menu_composite->h / 672;
  assert(workspace_event(&ev));
}
static void studio_pointer(Uint8 type, int x, int y) {
  SDL_Event ev = {0};
  SDL_Surface *screen = SDL_GetVideoSurface();
  ev.type = type;
  if (type == SDL_MOUSEMOTION) {
    ev.motion.state = SDL_BUTTON_LMASK;
    ev.motion.x = x * screen->w / 960;
    ev.motion.y = y * screen->h / 672;
  } else {
    ev.button.button = SDL_BUTTON_LEFT;
    ev.button.x = x * screen->w / 960;
    ev.button.y = y * screen->h / 672;
  }
  assert(SDL_PushEvent(&ev) == 0);
}

static void split_browser_checks(const char *folder) {
  SDL_keysym parent = {.sym = SDLK_BACKSPACE};
  ui_selectdirkey(&parent);
  assert(fsel && fsel->images_first && !strcmp(fsel->path, folder) && !fsel->current);
  char other[512], output[512], name[24];
  unsigned char raw[16];
  snprintf(other, sizeof other, "%s/AA folder/Demo.d71", folder);
  DiskImage *di = di_create_image(other, 349696);
  di_rawname_from_name(raw, "DEMO DISK");
  assert(di && !di_format(di, raw, (unsigned char *)"DM"));
  for (int i = 0; i < 11; ++i) {
    snprintf(name, sizeof name, "PART %02d", i);
    di_rawname_from_name(raw, name);
    ImageFile *out = di_open(di, raw, T_USR, "wb");
    assert(out && di_write(out, seq, sizeof seq) == sizeof seq && !di_close(out));
  }
  assert(!di_free_image(di));
  /* Open from the folder. Filter the destination alone, scroll its list,
   * swap, then copy its last file back to a new D64 in the original folder. */
  key(SDLK_a, 'a');
  key(SDLK_a, 'a');
  key(SDLK_RETURN, 13);
  key(SDLK_RETURN, 13);
  key(SDLK_TAB, 0);
  key(SDLK_END, 0);
  key(SDLK_F7, 0);
  click_at(373, 602);
  key(SDLK_F7, 0); /* cannot change directions with a pending edit */
  key(SDLK_F6, 0);
  key(SDLK_ESCAPE, 0); /* keep editing */
  click_at(754, 602);
  form_click(303, 626);
  snprintf(output, sizeof output, "%s/01 Night Shift-copy.d64", folder);
  di = di_load_image(output);
  int type;
  assert(di && !di_entry_info(di, raw, &type, NULL, NULL, NULL) && type == T_USR);
  assert(!di_free_image(di));
  assert(fsel && !strcmp(fsel->path, folder) &&
         !strcmp(dir_find(fsel->dir, fsel->offset + fsel->current)->name, "01 Night Shift-copy.d64"));
  snprintf(output, sizeof output, "%s/01 Night Shift.d64", folder);
  di = di_load_image(output);
  assert(di && di_entry_info(di, raw, NULL, NULL, NULL, NULL) == 62 && !di_free_image(di));
  /* Re-enter and leave without losing the browser selection. */
  int before = fsel->current;
  SDL_Event ev = {0};
  ev.type = SDL_KEYDOWN;
  ev.key.keysym.sym = SDLK_F6;
  key(SDLK_F6, 0);
  assert(signal_menu_event(&ev) && fsel->current == before);
  /* More staged entries than the undo limit must not unlock navigation. */
  DiskStudio split = {0};
  char nested[256];
  assert(snprintf(nested, sizeof nested, "%s/AA folder", folder) < (int)sizeof nested);
  assert(studio_image(&split, 0, nested, "Demo.d71"));
  assert(!studio_image(&split, 1, nested, "Demo.d71"));
  assert(studio_image(&split, 1, folder, "ZZ.d81"));
  for (int i = 0; i < 10; ++i) {
    split.pane[0].selected = i;
    assert(studio_copy(&split) == STUDIO_ADDED);
  }
  assert(!studio_folder(&split, 1, folder) && !studio_swap(&split));
  for (int i = 0; i < STUDIO_UNDO_DEPTH; ++i)
    assert(studio_undo(&split));
  assert(split.additions == 2 && !studio_undo(&split) && !studio_swap(&split));
  studio_close(&split);
  puts("Split browser: folder entry, independent paths, scrolling, swap, D71 to D64, discard guard and "
       "bounded undo passed");
}

static void member_checks(int argc, char **argv) {
  /* A regular directory, data file and several disk formats. Track
   * selection by row in the real browser, including its click handlers. */
  char folder[256], image[512], script[512], log[512], expected[1024], actual[1024];
  snprintf(folder, sizeof folder, "%s/Media", cfg_homedir);
  assert(!mkdir(folder, 0700));
  snprintf(image, sizeof image, "%s/AA folder", folder);
  assert(!mkdir(image, 0700));
  const char *names[] = {"aa.txt", "ZZ.d81", "other.G64", "music.adf"};
  for (int i = 0; i < 4; i++) {
    snprintf(image, sizeof image, "%s/%s", folder, names[i]);
    FILE *f = fopen(image, "wb");
    assert(f && !fclose(f));
  }
  snprintf(script, sizeof script, "%s/x64sc", folder);
  FILE *fp = fopen(script, "w");
  assert(fp && fputs("#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$0.args\"\n", fp) >= 0);
  assert(!fclose(fp) && !chmod(script, 0700));
  snprintf(cfg_vice, sizeof cfg_vice, "%s", script);
  snprintf(log, sizeof log, "%s/x64sc.args", folder);
  snprintf(image, sizeof image, "%s/01 Night Shift.d64", folder);
  DiskImage *di = di_create_image(image, 174848);
  unsigned char raw[16];
  di_rawname_from_name(raw, "NIGHT SHIFT");
  assert(di && !di_format(di, raw, (unsigned char *)"NS"));
  const char *members[] = {"INTRO", "RUN ME", "TUNE.SID", "READ ME", "DISK TWO"};
  for (int i = 0; i < 5; i++) {
    di_rawname_from_name(raw, (char *)members[i]);
    ImageFile *out = di_open(di, raw, i == 3 ? T_SEQ : T_PRG, "wb");
    assert(out && di_write(out, seq, sizeof seq) == sizeof seq && !di_close(out));
  }
  assert(!di_free_image(di));
  char second[512], exported[512];
  snprintf(second, sizeof second, "%s/ZZ.d81", folder);
  snprintf(exported, sizeof exported, "%s/ZZ-copy.d81", folder);
  di = di_create_image(second, 819200);
  di_rawname_from_name(raw, "TARGET");
  assert(di && !di_format(di, raw, (unsigned char *)"NS") && !di_free_image(di));
  snprintf(cfg_dldir, 256, "%s", folder);
  key(SDLK_F7, 0);
  key(SDLK_b, 'b');
  orbit_show();
  assert(kbd_focus == FOCUS_SELECTDIR && fsel && !fsel->current);
  DirEntry *e = fsel->dir->firstentry;
  const char *sorted[] = {"01 Night Shift.d64", "music.adf", "other.G64", "ZZ.d81"};
  for (int i = 0; i < 4; i++, e = e->next) {
    assert(e && !strcmp(e->name, sorted[i]) && e->next && e->next->prev == e);
  }
  assert(e && e->pseudo);
  if (argc > 11 || shot_dir) {
    gfx_vbl();
    picture(argc, argv, 11, "signal-split-browser");
    shot("signal-images");
  }
  ui_selectdirkey(&enter);
  assert(fsel && fsel->dir->blocksfree >= 0);
  form_click(190, 265);
  assert(fsel->current == 3);
  if (argc > 12 || shot_dir) {
    gfx_vbl();
    picture(argc, argv, 12, "signal-member");
  }
  key(SDLK_ESCAPE, 0);
  form_click(714, 488);
  assert(access(log, F_OK) && fsel->current == 3);
  key(SDLK_ESCAPE, 0);
  form_click(809, 488);
  assert(fsel->current == 3 && !strcmp(fsel->path, image));
  SDL_Event ev = {0};
  ev.type = SDL_KEYDOWN;
  ev.key.keysym.sym = SDLK_F8;
  key(SDLK_RETURN, 13);
  assert(signal_menu_event(&ev));
  for (int i = 0; i < 150 && access(log, F_OK); i++)
    SDL_Delay(10);
  SDL_Delay(20);
  vice_poll();
  fp = fopen(log, "rb");
  assert(fp);
  size_t n = fread(actual, 1, sizeof actual - 1, fp);
  actual[n] = 0;
  fclose(fp);
  snprintf(expected, sizeof expected, "-attach8ro\n-autostart\n%s:run me\n", image);
  assert(!strcmp(expected, actual));
  di_rawname_from_name(raw, "*");
  assert(!vice_start_member(image, raw));
  ev.key.keysym.sym = SDLK_F9;
  key(SDLK_ESCAPE, 0);
  assert(signal_menu_event(&ev));
  assert(fsel->current == 3 && kbd_focus == FOCUS_SELECTDIR);
  ev.key.keysym.sym = SDLK_F6;
  key(SDLK_RETURN, 13);
  key(SDLK_SPACE, 32);
  key(SDLK_ESCAPE, 0);
  key(SDLK_d, 'd'); /* confirm discard */
  assert(signal_menu_event(&ev) && access(exported, F_OK));
  key(SDLK_RETURN, 13);
  click_at(115, 191);
  studio_pointer(SDL_MOUSEMOTION, 654, 107);
  studio_pointer(SDL_MOUSEBUTTONUP, 654, 107); /* destination header */
  click_at(140, 351);
  studio_pointer(SDL_MOUSEMOTION, 654, 107);
  key(SDLK_ESCAPE, 0);
  studio_pointer(SDL_MOUSEBUTTONUP, 654, 107);
  click_at(140, 351);
  SDL_Event lost = {0};
  lost.type = SDL_ACTIVEEVENT;
  lost.active.state = SDL_APPINPUTFOCUS;
  assert(SDL_PushEvent(&lost) == 0);
  studio_pointer(SDL_MOUSEBUTTONUP, 654, 107);
  click_at(155, 311);
  key(SDLK_DOWN, 0); /* moving the cursor must not change the dragged file */
  studio_pointer(SDL_MOUSEMOTION, 667, 318);
  studio_pointer(SDL_MOUSEBUTTONUP, 667, 318); /* destination body */
  click_at(140, 351);
  studio_pointer(SDL_MOUSEMOTION, 630, 333);
  studio_pointer(SDL_MOUSEBUTTONUP, 630, 530); /* outside */
  click_at(155, 231);
  studio_pointer(SDL_MOUSEBUTTONUP, 155, 231);
  key(SDLK_SPACE, 32);
  key(SDLK_DOWN, 0);
  key(SDLK_SPACE, 32);
  key(SDLK_BACKSPACE, 0);
  key(SDLK_UP, 0);
  key(SDLK_SPACE, 32); /* duplicate must not destroy the first addition */
  key(SDLK_RETURN, 13);
  assert(signal_menu_event(&ev) && fsel->current == 3);
  di_rawname_from_name(raw, "RUN ME");
  di = di_load_image(second);
  assert(di && di_entry_info(di, raw, NULL, NULL, NULL, NULL) == 62 && !di_free_image(di));
  di = di_load_image(exported);
  di_rawname_from_name(raw, "INTRO");
  assert(di && !di_entry_info(di, raw, NULL, NULL, NULL, NULL));
  di_rawname_from_name(raw, "READ ME");
  int type;
  assert(!di_entry_info(di, raw, &type, NULL, NULL, NULL) && type == T_SEQ);
  di_rawname_from_name(raw, "DISK TWO");
  assert(di_entry_info(di, raw, NULL, NULL, NULL, NULL) == 62);
  di_rawname_from_name(raw, "TUNE.SID");
  assert(di && di_entry_info(di, raw, NULL, NULL, NULL, NULL) == 62);
  di_rawname_from_name(raw, "RUN ME");
  assert(di && !di_entry_info(di, raw, NULL, NULL, NULL, NULL));
  ImageFile *verify = di_open_exact(di, raw);
  unsigned char buffer[32];
  assert(verify && di_read(verify, buffer, sizeof buffer) == sizeof seq &&
         !memcmp(buffer, seq, sizeof seq));
  assert(!di_close(verify) && !di_free_image(di));
  di = di_working_copy(second);
  assert(di && !di_export_new(di, exported) && !di_free_image(di));
  puts("Disk Studio: D64 to D81, drag, header drop, cancel, focus loss, undo and duplicate passed");
  char player[512], tune[512];
  snprintf(player, sizeof player, "%s/vsid", folder);
  assert(!link(script, player));
  snprintf(tune, sizeof tune, "%s/Local tune.sid", folder);
  fp = fopen(tune, "wb");
  assert(fp && fputs("PSID", fp) >= 0 && !fclose(fp));
  assert(!vice_start_sid(folder, "../bad.sid"));
  click_at(412, 598); /* Open music file */
  key(SDLK_s, 's');
  key(SDLK_i, 'i');
  key(SDLK_d, 'd');
  key(SDLK_RETURN, 13);
  key(SDLK_ESCAPE, 0);
  signal_radio();
  assert(fsel->current == 3 && !strcmp(fsel->path, image) && !*signal_track());
  snprintf(log, sizeof log, "%s/vsid.args", folder);
  for (int i = 0; i < 150 && access(log, F_OK); ++i)
    SDL_Delay(10);
  SDL_Delay(20);
  vice_poll();
  fp = fopen(log, "rb");
  assert(fp && fgets(actual, sizeof actual, fp));
  fclose(fp);
  snprintf(expected, sizeof expected, "%s\n", tune);
  assert(!strcmp(expected, actual));
  cfg_vice[0] = 0;
  split_browser_checks(folder);
  SDL_keysym escape = {.sym = SDLK_ESCAPE};
  ui_selectdirkey(&escape);
  snprintf(cfg_dldir, 256, "%s", cfg_homedir);
  puts("Disk browser: images first, VICE receives the selected member, F9 and cancel preserve focus");
}

static void files_check(int argc, char **argv) {
  const int sizes[] = {174848, 349696, 819200};
  const char *extensions[] = {".d64", ".d71", ".d81"};
  char path[512];
  snprintf(cfg_dldir, 256, "%s", cfg_homedir);
  snprintf(path, sizeof path, "%s/newdisk.d64.tmp", cfg_homedir);
  FILE *reserved = fopen(path, "wb");
  assert(reserved && fputs("reserved", reserved) >= 0 && !fclose(reserved));
  for (int i = 0; i < 3; i++) {
    key(SDLK_F7, 0);
    if (i == 1)
      click_at(750, 289);
    else
      key(SDLK_1 + i, 0);
    orbit_show();
    assert(tab == FILES && kbd_focus == FOCUS_INPUTCALL);
    if (i == 0)
      form_click(710, 422);
    else
      ui_inputkey(&enter);
    assert(kbd_focus == FOCUS_SELECTDIR);
    if (i == 0) {
      form_click(220, 180);
      assert(fsel->current == 1);
      form_click(220, 140);
      assert(fsel->current == 0);
    }
    ui_selectdirkey(&enter);
    assert(kbd_focus == FOCUS_INPUTCALL);
    ui_inputkey(&enter);
    assert(kbd_focus == FOCUS_REQUESTER);
    snprintf(path, sizeof path, "%s/newdisk%s", cfg_homedir, extensions[i]);
    assert(!strcmp(path, cfg_dldir));
    DiskImage *di = di_load_image(path);
    assert(di && (int)di->type == D64 + i && di->size == sizes[i] && di->blocksfree > 0);
    unsigned char raw[16];
    di_rawname_from_name(raw, "SCREEN");
    ImageFile *out = di_open(di, raw, T_SEQ, "wb");
    assert(out && di_write(out, seq, sizeof seq) == sizeof seq);
    assert(!di_close(out));
    assert(!di_free_image(di));
    ui_requestkey(&enter);
  }
  snprintf(path, sizeof path, "%s/newdisk.d64.tmp", cfg_homedir);
  reserved = fopen(path, "rb");
  assert(reserved && fgetc(reserved) == 'r' && !fclose(reserved));
  /* Recreating the mounted D81 must not replace its SEQ when declined. */
  key(SDLK_F7, 0);
  key(SDLK_3, '3');
  orbit_show();
  ui_inputkey(&enter);
  ui_selectdirkey(&enter);
  key(SDLK_n, 'n');
  ui_inputkey(&enter);
  assert(kbd_focus == FOCUS_REQUESTER);
  ui_requestkey(&enter);
  key(SDLK_F7, 0);
  key(SDLK_b, 'b');
  orbit_show();
  assert(kbd_focus == FOCUS_SELECTDIR && fsel && fsel->dir->blocksfree >= 0);
  assert(fsel->filesperpage == 10 && !fsel->numtagged);
  assert(fsel->dir->tracks == 80 && fsel->dir->sectors[79] == 40);
  DirEntry *entry = dir_find(fsel->dir, 2);
  assert(entry && entry->track > 0 && entry->track <= 80 && entry->sector < 40 &&
         fsel->dir->allocated[entry->track - 1][entry->sector]);
  form_click(420, 36);
  assert(!strcmp(fsel->path, cfg_homedir) && fsel->dir->blocksfree < 0);
  form_click(570, 36);
  assert(fsel->dir->tracks == 80 && fsel->dir->blocksfree >= 0);
  /* Mouse actions use the same keyboard handlers. Neither return nor
   * escape can approve a destructive disk action. */
  key(SDLK_ESCAPE, 0);
  form_click(90, 562);
  assert(kbd_focus == FOCUS_SELECTDIR);
  form_click(200, 225);
  assert(fsel->current == 2);
  form_click(335, 562);
  assert(kbd_focus == FOCUS_INPUTCALL);
  form_click(187, 420);
  assert(kbd_focus == FOCUS_SELECTDIR && fsel->current == 2);
  key(SDLK_RETURN, 13);
  form_click(740, 562);
  assert(kbd_focus == FOCUS_SELECTDIR && fsel->numentries == 3);
  form_click(200, 141);
  assert(fsel->current == 0);
  if (argc > 9 || shot_dir) {
    gfx_vbl();
    picture(argc, argv, 9, "signal-browser");
  }
  ui_selectdirkey(&enter);
  assert(!fsel && path_is_disk_image(cfg_dldir));
  key(SDLK_F7, 0);
  key(SDLK_u, 'u');
  orbit_show();
  assert(!strcmp(cfg_dldir, cfg_homedir));
  ui_requestkey(&enter);
  snprintf(cfg_seqdir, 256, "%s", cfg_homedir);
  key(SDLK_F7, 0);
  key(SDLK_s, 's');
  orbit_show();
  assert(kbd_focus == FOCUS_SELECTDIR);
  ui_selectdirkey(&enter);
  assert(!fsel && kbd_focus == FOCUS_INPUTCALL);
  ui_inputkey(&enter);
  snprintf(path, sizeof path, "%s/screen.seq", cfg_homedir);
  FILE *saved = fopen(path, "rb");
  assert(saved && fgetc(saved) != EOF && !fclose(saved));
  snprintf(path, sizeof path, "%s/sample.seq", cfg_homedir);
  FILE *fp = fopen(path, "wb");
  assert(fp && fwrite(seq, 1, sizeof seq, fp) == sizeof seq && !fclose(fp));
  key(SDLK_F7, 0);
  key(SDLK_p, 'p');
  orbit_show();
  assert(kbd_focus == FOCUS_REQUESTER && !net_connected());
  ui_requestkey(&enter);
  key(SDLK_F7, 0);
  key(SDLK_b, 'b');
  orbit_show();
  assert(fsel && kbd_focus == FOCUS_SELECTDIR);
  key(SDLK_ESCAPE, 0);
  assert(!kbd_getkey() && !fsel && back_pending);
  key(SDLK_F12, 0);
  orbit_back_tick();
  assert(!back_pending && tab == FILES && kbd_focus == FOCUS_TERM);
  puts("Signal: created and reopened D64, D71 and D81, prevented offline posting");
}

static void check_seq(int post, int local, int cancel) {
  snprintf(cfg_xferdir, 256, "%s%s", cfg_homedir, local ? "" : "/newdisk.d81");
  key(SDLK_F7, 0);
  key(post ? SDLK_p : SDLK_l, post ? 'p' : 'l');
  orbit_show();
  assert(kbd_focus == FOCUS_SELECTDIR && fsel);
  int i = 0;
  while (i < fsel->numentries) {
    DirEntry *de = dir_find(fsel->dir, i);
    if (!de->pseudo && (!local || !strcmp(de->name, "sample.seq"))) break;
    ui_selectdirkey(&down);
    i++;
  }
  assert(i < fsel->numentries);
  if (post) {
    key(SDLK_RETURN, 13);
    if (cancel) key(SDLK_ESCAPE, 0);
  }
  ui_selectdirkey(&enter);
  assert(kbd_focus == FOCUS_TERM);
  if (!post) {
    for (size_t j = 0; j < sizeof seq; j++)
      assert(kbd_getkey() == seq[j] + 256);
    assert(!kbd_getkey());
  }
}
/* SDL mode changes can enqueue expose, mouse and focus notifications. */
static void drain_window_events(void) {
  SDL_Event ev;
  while (SDL_PollEvent(&ev)) {
    assert(ev.type != SDL_KEYDOWN && ev.type != SDL_MOUSEBUTTONDOWN && ev.type != SDL_QUIT);
  }
}

static void modified(SDLKey code, SDLMod mod) {
  SDL_Event ev = {0};
  ev.type = SDL_KEYDOWN;
  ev.key.keysym.sym = code;
  ev.key.keysym.mod = mod;
  assert(!SDL_PushEvent(&ev));
}

static int local_listener(int *port) {
  struct sockaddr_in addr = {0};
  socklen_t len = sizeof addr;
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(fd >= 0 && !bind(fd, (struct sockaddr *)&addr, len));
  assert(!getsockname(fd, (struct sockaddr *)&addr, &len));
  assert(!listen(fd, 4));
  *port = ntohs(addr.sin_port);
  return fd;
}

static void terminal_click(int x, int y) {
  click_at(x, gfx_terminal_top() ? (y >= 642 ? y - 642 : y + 30) : y);
}
static void release_tab(int x) {
  SDL_Event ev = {0};
  ev.type = SDL_MOUSEBUTTONUP;
  ev.button.button = SDL_BUTTON_LEFT;
  ev.button.x = x * SDL_GetVideoSurface()->w / 960;
  ev.button.y = 5;
  assert(!SDL_PushEvent(&ev));
}
static void test_tabs(int first_peer, int argc, char **argv) {
  int port, first_port = cfg_port;
  int listener = local_listener(&port);
  unsigned char data[8];
  assert(net_connected() && tabs_count() == 1 && cfg_termmode);
  free(cfg_bookmark_host[0]);
  cfg_bookmark_host[0] = strdup("127.0.0.1");
  cfg_bookmark_port[0] = port;
  cfg_bookmark_termmode[0] = 0;
  switch_tab(DIRECTORY);
  filter();
  assert(board_at(selected).port == first_port);
  select_row(0);
  Board second = board_at(selected);
  assert(second.port == port);
  key(SDLK_RETURN, 0);
  key(SDLK_ESCAPE, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(tabs_count() == 1 && cfg_port == first_port);
  if (argc > 5 || shot_dir) {
    SDL_Surface *surface = SDL_GetVideoSurface();
    assert(draw());
    picture(argc, argv, 13, "signal-connected");
    SDL_Surface *back = SDL_DisplayFormat(surface);
    assert(back && !SDL_SetAlpha(back, SDL_SRCALPHA, 72));
    assert(draw_call(back, &second, NEW_TAB));
    picture(argc, argv, 5, "signal-choose");
    SDL_FreeSurface(back);
    gfx_set_offset(gfx_offset);
    gfx_status_refresh();
    gfx_vbl();
  }

  /* Leave ANSI and Telnet sequences half received before switching widths. */
  ansi_out(27);
  ansi_out('[');
  assert(send(first_peer, "A\xff", 2, 0) == 2);
  int received = -1;
  for (int i = 0; i < 150 && received == -1; ++i) {
    SDL_Delay(2);
    received = net_receive();
  }
  assert(received == 'A' && net_receive() == -1);
  int x = gfx_cursx, y = gfx_cursy;
  unsigned char sample[2000];
  gfx_cursor_show(0);
  memcpy(sample, gfx_0400, sizeof sample);
  key(SDLK_RETURN, 0);
  key(SDLK_RETURN, 0);
  orbit_show();
  assert(net_connected() && cfg_port == port && !cfg_termmode && cfg_columns == 40);
  assert(tabs_count() == 2 && tabs_current() == 1);
  cfg_recovery = 1;
  assert(tabs_checkpoint());
  tabs_recovery_init();
  int ids[MAX_BOARD_TABS];
  assert(tabs_previous(ids) >= 1);
  assert(cfg_bookmark_port[ids[0]] == first_port);
  cfg_recovery = 0;
  assert(tabs_checkpoint() && !tabs_previous(ids));
  int peer = accept(listener, NULL, NULL);
  struct timeval limit = {2, 0};
  assert(peer >= 0 && !setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit));
  if (getenv("CGTERM_LIVE_RADIO")) {
    int was_enabled = cfg_sound;
    cfg_sound = 0;
    drain_window_events();
    terminal_click(745, 621);
    click_at(670, 603);
    key(SDLK_ESCAPE, 0);
    assert(!kbd_getkey());
    for (int i = 0; i < 160 && !radio_info().peak; ++i)
      SDL_Delay(100);
    assert(radio_info().state == RADIO_LIVE && radio_info().peak && !cfg_sound);
    assert(net_connected() && tabs_count() == 2 && cfg_port == port);
    radio_stop();
    cfg_sound = was_enabled;
    puts("Signal: Play radio from muted launch produced audio with two active board sessions");
  }
  assert(send(first_peer, "\xffX", 2, 0) == 2);
  for (int i = 0; i < 150 && tabs_activity(0) == 0; ++i) {
    SDL_Delay(2);
    tabs_poll();
  }
  assert(tabs_activity(0) == 1);
  assert(tabs_platform(0) == PLATFORM_PC && tabs_platform(1) == PLATFORM_C64);
  assert(net_receive() == -1);
  net_send('B');
  assert(recv(peer, data, 1, 0) == 1 && data[0] == 'B');
  assert(recv(first_peer, data, 1, MSG_DONTWAIT) < 0);
  gfx_scrollup();
  gfx_setcursxy(2, 2);
  ffd2(18);
  ffd2('M');
  gfx_cursor_show(0);
  int cell = gfx_0400[82];
  assert(cell != 32 && rvson);
  assert(session_capture_open(NULL));
  clipboard_queue_text("unsent");
  macro_rec = 1;
  drain_window_events();
  terminal_click(120, 657);
  assert(!kbd_getkey() && drag == 0);
  release_tab(120);
  assert(!kbd_getkey() && tabs_current() == 0 && cfg_port == first_port);
  assert(tabs_platform(tabs_current()) == PLATFORM_PC);
  assert(!macro_rec && !clipboard_paste_pending() && !session_capture_active());
  assert(cfg_termmode && cfg_columns == 80 && gfx_cursx == x && gfx_cursy == y);
  assert(!memcmp(sample, gfx_0400, sizeof sample));
  assert(net_receive() == 255 && net_receive() == 255 && net_receive() == 'X');
  if (argc > 6 || shot_dir) {
    gfx_vbl();
    picture(argc, argv, 6, "signal-tabs");
  }
  ansi_out('H');
  assert(!gfx_cursx && !gfx_cursy);
  drain_window_events();
  key(SDLK_F2, 0); /* unmodified terminal F2 must go to the board */
  assert(!kbd_getkey() && recv(first_peer, data, 3, MSG_WAITALL) == 3 && !memcmp(data, "\033OQ", 3));

  replay_start(SDL_GetTicks());
  modified(SDLK_TAB, KMOD_LCTRL);
  assert(!kbd_getkey() && !replay_active() && tabs_current() == 1 && cfg_port == port && !cfg_termmode);
  assert(rvson && gfx_history_rows == 1 && gfx_0400[82] == cell);
  drain_window_events();
  modified(SDLK_TAB, KMOD_LCTRL | KMOD_LSHIFT);
  assert(!kbd_getkey() && tabs_current() == 0 && cfg_port == first_port);
  if (getenv("CGTERM_STRESS")) {
    for (int i = 0; i < 40; ++i) {
      resume_tab(1);
      assert(gfx_0400[82] == cell && cfg_columns == 40 && cfg_port == port);
      resume_tab(0);
      assert(cfg_columns == 80 && cfg_port == first_port);
      drain_window_events();
    }
  }

  /* History and manual dial find the existing call by both host and port.
   * Quick dial's mode choice must not reset an already-open terminal. */
  switch_tab(HISTORY);
  key(SDLK_HOME, 0);
  key(SDLK_RETURN, 0);
  orbit_show();
  assert(tabs_current() == 1 && tabs_count() == 2 && cfg_port == port);
  char address_text[64];
  snprintf(address_text, sizeof address_text, "127.0.0.1:%d", first_port);
  key(SDLK_F10, 0);
  for (const char *p = address_text; *p; ++p)
    key((SDLKey)*p, *p);
  key(SDLK_RETURN, 0);
  orbit_show();
  assert(tabs_current() == 0 && tabs_count() == 2 && cfg_port == first_port && cfg_termmode);

  /* Recent stays selected when returning from another desktop page. */
  switch_tab(SESSION);
  switch_tab(DIRECTORY);
  assert(tab == HISTORY && category == CALLS);
  /* Selecting a connected bookmark focuses the tab without redialing. */
  choose_category(ALL_BOARDS);
  key(SDLK_RETURN, 0);
  orbit_show();
  assert(net_connected() && tabs_current() == 1 && tabs_count() == 2 && cfg_port == port);
  drain_window_events();
  terminal_click(875, 620);
  key(SDLK_RETURN, 0); /* cancel is the safe default */
  assert(!kbd_getkey() && net_connected() && tabs_current() == 1);
  modified(SDLK_d, KMOD_LSHIFT | KMOD_LMETA);
  key(SDLK_ESCAPE, 0);
  assert(!kbd_getkey() && net_connected());
  assert(recv(peer, data, 1, MSG_DONTWAIT) < 0);

  /* Replace only the foreground call, leaving the first socket untouched. */
  int third_port, third_listener = local_listener(&third_port);
  cfg_bookmark_port[0] = third_port;
  key(SDLK_RETURN, 0);
  click_at(460, 416);
  orbit_show();
  assert(tabs_count() == 2 && tabs_current() == 1 && cfg_port == third_port && net_connected());
  assert(!recv(peer, data, 1, 0));
  close(peer);
  peer = accept(third_listener, NULL, NULL);
  assert(peer >= 0 && !setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit));
  drain_window_events();
  terminal_click(875, 657);
  assert(!kbd_getkey() && key_row);
  terminal_click(875, 620);
  click_at(480, 365);
  assert(!kbd_getkey() && !key_row && tabs_count() == 1 && net_connected() && cfg_port == first_port);
  assert(!recv(peer, data, 1, 0));
  close(peer);
  close(listener);
  close(third_listener);

  /* A refused new call restores the original session. */
  dial(second, 1, 0);
  assert(tabs_count() == 1 && net_connected() && cfg_port == first_port);
  assert(cfg_termmode && cfg_columns == 80 && kbd_focus == FOCUS_TERM);

  /* Fill the remaining slots. Enter at capacity may never end a call. */
  int peers[MAX_BOARD_TABS];
  for (int i = 1; i < MAX_BOARD_TABS; ++i) {
    if (i == MAX_BOARD_TABS - 1) second.name = "ÅÄÖ / The Long Distance Test Board";
    int local = local_listener(&second.port);
    dial(second, 1, 0);
    assert(tabs_current() == i && tabs_count() == i + 1 && net_connected());
    peers[i] = accept(local, NULL, NULL);
    assert(peers[i] >= 0);
    close(local);
  }
  key(SDLK_RETURN, 0);
  assert(choose_call(&second) == KEEP_CALL);
  assert(!tabs_prepare(0, 0) && tabs_count() == MAX_BOARD_TABS && net_connected());
  int active_port = cfg_port;
  /* Optional unattended exercise. Only the test's four loopback boards
   * participate. Keep each peer's marker separate during the entire run. */
  const char *duration = getenv("CGTERM_SOAK_SECONDS");
  if (duration && *duration) {
    long seconds = strtol(duration, NULL, 10);
    assert(seconds > 0 && seconds <= 86400);
    peers[0] = first_peer;
    Uint32 start = SDL_GetTicks(), next = start;
    unsigned rounds = 0;
    do {
      for (int i = 0; i < 4; ++i) {
        char marker[128];
        memset(marker, 'A' + i, sizeof marker);
        assert(send(peers[i], marker, sizeof marker, 0) == sizeof marker);
      }
      for (int pass = 0; pass < 4; ++pass) {
        int i = (pass + rounds) % 4;
        tabs_poll();
        assert(tabs_activate(i));
        for (int n = 0; n < 128; ++n) {
          int got = net_receive();
          for (int wait = 0; got == -1 && wait < 500; ++wait) {
            SDL_Delay(2);
            got = net_receive();
          }
          assert(got == 'A' + i);
        }
        net_send('0' + i);
        assert(recv(peers[i], data, 1, 0) == 1 && data[0] == '0' + i);
        assert(tabs_count() == 4 && net_connected());
      }
      rounds++;
      if (rounds == 1 || !(rounds % 60)) {
        printf("Soak: %u s, %u tabs checked, %u bytes verified\n", (SDL_GetTicks() - start) / 1000,
               rounds * 4, rounds * 512);
        fflush(stdout);
      }
      next += 1000;
      while ((Sint32)(next - SDL_GetTicks()) > 0) {
        SDL_Delay(20);
        tabs_idle();
        drain_window_events();
      }
      if ((Sint32)(SDL_GetTicks() - next) > 2000) next = SDL_GetTicks();
    } while (SDL_GetTicks() - start < (Uint32)seconds * 1000);
    assert(tabs_activate(3));
    puts("Soak complete");
  }
  /* A long label moves in its own viewport. Hover and animation must never
   * switch calls, resize the hit targets or send input to the socket. */
  assert(tab_offset(4000, 0) == 0 && tab_offset(1200, 25) == 0);
  assert(tab_offset(1600, 25) == 10 && tab_offset(2200, 25) == 25);
  assert(tab_offset(3599, 25) == 25 && tab_offset(3600, 25) == 0);
  SDL_Event point = {0};
  point.type = SDL_MOUSEMOTION;
  point.motion.x = (STRIP_LEFT + tab_width() - 18) * SDL_GetVideoSurface()->w / 960;
  point.motion.y = 5;
  drain_window_events();
  assert(!SDL_PushEvent(&point));
  assert(!kbd_getkey() && strip_hover == STRIP_CLOSE && tabs_count() == 4 && cfg_port == active_port);
  point.motion.y = gfx_terminal_top() + 2;
  assert(!SDL_PushEvent(&point));
  assert(!kbd_getkey() && strip_hover == -1);
  gfx_status_refresh();
  gfx_vbl();
  assert(marquee.tab == tabs_current() && marquee.distance > 0);
  marquee.started = timer_get_ticks() - 1600;
  last_frame = timer_get_ticks() - 40;
  orbit_radio_tick();
  gfx_vbl();
  assert(marquee.offset > 0 && tabs_count() == 4 && cfg_port == active_port);
  assert(strip_hit(plus_x() + 14) == STRIP_ADD);
  assert(strip_hit(STRIP_LEFT + tab_width() - 18) == STRIP_CLOSE);
  assert(recv(peers[3], data, 1, MSG_DONTWAIT) < 0);
  modified(SDLK_LEFT, KMOD_CTRL | KMOD_SHIFT);
  assert(!kbd_getkey() && tabs_current() == 2 && cfg_port == active_port);
  terminal_click(8 + tab_width() * 2 + 30, 657);
  assert(!kbd_getkey() && drag == 2);
  release_tab(8 + tab_width() * 3 + 30);
  assert(!kbd_getkey() && tabs_current() == 3 && cfg_port == active_port);
  int cross = 8 + 2 * tab_width() - 20;
  terminal_click(cross, 657);
  key(SDLK_RETURN, 0);
  assert(!kbd_getkey() && tabs_count() == 4 && cfg_port == active_port);
  /* The last slot must not be written twice when a background tab closes. */
  int saved_port = cfg_bookmark_port[0];
  cfg_bookmark_port[0] = active_port;
  cfg_recovery = 1;
  terminal_click(cross, 657);
  key(SDLK_y, 'y');
  assert(!kbd_getkey() && tabs_count() == 3 && tabs_current() == 2 && cfg_port == active_port);
  tabs_recovery_init();
  int matches = tabs_previous(ids), found = 0;
  for (int i = 0; i < matches; i++)
    if (cfg_bookmark_port[ids[i]] == active_port) ++found;
  assert(found == 1);
  cfg_bookmark_port[0] = saved_port;
  cfg_recovery = 0;
  assert(tabs_checkpoint());
  assert(!setsockopt(peers[1], SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit));
  assert(!recv(peers[1], data, 1, 0));
  close(peers[1]);
  net_send('A');
  assert(recv(peers[3], data, 1, 0) == 1 && data[0] == 'A');
  terminal_click(8 + 3 * tab_width() - 20, 657);
  key(SDLK_y, 'y');
  assert(!kbd_getkey() && tabs_count() == 2 && tabs_current() == 1);
  close(peers[3]);
  peers[1] = peers[2];
  puts("Signal: drag, move, cancel and close in foreground and background passed");
  for (int i = tabs_count() - 1; i > 0; --i) {
    tabs_disconnect();
    assert(tabs_count() == i && net_connected());
    close(peers[i]);
  }
  assert(cfg_port == first_port);
  drain_window_events();
  net_send('Z');
  assert(recv(first_peer, data, 1, 0) == 1 && data[0] == 'Z');
  assert(!net_user_hangup && cfg_columns == 80 && cfg_termmode);
  gfx_cursor_show(1);
  puts("Signal: separate PETSCII/ANSI tabs, background input, resume, replace and disconnect "
       "passed");
}

static void wait_for_art(void) {
  orbit_connection_reset();
  for (int i = 0; i < 8; i++)
    orbit_first_screen('A', 100);
  orbit_first_screen(-1, 849);
  assert(offer_state == WAIT_ART);
  orbit_first_screen(-1, 850);
}

/* The rest of the documentation set: views the checks never stop on. Runs
 * last and only with CGTERM_SHOT_DIR, so a normal run cannot reach it. */
static Uint32 press_escape(Uint32 interval, void *unused) {
  (void)interval;
  (void)unused;
  key(SDLK_ESCAPE, 0);
  return 0;
}
/* Disk Studio repaints the browser when it closes. Take its picture from a
 * timer once the dialog has drained its input and waits, then make it leave. */
static Uint32 studio_shot(Uint32 interval, void *name) {
  static int calm;
  SDL_Event ev = {0};
  if (SDL_PeepEvents(&ev, 1, SDL_PEEKEVENT, SDL_ALLEVENTS)) calm = 0;
  if (++calm < 3) return interval;
  calm = 0;
  shot(name);
  ev.type = SDL_QUIT;
  assert(!SDL_PushEvent(&ev));
  return 0;
}
static void studio_picture(const char *name) {
  SDL_Event f6 = {0}, ev;
  f6.type = SDL_KEYDOWN;
  f6.key.keysym.sym = SDLK_F6;
  assert(SDL_AddTimer(150, studio_shot, (void *)name));
  assert(signal_menu_event(&f6));
  while (SDL_PollEvent(&ev)) {
  }
}
/* The dialogs share one hover state. Clear what earlier clicks left behind
 * on a page that ignores the pointer. */
static void park_pointer(void) {
  studio_pointer(SDL_MOUSEMOTION, 0, 0);
  key(SDLK_ESCAPE, 0);
  signal_help();
}
static void board_shot(const char *name, int filter_id) {
  choose_category(filter_id);
  assert(count && draw());
  shot(name);
}
static void about_shot(int page, const char *name) {
  if (page) key(SDLK_1 + page, 0);
  key(SDLK_ESCAPE, 0);
  signal_about();
  shot(name);
}
static void shots(void) {
  /* The directory of a first launch, see default_bookmarks in cgterm.c. */
  static const struct {
    const char *name, *host;
    int port, mode;
  } boards[] = {{"FRoZEN FLoPPY BBS", "bbs.retrohack.se", 64128, C64_ROM},
                {"OPTiCAL iLLUSiON", "oi.ath.cx", 64128, C64_ROM},
                {"ANTiDOTE", "antidote.triad.se", 64128, C64_ROM},
                {"Boar's Head Tavern", "byob.hopto.org", 64128, C64_ROM},
                {"Dark Endless", "darkendlessbbs.hopto.org", 6510, C64_ROM},
                {"Dead Zone", "dzbbs.hopto.org", 64128, C64_ROM},
                {"Fria Bad BBS", "friabad.hopto.org", 64128, C64_ROM},
                {"The Hidden", "the-hidden.hopto.org", 64128, C64_ROM},
                {"Rapid Fire BBS", "rapidfire.hopto.org", 64128, C64_ROM},
                {"Raveolution", "raveolution.hopto.org", 64128, C64_ROM},
                {"The Valley", "valley64.com", 6400, C64_ROM},
                {"Altar of Wares", "altarofwaresbbs.hopto.org", 6464, C64_ROM},
                {"Cottonwood", "cottonwoodbbs.dyndns.org", 6502, C64_ROM},
                {"13th Floor", "13th.hoyvision.com", 6400, C64_ROM},
                {"DarkForce!", "darkforce-bbs.dyndns.org", 1040, ATARI_ST},
                {"Star Fleet HQ", "bbs.sfhqbbs.org", 5983, ATARI_ST},
                {"Sanctuary / Fairlight", "sanctuary.zapto.org", 1541, AMIGA_PLUS},
                {"Fastline", "fastline.nu", 1541, AMIGA_PLUS},
                {"Digital Highway", "digitalhighway.com.se", 1084, AMIGA_PLUS},
                {"Northern Palace", "thenorthernpalace.com", 2020, AMIGA_PLUS},
                {"Phantasm", "phantasm.bbs.io", 4489, AMIGA_PLUS}};
  enum { FROZEN = 0, ANTIDOTE = 2, DEAD_ZONE = 5, DARKFORCE = 14, SANCTUARY = 16 };
  char path[512];
  SDL_keysym parent = {.sym = SDLK_BACKSPACE}, escape = {.sym = SDLK_ESCAPE};
  assert(!SDL_InitSubSystem(SDL_INIT_TIMER));
  cfg_language = cfg_theme = cfg_gallery = 0;

  /* Split view and a drag in Disk Studio, on the disks member_checks made. */
  snprintf(path, sizeof path, "%s/Media/ZZ-copy.d81", cfg_homedir);
  unlink(path);
  snprintf(path, sizeof path, "%s/Media/01 Night Shift-copy.d64", cfg_homedir);
  unlink(path);
  snprintf(cfg_dldir, 256, "%s/Media", cfg_homedir);
  park_pointer();
  key(SDLK_F7, 0);
  key(SDLK_b, 'b');
  orbit_show();
  assert(kbd_focus == FOCUS_SELECTDIR && fsel && !fsel->current);
  key(SDLK_a, 'a');
  key(SDLK_a, 'a');
  key(SDLK_RETURN, 13);
  key(SDLK_RETURN, 13);
  key(SDLK_TAB, 0);
  key(SDLK_END, 0);
  studio_picture("signal-split");
  ui_selectdirkey(&enter);
  assert(fsel && fsel->dir->blocksfree >= 0);
  key(SDLK_RETURN, 13);
  key(SDLK_SPACE, 32);
  click_at(155, 311);
  studio_pointer(SDL_MOUSEMOTION, 667, 318);
  studio_picture("signal-studio");
  ui_selectdirkey(&parent);
  ui_selectdirkey(&escape);
  snprintf(cfg_dldir, 256, "%s", cfg_homedir);
  park_pointer();

  while (cfg_numbookmarks)
    assert(cfg_update_board(0, NULL, NULL, 0, 0, 1));
  for (size_t i = 0; i < sizeof boards / sizeof *boards; ++i)
    assert(cfg_update_board(-1, boards[i].name, boards[i].host, boards[i].port, boards[i].mode, 0));
  memset(cfg_favorite, 0, sizeof cfg_favorite);
  memset(login_badge, 0, sizeof login_badge);
  thumbnail_forget_cache();
  query[0] = 0;
  notice = NULL;
  hovering = -1;
  commands = board_details = 0;
  cfg_gallery = 1;
  board_shot("signal-gallery", ALL_BOARDS);
  cfg_gallery = 0;
  switch_tab(SESSION);
  select_row(DIAL);
  assert(draw());
  shot("signal-tools");
  cfg_favorite[FROZEN] = cfg_favorite[ANTIDOTE] = cfg_favorite[DEAD_ZONE] = 1;
  board_shot("signal-floppies", ALL_BOARDS);
  commands = 1;
  board_shot("signal-shortcuts", ALL_BOARDS);
  commands = 0;
  board_shot("signal-amiga", FIRST_PLATFORM + PLATFORM_AMIGA);
  cfg_favorite[DARKFORCE] = cfg_favorite[SANCTUARY] = 1;
  board_shot("signal-favorites", FAVORITES);
  board_details = 1;
  board_shot("signal-details", FAVORITES);
  board_details = 0;

  key(SDLK_ESCAPE, 0);
  signal_releases();
  shot("signal-updates");
  about_shot(0, "signal-about");
  about_shot(1, "signal-handshake");
  about_shot(2, "signal-bbs");
  about_shot(3, "signal-warez");
  about_shot(4, "signal-demoscene");
  key(SDLK_ESCAPE, 0);
  signal_help();
  shot("signal-help");
  key(SDLK_END, 0);
  key(SDLK_ESCAPE, 0);
  signal_help();
  shot("signal-shortcuts-beta2");
  key(SDLK_ESCAPE, 0);
  assert(signal_board_form(SANCTUARY, boards[SANCTUARY].name, boards[SANCTUARY].host,
                           boards[SANCTUARY].port, boards[SANCTUARY].mode, 0) == -1);
  shot("signal-profiles");
  key(SDLK_ESCAPE, 0);
  signal_ultimate(NULL, NULL);
  shot("signal-ultimate");
  /* Stop inside the fourth touch tone, while the scope has a signal. */
  assert(SDL_AddTimer(1535, press_escape, NULL));
  signal_dialer(1);
  shot("signal-modem");
  radio_volume(45);
  key(SDLK_1, '1');
  key(SDLK_ESCAPE, 0);
  signal_radio();
  shot("signal-radio");
  radio_volume(50);
  key(SDLK_5, '5');
  key(SDLK_RETURN, 13);
  for (const char *p = "example"; *p; ++p)
    key((SDLKey)*p, *p);
  key(SDLK_RETURN, 13);
  assert(SDL_AddTimer(900, press_escape, NULL));
  signal_radio();
  assert(!strcmp(signal_track(), "Example.XM"));
  shot("signal-local");
  signal_track_stop();

  /* These two are published at the 2x window size. */
  gfx_set_zoom(2);
  drain_window_events();
  key(SDLK_ESCAPE, 0);
  assert(choose_command() < 0);
  shot("signal-commands");
  cfg_language = 1;
  cfg_theme = 3;
  cfg_gallery = 1;
  memset(cfg_favorite, 0, sizeof cfg_favorite);
  board_shot("signal-amber", ALL_BOARDS);
  cfg_language = cfg_theme = cfg_gallery = 0;
  gfx_set_zoom(3);
  drain_window_events();
}
#endif
int main(int argc, char **argv) {
#ifndef WINDOWS
  /* The disk and SEQ exercises must never write to an existing profile. */
  char home[512];
  assert(getenv("HOME"));
  assert(snprintf(home, sizeof home, "%s/fixture.XXXXXX", getenv("HOME")) < (int)sizeof home);
  assert(mkdtemp(home) && !setenv("HOME", home, 1));
#endif
  cfg_signal_profile = 1;
  {
    const char feed[] = "<feed xmlns='test'>"
                        "<id>tag:github.com,2008:Repository/2/v3.1.0-beta.12</id>"
                        "<id>tag:github.com,2008:Repository/2/v3.1.0-beta.2</id>"
                        "<id>tag:github.com,2008:Repository/2/v3.0.10</id>"
                        "<id>tag:github.com,2008:Repository/2/v3.0.9</id>"
                        "<id>tag:github.com,2008:Repository/2/v3.7.0/other</id>"
                        "<id>tag:github.com,2008:Repository/2/v999999.0.0</id></feed>";
    Releases result;
    assert(releases_parse(feed, "3.0.9", &result) && result.newer_beta && result.newer_stable);
    assert(!strcmp(result.stable, "3.0.10") && !strcmp(result.beta, "3.1.0-beta.12"));
    assert(releases_parse(feed, "3.1.0", &result) && !result.newer_beta && !result.newer_stable);
    assert(releases_parse(feed, "3.0.10-beta.4", &result) && result.newer_stable);
    assert(!releases_parse("<feed a><id>v99.1.0</id></feed>", "1.2.3", &result));
    assert(
        !releases_parse("<feed a><id>tag:github.com,2008:Repository/1/v9.0.0</id>", "1.0.0", &result));
    assert(!releases_parse(feed, "3.0.1-beta.0", &result));
    puts("Signal: numeric stable and beta comparisons, malformed and truncated feeds passed");
  }
  assert(!cfg_init(argv[0]));
  shot_dir = getenv("CGTERM_SHOT_DIR");
  if (shot_dir && !*shot_dir) shot_dir = NULL;
  cfg_zoom = argc > 1 || shot_dir ? 3 : 2;
  cfg_columns = 40;
  cfg_numbookmarks = 0;
  assert(addhost(0, "Frozen Floppy", "bbs.retrohack.se", 64128));
  cfg_numbookmarks++;
  assert(addhost(1, "ANSI Station", "example.test", 23));
  cfg_bookmark_termmode[1] = 1;
  cfg_numbookmarks++;
  gfx_status_enable(1);
  assert(gfx_status_enabled() == 1);
  orbit_enabled = 1;
  orbit_init();
  assert(gfx_init(0, "Signal checks") == 0);
  assert(kbd_init(cfg_keyboard) == 0);
  assert(kernal_init() == 0);
  {
    extern unsigned char keytable[SDLK_LAST][5];
    char path[512], data[512];
    FILE *f;
    cfg_user_file(path, sizeof(path), "capture");
    cfg_termmode = 1;
    assert(session_capture_open(path));
    for (const char *s = "first\r\nsecond\nthird\r"; *s; ++s)
      session_capture_byte(*s);
    session_capture_close();
    f = fopen(path, "rb");
    assert(f);
    data[fread(data, 1, sizeof(data) - 1, f)] = 0;
    fclose(f);
    assert(strstr(data, "first\r\n[") && strstr(data, "second\n[") && strstr(data, "third\r\n"));
    cfg_termmode = 0;
    const char *profiles[] = {"default.kbd",      "mac-us-c64.kbd",   "mac-se-c64.kbd",
                              "linux-us-c64.kbd", "linux-se-c64.kbd", "win-us-c64.kbd",
                              "win-se-c64.kbd"};
    for (int i = 0; i < 7; i++) {
      path_build_asset(path, sizeof(path), profiles[i]);
      assert(kbd_reload(path) == 0);
    }
    keytable[SDLK_a][1] = 123;
    assert(kbd_reload("missing.kbd") != 0 && keytable[SDLK_a][1] == 123);
  }
  {
    SDL_Event pending;
    while (SDL_PollEvent(&pending)) {
    }
  }
  {
    static Thumbnail image;
    const Thumbnail *stored;
    SDL_Surface *s = SDL_CreateRGBSurface(SDL_SWSURFACE, 640, 448, 32, 0xff0000, 0xff00, 0xff, 0);
    SDL_Rect bottom = {0, 400, 640, 48};
    assert(s);
    SDL_FillRect(s, NULL, 0x21aa55);
    SDL_FillRect(s, &bottom, 0xffffff);
    assert(thumbnail_capture(&image, s));
    assert(!memcmp(image.rgb[199][319], "\x21\xaa\x55", 3));
    SDL_FreeSurface(s);
    /* At 3x, keep the full 448x280 cover with or without the radio.
     * The dock shortens the vertical layout but must not squeeze the pixels. */
    for (int h = 672; h >= 608; h -= 64) {
      SDL_Surface *preview = SDL_CreateRGBSurface(SDL_SWSURFACE, 960, h, 32, 0xff0000, 0xff00, 0xff, 0);
      assert(preview && paint_begin(960, h, 0));
      rect(0, 0, 960, 672, 0, BASE);
      int cover = draw_thumbnail(CARD_X, 0, CARD_W, 314, &image);
      assert(cover == (h == 672 ? 280 : 310));
      paint_end(preview, 0);
      const Uint32 *pixels = preview->pixels;
      assert(pixels[CARD_X] == 0x21aa55 && pixels[279 * 960 + CARD_X + 447] == 0x21aa55);
      assert(pixels[280 * 960 + CARD_X] == BASE && pixels[CARD_X + 448] == BASE);
      SDL_FreeSurface(preview);
    }
    assert(!thumbnail_save(NULL, 23, &image));
    assert(!thumbnail_save("board", 0, &image));
    assert(thumbnail_save("EXAMPLE.test", 23, &image));
    assert(!thumbnail_load("example.test", 6400));
    assert(!thumbnail_load("another.test", 23));
    stored = thumbnail_load("example.test", 23);
    assert(stored && !memcmp(&image, stored, sizeof image));
    image.rgb[199][319][0] = 4;
    assert(thumbnail_save("example.test", 23, &image));
    thumbnail_forget_cache();
    stored = thumbnail_load("EXAMPLE.test", 23);
    assert(stored && stored->rgb[199][319][0] == 4);
    assert(thumbnail_remove("example.test", 23));
    assert(!thumbnail_load("example.test", 23));
#ifndef WINDOWS
    char path[640], bmp[640];
    struct stat mode;
    cfg_user_file(path, sizeof path, "test-screen.png");
    cfg_user_file(bmp, sizeof bmp, "test-screen.bmp");
    assert(!gfx_save_screenshot(bmp));
    assert(!stat(bmp, &mode) && !(mode.st_mode & 077));
    assert(!symlink(bmp, path));
    assert(!gfx_save_screenshot(path));
    assert(!lstat(path, &mode) && S_ISREG(mode.st_mode) && !(mode.st_mode & 077));
    FILE *original = fopen(bmp, "rb");
    assert(original && fgetc(original) == 'B' && fgetc(original) == 'M');
    fclose(original);
#endif
#ifdef __APPLE__
    assert(thumbnail_import(&image, path));
    assert(!thumbnail_import(&image, "/dev/null"));
#endif
  }
  for (cfg_language = 0; cfg_language < 3; cfg_language++) {
    assert(draw());
    assert(cfg_mono_ui && measure("iiii", 15, UI) == measure("WWWW", 15, UI));
    cfg_mono_ui = 0;
    assert(measure("iiii", 15, UI) < measure("WWWW", 15, UI));
    cfg_mono_ui = 1;
    assert(hit(92, 26) == SHOW_ABOUT);
    const char *transport = T("Plain TCP", "Klartext", "Klartext");
    assert(HEADER_TITLE_X + measure("Terminal", 14, BOLD) + 8 <=
           HEADER_STATE_RIGHT - measure(transport, 12, MONO));
    assert(measure("Sanctuary / Fairlight", 13, UI) <= 920 - HEADER_TITLE_X - 16);
    for (int j = 0; j < TOP_TABS; j++) {
      Target area = targets[1 + j];
      assert(area.id == NAV + top_tabs[j]);
      assert(measure(tab_name(top_tabs[j]), 14, BOLD) + 8 <= area.w);
      assert(hit(area.x + area.w / 2, 20) == area.id);
      assert(hit(area.x + area.w / 2, 49) == area.id);
      assert(area.x + area.w <= targets[2 + j].x);
    }
    assert(hit(675, 21) == OPEN_RADIO && hit(675, 49) == OPEN_RADIO);
    assert(hit(750, 43) == EXIT && hit(903, 23) == EXIT);
  }
  cfg_language = 0;
  assert(cfg_check_updates && releases_state() == RELEASE_IDLE);
  assert(hit(680, 651) == OPEN_UPDATES && hit(445, 651) == PALETTE_TARGET);
  click_at(680, 651);
  click_at(317, 315);
  key(SDLK_ESCAPE, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(!cfg_check_updates);
#ifndef WINDOWS
  char prefs[512];
  cfg_user_file(prefs, sizeof prefs, "cgtermrc");
  cfg_check_updates = 1;
  assert(!cfg_readconfig(prefs) && !cfg_check_updates);
#endif
  releases_startup();
  assert(releases_state() == RELEASE_IDLE);
  key(SDLK_F11, 0);
  key(SDLK_a, 'a');
  key(SDLK_ESCAPE, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(cfg_check_updates && releases_state() == RELEASE_IDLE);
  puts("Signal: Updates shortcut, saved preference and disabled startup check passed");
  if (getenv("CGTERM_TEST_RELEASE_FEED")) {
    releases_startup();
    assert(releases_state() == RELEASE_CHECKING);
    key(SDLK_ESCAPE, 0);
    signal_releases();
    while (releases_state() == RELEASE_CHECKING) {
      tabs_idle();
      SDL_Delay(20);
    }
    const Releases *found = releases_latest();
    assert(releases_state() == RELEASE_READY && found->stable[0]);
    releases_startup();
    assert(releases_state() == RELEASE_READY);
    printf("Signal: startup check passed, stable %s beta %s\n", found->stable, found->beta);
  }
  {
    const char *names[300];
    for (int i = 0; i < 299; ++i)
      names[i] = "Disk";
    names[299] = "Zebra";
    key(SDLK_z, 'z');
    key(SDLK_RETURN, 13);
    assert(signal_choose("Disk Studio", "", names, 300, "Open") == 299);
  }
  {
    filter();
    switch_tab(DIRECTORY);
    Board d = board_at(0);
    assert(d.index == 0);
    modified(SDLK_g, KMOD_CTRL);
    key(SDLK_RIGHT, 0);
    key(SDLK_F12, 0);
    orbit_show();
    assert(gallery() && selected == 1 && draw() && hit(380, 225) == ROW_ID + 1);
    modified(SDLK_g, KMOD_META);
    modified(SDLK_k, KMOD_META);
    for (const char *p = "theme"; *p; ++p)
      key(*p, *p);
    key(SDLK_RETURN, 13);
    key(SDLK_F12, 0);
    orbit_show();
    assert(tab == SETTINGS && selected == DESKTOP_THEME && cfg_theme == 0 && !cfg_gallery);
    for (int i = 1; i <= SIGNAL_THEME_COUNT; ++i) {
      change_setting(1);
      assert(cfg_theme == i % SIGNAL_THEME_COUNT && draw());
    }
    switch_tab(DIRECTORY);
    select_row(0);
    assert(draw());
    puts("Signal: gallery, Cmd+K, filtered command and theme cycling passed");
    assert(draw() && hit(CARD_X + 10, 110) == PHOTO && hit(LIST_END - 12, 110) == ADD_BOARD);
    assert(draw() && hit(872, 515) == BOARD_DETAILS && hit(555, 515) == BOARD_NOTES &&
           hit(690, 515) == ACCOUNT);
    click_at(872, 515);
    key(SDLK_F12, 0);
    orbit_show();
    assert(board_details && board_at(selected).index == 0);
    modified(SDLK_i, KMOD_CTRL);
    key(SDLK_ESCAPE, 0);
    key(SDLK_F12, 0);
    orbit_show();
    assert(!board_details && !*query && board_at(selected).index == 0);
    modified(SDLK_i, KMOD_META);
    key(SDLK_F12, 0);
    orbit_show();
    assert(board_details && !*query);
    puts("Signal: board details, Ctrl/Cmd+I and Escape preserve selection and search");
    char stored[LOGIN_SIZE];
    LoginForm example = {.text = {"Guest", "example", "Handle", "Password"}, .field = 1};
    assert(login_draw(d, &example));
    picture(argc, argv, 4, "signal-login");
    key(SDLK_F9, 0);
    key(SDLK_g, 'g');
    key(SDLK_TAB, 0);
    key(SDLK_x, 'x');
    key(SDLK_SEMICOLON, ';');
    key(SDLK_y, 'y');
    key(SDLK_RETURN, 0);
    key(SDLK_F12, 0);
    orbit_show();
    assert(cfg_load_login(d.host, d.port, stored));
    assert(!strcmp(stored, "w:Handle;s:g;cr;w:Password;s:x\\;y;cr"));
    click_at(690, 515);
    click_at(475, 601);
    key(SDLK_ESCAPE, 0);
    key(SDLK_ESCAPE, 0);
    key(SDLK_F12, 0);
    orbit_show();
    assert(cfg_login_state(d.host, d.port) == LOGIN_SAVED);
    click_at(690, 515);
    click_at(475, 601);
    key(SDLK_RETURN, 0);
    key(SDLK_F12, 0);
    orbit_show();
    assert(cfg_login_state(d.host, d.port) == LOGIN_NONE);
    key(SDLK_F9, 0);
    key(SDLK_F7, 0);
    for (const char *p = "s:demo;cr"; *p; ++p)
      key((SDLKey)*p, *p);
    key(SDLK_RETURN, 13);
    key(SDLK_F12, 0);
    orbit_show();
    assert(cfg_load_login(d.host, d.port, stored) && !strcmp(stored, "s:demo;cr"));
    secret_clear(stored, sizeof stored);
    assert(cfg_forget_login(d.host, d.port));
    puts("Signal: F9, masked password, prompt script, escaped delimiter, cancel and forget passed");
  }
  click_at(876, 657);
  assert(kbd_getkey() == 0 && key_row);
  click_at(45 + 8 * 68, 622);
  assert(kbd_getkey() == 3);
  click_at(45 + 12 * 68, 622);
  assert(kbd_getkey() == 0x93);
  click_at(876, 657);
  assert(kbd_getkey() == 0 && !key_row);
  key(SDLK_a, 'a');
  key(SDLK_n, 'n');
  key(SDLK_s, 's');
  key(SDLK_F12, 0);
  orbit_show();
  assert(count == 1 && matches[0] == 1);
  assert(!strcmp(query, "ans"));
  key(SDLK_BACKSPACE, 0);
  key(SDLK_BACKSPACE, 0);
  key(SDLK_BACKSPACE, 0);
  key(SDLK_DOWN, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(count == 2 && selected == 1);
  key(SDLK_HOME, 0);
  key(SDLK_END, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(selected == 1);
  key(SDLK_TAB, 0);
  key(SDLK_DOWN, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(tab == 2 && selected == 1);
  {
    char host[256];
    int port;
    SDL_keysym sym;
    memset(&sym, 0, sizeof sym);
    assert(parse_address("[2001:db8::1]:6400", host, &port) && port == 6400 &&
           !strcmp(host, "2001:db8::1"));
    assert(parse_address("telnet://example.test:23/", host, &port) && port == 23 &&
           !strcmp(host, "example.test"));
    assert(parse_address("tls://[2001:db8::1]:6400", host, &port) && port == 6400 &&
           !strcmp(host, "tls://2001:db8::1"));
    assert(parse_address("tls://board.test", host, &port) && port == 992 &&
           !strcmp(host, "tls://board.test"));
    assert(!parse_address("tls://user@board.test:23", host, &port));
    assert(parse_address("localhost 65535", host, &port) && port == 65535);
    assert(!parse_address("example.test:65536", host, &port));
    assert(!parse_address("example.test:23oops", host, &port));
    assert(!parse_address("telnet://user@host", host, &port));
    sym.sym = SDLK_HOME;
    sym.mod = KMOD_LSHIFT;
    assert(kbd_petscii(&sym) == 0x93);
    sym.sym = SDLK_2;
    sym.mod = KMOD_RALT | KMOD_CTRL;
    sym.unicode = '@';
    assert(kbd_petscii(&sym) == '@');
    sym.sym = SDLK_UNKNOWN;
    sym.mod = KMOD_NONE;
    sym.unicode = 0xe5;
    assert(kbd_petscii(&sym) == 0x5d);
    key(SDLK_F5, 0);
    key(SDLK_RIGHT, 0);
    key(SDLK_DOWN, 0);
    key(SDLK_RIGHT, 0);
    key(SDLK_DOWN, 0);
    key(SDLK_RIGHT, 0);
    key(SDLK_F12, 0);
    orbit_show();
    assert(tab == SETTINGS && cfg_language == 1 && cfg_charset == 1 &&
           strstr(keyfile(), "-us-c64.kbd"));
    if (argc > 1 || shot_dir) {
      assert(draw());
      picture(argc, argv, 1, "signal-settings");
    }
    switch_tab(SESSION);
    click_at(120, TOP + TEST * ROW + 24);
    key(SDLK_TAB, 9);
    key(SDLK_ESCAPE, 0);
    key(SDLK_F12, 0);
    orbit_show();
    assert(strstr(probe, "$03") && !testing && !net_connected());
    if (argc > 7) {
      assert(draw());
      assert(!gfx_save_screenshot(argv[7]));
    }
    key(SDLK_F5, 0);
    key(SDLK_HOME, 0);
    key(SDLK_RIGHT, 0);
    key(SDLK_F12, 0);
    orbit_show();
    assert(cfg_language == 2);
    key(SDLK_F2, 0);
    key(SDLK_TAB, 0);
    key(SDLK_RETURN, 0);
    key(SDLK_ESCAPE, 0);
    key(SDLK_F12, 0);
    orbit_show();
    assert(!net_connected() && !quick);
    cfg_language = 0;
    cfg_charset = 0;
    switch_tab(DIRECTORY);
    click_at(130, row_y(1) + 20);
    key(SDLK_F12, 0);
    orbit_show();
    assert(selected == 1);
  }
  switch_tab(SESSION);
  key(SDLK_PAGEDOWN, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(first == SEND_MACRO);
  assert(draw() && hit(720, 473) != PLAY_MODEM);
  click_at(701, 189);
  key(SDLK_RETURN, 13);
  key(SDLK_ESCAPE, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(!quick && tab == SESSION && selected == DIAL);
  key(SDLK_ESCAPE, 0);
  key(SDLK_a, 'a');
  key(SDLK_ESCAPE, 0);
  key(SDLK_ESCAPE, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(tab == DIRECTORY && !*query && !net_connected());
  key(SDLK_QUESTION, '?');
  key(SDLK_PAGEDOWN, 0);
  key(SDLK_END, 0);
  key(SDLK_ESCAPE, 0);
  click_at(418, 110);
  key(SDLK_ESCAPE, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(tab == DIRECTORY && !net_connected());
  puts("Signal: Tools groups, Quick dial Back, clear search and offline Esc passed");
  /* Classic controls remain available and establish their usual focus. */
  key(SDLK_F8, 0);
  orbit_show();
  assert(kbd_focus == FOCUS_MENU && menu_visible);
  menu_hide();
  tab = 0;
  query[0] = 0;
  selected = 0;
  key(SDLK_q, 'q');
  key(SDLK_q, 'q');
  key(SDLK_q, 'q');
  key(SDLK_RETURN, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(count == 0 && !net_connected());
#ifndef WINDOWS
  if (argc > 8 || shot_dir) {
    switch_tab(FILES);
    assert(draw());
    picture(argc, argv, 8, "signal-files");
  }
  files_check(argc, argv);
  member_checks(argc, argv);
  switch_tab(DIRECTORY);
  /* A real loopback call verifies address selection and per-board ANSI mode,
   * without contacting a public board or sending user credentials. */
  {
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr;
    socklen_t len = sizeof(addr);
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    assert(listener >= 0);
    assert(bind(listener, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    assert(getsockname(listener, (struct sockaddr *)&addr, &len) == 0);
    assert(listen(listener, 1) == 0);
    free(cfg_bookmark_host[1]);
    cfg_bookmark_host[1] = strdup("127.0.0.1");
    cfg_bookmark_port[1] = ntohs(addr.sin_port);
    query[0] = 0;
    selected = 1;
    cfg_modem = 0;
    key(SDLK_RETURN, 0);
    orbit_show();
    assert(net_connected() && cfg_termmode == 1 && cfg_columns == 80);
    assert(!strcmp(cfg_host, "127.0.0.1") && cfg_port == ntohs(addr.sin_port));
    assert(kbd_focus == FOCUS_TERM);
    assert(gfx_status_enabled() == 3);
    key(SDLK_F4, 0);
    orbit_show();
    assert(kbd_focus == FOCUS_XFER);
    SDL_keysym escape = {.sym = SDLK_ESCAPE};
    if (argc > 10 || shot_dir) {
      gfx_vbl();
      picture(argc, argv, 10, "signal-transfer");
    }
    form_click(170, 230);
    form_click(500, 515);
    assert(kbd_focus == FOCUS_XFER);
    form_click(130, 603);
    assert(kbd_focus == FOCUS_TERM);
    key(SDLK_ESCAPE, 0);
    key(SDLK_t, 't');
    assert(!kbd_getkey() && kbd_focus == FOCUS_XFER);
    ui_xferkey(&escape);
    modified(SDLK_x, KMOD_CTRL | KMOD_SHIFT);
    assert(!kbd_getkey() && kbd_focus == FOCUS_XFER);
    ui_xferkey(&escape);
    assert(kbd_focus == FOCUS_TERM);
    assert(gfx_terminal_top() == 10 * cfg_zoom);
    assert(!strcmp(bps(), "BPS: Unlimited"));
    cfg_recvdelay = 4;
    assert(!strcmp(bps(), "BPS: 2400"));
    cfg_recvdelay = 0;
    int old_full = cfg_fullscreen;
    terminal_click(930, 620);
    assert(!kbd_getkey() && cfg_fullscreen != old_full);
    drain_window_events();
    key(SDLK_ESCAPE, 0);
    key(SDLK_f, 'f');
    int kfull = kbd_getkey();
    assert(!kfull && cfg_fullscreen == old_full && net_connected());
    gfx_cls();
    gfx_cursor_show(0);
    gfx_bgcolor(0);
    gfx_vbl();
    Thumbnail sample;
    assert(thumbnail_capture(&sample, SDL_GetVideoSurface()));
    for (int x = 0; x < THUMB_W; x++)
      for (int c = 0; c < 3; c++)
        assert(sample.rgb[0][x][c] == sample.rgb[THUMB_H - 1][x][c]);
    gfx_cursor_show(1);
    puts("Signal: transfer, Esc commands, fullscreen and BPS passed");
    {
      SDL_Event pending;
      while (SDL_PollEvent(&pending)) {
      }
    }
    terminal_click(876, 657);
    assert(!kbd_getkey() && key_row);
    terminal_click(40 + 12 * 60, 622);
    assert(kbd_getkey() == 27);
    terminal_click(876, 657);
    assert(!kbd_getkey() && !key_row);
    {
      SDL_Event click;
      SDL_Surface *screen = SDL_GetVideoSurface();
      memset(&click, 0, sizeof(click));
      click.type = SDL_MOUSEBUTTONDOWN;
      click.button.button = SDL_BUTTON_LEFT;
      click.button.x = 250 * screen->w / 640;
      click.button.y = screen->h - 8 * cfg_zoom * gfx_status_enabled() + gfx_terminal_top() + 8;
      cfg_change_dir(cfg_dldir, cfg_homedir);
      click.button.x = 635 * screen->w / 960;
      key(SDLK_HOME, 0);
      for (int action = 0; action < CAPTURE; action++)
        key(SDLK_DOWN, 0);
      key(SDLK_RETURN, 13);
      assert(workspace_event(&click) == 1 && session_capture_active());
      click.button.x = 748 * screen->w / 960;
      click.button.y = 5 * cfg_zoom;
      assert(workspace_event(&click) == 1 && !session_capture_active());
      assert(net_connected() && kbd_focus == FOCUS_TERM);
      /* Show the real terminal plus its chrome in an optional visual artifact. */
      if (argc > 2 || shot_dir) {
        const char *p =
            "\033[2J\033[H\033[5;13H\033[1;36m+----------------------------------------------------"
            "--+"
            "\033[7;16H\033[1;33mA N S I   S T A T I O N     \033[0;36m//     LOOPBACK"
            "\033[9;13H\033[1;36m+------------------------------------------------------+"
            "\033[12;16H\033[1;37mWelcome to the local test board."
            "\033[14;16H\033[0;37m80 columns, 25 rows     \033[1;32mConnected"
            "\033[17;16H\033[1;33mHandle: \033[0m";
        for (; *p; p++)
          ansi_out((unsigned char)*p);
        session_status_tick();
        gfx_vbl();
        picture(argc, argv, 2, "signal-terminal");
      }
    }
    int peer = accept(listener, NULL, NULL);
    unsigned char bytes[16];
    assert(peer >= 0);
    key(SDLK_l, 'l');
    key(SDLK_s, 's');
    key(SDLK_COLON, ':');
    key(SDLK_a, 'a');
    key(SDLK_RETURN, 0);
    key(SDLK_ESCAPE, 0);
    menu_show_bookmark_info("Local test", cfg_host, cfg_port);
    menu_hide();
    assert(cfg_login_state(cfg_host, cfg_port) == LOGIN_SAVED);
    key(SDLK_n, 'n');
    login_start(cfg_host, cfg_port);
    assert(!login_active() && !clipboard_paste_pending() && net_connected());
    assert(cfg_forget_login(cfg_host, cfg_port));
    struct timeval limit = {2, 0};
    assert(!setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit));
    assert(recv(peer, bytes, 12, MSG_WAITALL) == 12);
    test_tabs(peer, argc, argv);
    wait_for_art();
    assert(offer_state == OFFER_ART && !thumbnail_load(cfg_host, cfg_port));
    if (argc > 3 || shot_dir) {
      gfx_vbl();
      picture(argc, argv, 3, "signal-prompt");
    }
    key(SDLK_q, 'q');
    assert(kbd_getkey() == 'q' && offer_state == OFFER_ART);
    terminal_click(540, 621);
    assert(!kbd_getkey() && offer_state == DONE_ART);
    wait_for_art();
    assert(offer_state == OFFER_ART);
    terminal_click(700, 621);
    assert(!kbd_getkey() && offer_state == DONE_ART);
    wait_for_art();
    assert(offer_state == DONE_ART && !thumbnail_load(cfg_host, cfg_port));
    assert(thumbnail_prompt_seen(cfg_host, cfg_port, 0));
    wait_for_art();
    terminal_click(400, 621);
    key(SDLK_ESCAPE, 0);
    assert(!kbd_getkey() && offer_state == DONE_ART && !thumbnail_load(cfg_host, cfg_port));
    puts("Signal: thumbnail prompt timing, typing, defer, decline and preview cancellation passed");
    check_seq(0, 1, 0);
    check_seq(0, 0, 0);
    check_seq(1, 1, 1);
    assert(recv(peer, bytes, 1, MSG_DONTWAIT) < 0);
    check_seq(1, 0, 0);
    assert(recv(peer, bytes, sizeof seq, MSG_WAITALL) == sizeof seq && !memcmp(bytes, seq, sizeof seq));
    puts("Signal: local SEQ and image SEQ, cancel and byte-for-byte loopback post passed");
    switch_tab(DIRECTORY);
    select_row(1);
    /* Preview, cancel, save and reset using toolbar, desktop and keys. */
    {
      const char *host = "127.0.0.1";
      int port = cfg_port;
      terminal_click(510, 622);
      key(SDLK_ESCAPE, 0);
      assert(!kbd_getkey() && !thumbnail_load(host, port));
      terminal_click(510, 622);
      key(SDLK_RETURN, 0);
      assert(!kbd_getkey() && thumbnail_load(host, port));
      assert(thumbnail_prompt_seen(host, port, 0));
      wait_for_art();
      assert(offer_state == DONE_ART);
      assert(net_connected() && kbd_focus == FOCUS_TERM);
      click_at(705, 145);
      key(SDLK_DELETE, 0);
      key(SDLK_ESCAPE, 0);
      key(SDLK_ESCAPE, 0);
      key(SDLK_F12, 0);
      orbit_show();
      assert(thumbnail_load(host, port));
      cfg_reconnect = 10;
      cfg_nextreconnect = 1;
      key(SDLK_F2, 0);
      key(SDLK_ESCAPE, 0);
      key(SDLK_F12, 0);
      orbit_show();
      assert(net_connected() && cfg_nextreconnect);
      modified(SDLK_d, KMOD_LCTRL | KMOD_LSHIFT);
      key(SDLK_y, 'y');
      key(SDLK_F12, 0); /* leave the offline board directory */
      assert(!kbd_getkey() && !net_connected() && net_user_hangup && !cfg_nextreconnect);
      assert(tab == DIRECTORY && selected == 1 && !recv(peer, bytes, 1, 0));
      cfg_reconnect = 0;
      key(SDLK_F6, 0);
      key(SDLK_DELETE, 0);
      key(SDLK_RETURN, 0);
      key(SDLK_F12, 0);
      orbit_show();
      assert(!thumbnail_load(host, port));
      puts("Signal: thumbnail pixels, host and port isolation, replace, cancel and remove passed");
    }
    assert(cfg_store_login(cfg_host, cfg_port, "s:disposable"));
    int count_before = cfg_numbookmarks;
    assert(addhost(cfg_numbookmarks++, "duplicate", cfg_host, cfg_port));
    SDL_keysym del = {.sym = SDLK_d};
    ui_select_bookmark(count_before);
    key(SDLK_y, 'y');
    ui_bookmarkkey(&del);
    assert(cfg_numbookmarks == count_before && cfg_login_state(cfg_host, cfg_port) == LOGIN_SAVED);
    ui_select_bookmark(1);
    key(SDLK_y, 'y');
    ui_bookmarkkey(&del);
    assert(cfg_numbookmarks == count_before - 1 && cfg_login_state(cfg_host, cfg_port) == LOGIN_NONE);
    menu_hide();
    puts("Signal: masked login editor, declined plaintext login and shared bookmark deletion "
         "passed");
    close(peer);
    close(listener);
  }
#endif
  key(SDLK_F5, 0);
  key(SDLK_END, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(selected == ULTIMATE_ADDRESS && first == VICE_PATH);
  key(SDLK_RETURN, 0);
  key(SDLK_9, '9');
  key(SDLK_RETURN, 0);
  key(SDLK_ESCAPE, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(!*cfg_ultimate && selected == ULTIMATE_ADDRESS);
  select_row(STATUS_LINE);
  key(SDLK_RETURN, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(!cfg_statusline && !gfx_status_enabled());
  key(SDLK_RETURN, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(cfg_statusline && gfx_status_enabled() == 3);
  assert(SDL_GetVideoSurface()->h == cfg_zoom * 224);
  select_row(LOCAL_ECHO);
  int echo = cfg_localecho;
  key(SDLK_RIGHT, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(echo != cfg_localecho);
  key(SDLK_F8, 0);
  orbit_show();
  SDL_keysym options = {.sym = SDLK_o};
  key(SDLK_e, 'e');
  key(SDLK_ESCAPE, 0);
  ui_menukey(&options);
  assert(cfg_localecho == echo && kbd_focus == FOCUS_MENU);
  SDL_keysym escape = {.sym = SDLK_ESCAPE};
  ui_menukey(&escape);
  assert(kbd_focus == FOCUS_TERM);
  puts("Signal: screen SEQ, disk overwrite refusal, mount, transfer and shared Options passed");
#ifndef WINDOWS
  cfg_language = 0;
  query[0] = 0;
  switch_tab(DIRECTORY);
  int rows = cfg_numbookmarks;
  modified(SDLK_n, KMOD_META);
  key(SDLK_b, 'B');
  key(SDLK_TAB, 0);
  for (const char *p = "bbs.test"; *p; p++)
    key((SDLKey)*p, *p);
  key(SDLK_RETURN, 13);
  key(SDLK_F12, 0);
  orbit_show();
  assert(cfg_numbookmarks == rows + 1 && selected == rows &&
         !strcmp(cfg_bookmark_host[rows], "bbs.test"));
  key(SDLK_F3, 0);
  key(SDLK_s, 's');
  key(SDLK_RETURN, 13);
  key(SDLK_F12, 0);
  orbit_show();
  assert(!strcmp(cfg_bookmark_alias[rows], "Bs"));
  key(SDLK_F3, 0);
  key(SDLK_F6, 0);
  key(SDLK_a, 'a');
  key(SDLK_RETURN, 13);
  key(SDLK_b, 'b');
  modified(SDLK_RETURN, KMOD_CTRL);
  key(SDLK_ESCAPE, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(!strcmp(cfg_get_bookmark_note("bbs.test", 6400), "a\nb"));
  assert(has_note[rows]);
  click_at(555, 515);
  key(SDLK_c, 'c');
  modified(SDLK_RETURN, KMOD_META);
  key(SDLK_F12, 0);
  orbit_show();
  assert(!strcmp(cfg_get_bookmark_note("bbs.test", 6400), "a\nbc"));
  modified(SDLK_e, KMOD_CTRL);
  key(SDLK_d, 'd');
  key(SDLK_ESCAPE, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(!strcmp(cfg_get_bookmark_note("bbs.test", 6400), "a\nbc"));
  modified(SDLK_d, KMOD_CTRL);
  key(SDLK_RIGHT, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(category == FAVORITES && count == 1 && board_at(0).index == rows);
  switch_tab(SESSION);
  switch_tab(DIRECTORY);
  assert(category == FAVORITES && board_at(selected).index == rows);
  click_at(570, 570);
  key(SDLK_RETURN, 13);
  key(SDLK_F12, 0);
  orbit_show();
  assert(category == FAVORITES && board_at(selected).index == rows);

  /* Click a platform with favorites present. Esc, returning from Tools,
   * F12 and a fresh config read should all preserve this choice. */
  click_at(235, 161);
  key(SDLK_ESCAPE, 0);
  key(SDLK_F5, 0);
  key(SDLK_ESCAPE, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(tab == DIRECTORY && category == FIRST_PLATFORM + PLATFORM_AMIGA);
  switch_tab(SESSION);
  show_current_board();
  assert(category == FIRST_PLATFORM + PLATFORM_AMIGA);
  char preferences[512];
  cfg_user_file(preferences, sizeof preferences, "cgtermrc");
  cfg_board_tab[0] = 0;
  assert(default_category() == FAVORITES);
  assert(!cfg_readconfig(preferences));
  assert(default_category() == FIRST_PLATFORM + PLATFORM_AMIGA && !strcmp(cfg_board_tab, "amiga"));
  strcpy(cfg_board_tab, "unknown");
  assert(default_category() == FAVORITES);
  choose_category(ALL_BOARDS);
  assert(default_category() == ALL_BOARDS);
  select_row(rows);
  switch_tab(FILES);
  switch_tab(DIRECTORY);
  assert(tab == DIRECTORY && category == ALL_BOARDS && selected == rows);
  puts("Signal: last directory tab survives Esc, view switches and config reload");
  int original = profiles[cfg_bookmark_termmode[rows]].platform;
  choose_category(FIRST_PLATFORM + original);
  strcpy(query, "bbs.test");
  filter();
  key(SDLK_F3, 0);
  key(SDLK_RETURN, 13);
  key(SDLK_F12, 0);
  orbit_show();
  assert(category == FIRST_PLATFORM + original && !strcmp(query, "bbs.test") &&
         board_at(selected).index == rows);
  key(SDLK_F3, 0);
  for (int i = 0; i < 3; i++)
    key(SDLK_TAB, 0);
  key(SDLK_SPACE, ' ');
  key(SDLK_RETURN, 13);
  key(SDLK_F12, 0);
  orbit_show();
  assert(profiles[cfg_bookmark_termmode[rows]].platform != original);
  assert(category == FIRST_PLATFORM + original && !count && !strcmp(query, "bbs.test"));
  query[0] = 0;
  choose_category(FAVORITES);
  puts("Signal: editing from Favorites, search and moving between platforms preserves the view");
  /* The entire floppy target belongs to the toggle, including the corners.
   * Hovering slides the shutter without changing the saved state. */
  hovering = FAVORITE_TARGET;
  assert(draw() && count == 1 && cfg_favorite[rows]);
  assert(hit(FAV_X + 5, 248) == FAVORITE_TARGET && hit(FAV_X + 34, 277) == FAVORITE_TARGET);
  assert(hit(FAV_X - 1, 260) == ROW_ID);
  hovering = -1;
  click_at(FAV_X + 21, 260);
  key(SDLK_F12, 0);
  orbit_show();
  assert(!count && !cfg_favorite[rows] && default_category() == FAVORITES);
  click_at(422, 162);
  key(SDLK_F12, 0);
  orbit_show();
  assert(tab == HISTORY);
  key(SDLK_RIGHT, 0);
  key(SDLK_END, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(tab == DIRECTORY && selected == rows);
  key(SDLK_DELETE, 0);
  key(SDLK_ESCAPE, 0);
  key(SDLK_F12, 0);
  orbit_show();
  assert(cfg_numbookmarks == rows + 1);
  key(SDLK_DELETE, 0);
  key(SDLK_RETURN, 13);
  key(SDLK_F12, 0);
  orbit_show();
  assert(cfg_numbookmarks == rows);
  for (int language = 0; language < 3; language++) {
    cfg_language = language;
    key(SDLK_SPACE, ' ');
    key(SDLK_2, '2');
    key(SDLK_RIGHT, 0);
    click_at(650, 107);
    key(SDLK_5, '5');
    key(SDLK_LEFT, 0);
    key(SDLK_SPACE, ' ');
    key(SDLK_ESCAPE, 0);
    signal_about();
  }
  cfg_language = 0;
  modified(SDLK_n, KMOD_META | KMOD_SHIFT);
  key(SDLK_ESCAPE, 0);
  assert(!kbd_getkey() && kbd_focus == FOCUS_TERM);
  snprintf(cfg_xferdir, 256, "%s", cfg_homedir);
  modified(SDLK_l, KMOD_CTRL | KMOD_SHIFT);
  assert(!kbd_getkey() && kbd_focus == FOCUS_SELECTDIR);
  SDL_keysym create_folder = {.sym = SDLK_c};
  ui_selectdirkey(&create_folder);
  assert(kbd_focus == FOCUS_INPUTCALL);
  form_click(190, 422);
  assert(kbd_focus == FOCUS_SELECTDIR && fsel);
  form_click(128, 624);
  assert(kbd_focus == FOCUS_TERM);
  puts("Signal: add, edit and delete board, About, direct disk and SEQ shortcuts passed");
  for (int n = 0; n < GFX_HISTORY_LIMIT + 10; ++n) {
    gfx_0400[0] = 'A' + n % 26;
    gfx_scrollup();
  }
  assert(gfx_history_rows == GFX_HISTORY_LIMIT);
  char before[4096], after[4096];
  modified(SDLK_HOME, KMOD_CTRL | KMOD_SHIFT);
  assert(!kbd_getkey() && !gfx_offset);
  gfx_scroll_view(400);
  gfx_screen_to_text(before, sizeof before);
  gfx_scrollup();
  gfx_screen_to_text(after, sizeof after);
  assert(!strcmp(before, after) && gfx_offset == 399 * cfg_columns);
  modified(SDLK_END, KMOD_META | KMOD_SHIFT);
  assert(!kbd_getkey() && gfx_offset == gfx_maxoffset);
  puts("Signal: 20,000-line scrollback, wrap, held view and return to live passed");
#endif
  /* Simulated calls and the radio panel must not launch a real session. */
  {
    cfg_sound = cfg_modem = 0;
    ModemPlayer p = {0};
    assert(!modem_start(&p, "2125550148", HANDSHAKE));
    ui_apply_option('s', 1);
    assert(cfg_sound && sound_bell >= 0);
    for (int i = 0; i < 12; i++) {
      sound_play_sample(sound_bell);
      assert(modem_start(&p, "2125550148", BUSY_TONE));
      assert(modem_playing(&p));
      modem_stop(&p);
      assert(!modem_playing(&p) && !music_sfx_playing());
    }
    cfg_modem = 1;
    int font = gfx_get_font();
    key(SDLK_ESCAPE, 0);
    assert(modem_connect("127.0.0.1", 1, NULL) && !net_connected() && gfx_get_font() == font);
    cfg_modem = 0;
    switch_tab(SETTINGS);
    select_row(MODEM_FX);
    key(SDLK_SPACE, 32);
    key(SDLK_ESCAPE, 0);
    key(SDLK_F12, 0);
    orbit_show();
    assert(tab == SETTINGS && !cfg_modem && !music_sfx_playing());
    switch_tab(SESSION);
    key(SDLK_w, 'w');
    key(SDLK_SPACE, 32);
    key(SDLK_DOWN, 0);
    key(SDLK_RETURN, 13);
    key(SDLK_ESCAPE, 0);
    key(SDLK_F12, 0);
    orbit_show();
    assert(selected == WAR_DIALER && !music_sfx_playing() && !net_connected());
    key(SDLK_b, 'b');
    key(SDLK_RIGHT, 0);
    key(SDLK_ESCAPE, 0);
    key(SDLK_F12, 0);
    orbit_show();
    RadioInfo r = radio_info();
    assert(selected == BBS_RADIO && r.volume == 45 && r.state == RADIO_OFF);
    puts("Signal: muted launch, repeated modem stop, dial cancel, preview, offline dialer and radio "
         "passed");
  }
  {
    const char *entries[32];
    cfg_transferlog = 0;
    for (int i = 0; i < 36; i++)
      xfer_log_result("send", "/private/folder/a\nname.prg", i, 1000, "ok");
    assert(xfer_recent(entries) == 32 && strstr(entries[0], "35 B") &&
           strstr(entries[0], "a name.prg") && !strstr(entries[0], "private") &&
           !strchr(entries[0], '\n'));
  }
  {
    char module[1024];
    path_build_asset(module, sizeof module, "cgterm.xm");
    assert(music_init_terminal(64));
    assert(!music_play_local("/no/such/module.mod"));
    assert(music_play_local(module) && music_is_playing());
    radio_monitor_local(1);
    SDL_Delay(125);
    float bands[RADIO_BANDS];
    radio_spectrum(bands);
    radio_monitor_local(0);
    music_stop();
    assert(!music_is_playing());
    puts("Signal: local tracker playback and missing media handling passed");
#ifndef WINDOWS
    char local[640];
    snprintf(local, sizeof local, "%s/Media/AA folder/Example.XM", cfg_homedir);
    FILE *source = fopen(module, "rb"), *dest = fopen(local, "wb");
    assert(source && dest);
    for (int c; (c = fgetc(source)) != EOF;)
      assert(fputc(c, dest) == c);
    assert(!ferror(source) && !fclose(source) && !fclose(dest));
    snprintf(local, sizeof local, "%s/Media/AA folder/Broken.it", cfg_homedir);
    dest = fopen(local, "wb");
    assert(dest && fputs("not a module", dest) >= 0 && !fclose(dest));
    key(SDLK_5, '5');
    key(SDLK_RETURN, 13);
    key(SDLK_a, 'a');
    key(SDLK_a, 'a');
    key(SDLK_RETURN, 13);
    key(SDLK_x, 'x');
    key(SDLK_m, 'm');
    key(SDLK_RETURN, 13);
    key(SDLK_ESCAPE, 0);
    signal_radio();
    assert(!strcmp(signal_track(), "Example.XM") && music_is_playing());
    int volume = radio_info().volume;
    key(SDLK_o, 'o');
    key(SDLK_ESCAPE, 0);
    key(SDLK_o, 'o');
    key(SDLK_b, 'b');
    key(SDLK_r, 'r');
    key(SDLK_RETURN, 13);
    key(SDLK_m, 'm');
    key(SDLK_ESCAPE, 0);
    signal_radio();
    assert(!strcmp(signal_track(), "Example.XM") && music_is_playing() && !radio_info().volume);
    key(SDLK_m, 'm');
    key(SDLK_RIGHT, 0);
    key(SDLK_ESCAPE, 0);
    signal_radio();
    assert(radio_info().volume == volume + 5);
    key(SDLK_RETURN, 13);
    key(SDLK_ESCAPE, 0);
    signal_radio();
    assert(!*signal_track() && !music_is_playing());
    puts("Radio: open SID via VSID, browse folders, XM, failed replacement, cancel, mute, volume and "
         "stop passed");
#endif
  }
  {
    static Thumbnail image;
    Uint32 start = 0xffffff80u;
    replay_start(start);
    replay_record(&image, start);
    image.rgb[197][318][2] = 77;
    replay_record(&image, start + 120);
    replay_record(&image, start + 215);
    image.rgb[3][51][0] = 201;
    replay_record(&image, start + 240);
    replay_stop(start + 350);
    assert(replay_length() == 350 && !replay_active());
    assert(!replay_frame(119)->rgb[197][318][2]);
    assert(replay_frame(120)->rgb[197][318][2] == 77 && !replay_frame(239)->rgb[3][51][0]);
    assert(!memcmp(replay_frame(350), &image, sizeof image));
    assert(!replay_frame(32)->rgb[197][318][2]);
    replay_clear();
    assert(!replay_frame(0) && !replay_length());
    replay_start(0);
    replay_record(&image, 1);
    replay_record(&image, 181000);
    assert(!replay_active() && replay_length() == 180000);
    replay_clear();
    puts("Signal: replay timing, rollover, reverse seek, time limit and clear passed");
  }
  {
    char archive[512];
    snprintf(archive, sizeof archive, "%s/test.cgtb", cfg_homedir);
    int before = cfg_numbookmarks;
    static Thumbnail image;
    image.rgb[8][13][2] = 37;
    assert(cfg_update_board(-1, "Library Test", "library.invalid", 2323, DOS_HIGH, 0));
    cfg_favorite[before] = 1;
    assert(thumbnail_save("library.invalid", 2323, &image));
    assert(library_save(archive) && !library_save(archive));
    assert(!cfg_update_board(before, NULL, NULL, 0, 0, 0));
    assert(cfg_update_board(before, NULL, NULL, 0, 0, 1));
    assert(thumbnail_remove("library.invalid", 2323));
    Library *copy = library_load(archive);
    assert(copy && library_count(copy) == before + 1 && library_pictures(copy) >= 1 &&
           library_missing(copy) == 1);
    assert(library_merge(copy, 0) == 1 && cfg_numbookmarks == before + 1 && cfg_favorite[before] &&
           cfg_bookmark_termmode[before] == DOS_HIGH && library_missing(copy) == 0);
    const Thumbnail *restored = thumbnail_load("library.invalid", 2323);
    assert(restored && !memcmp(restored, &image, sizeof image));
    assert(library_merge(copy, 0) == 1 && cfg_numbookmarks == before + 1);
    int language = cfg_language, gallery_mode = cfg_gallery, theme = cfg_theme, mono = cfg_mono_ui,
        crt = cfg_crt;
    cfg_language = (language + 1) % 3;
    cfg_theme = (theme + 1) % SIGNAL_THEME_COUNT;
    cfg_mono_ui = !mono;
    cfg_gallery = !gallery_mode;
    cfg_crt = crt ^ 1;
    assert(library_merge(copy, 0) == 1 && cfg_language != language && cfg_theme != theme &&
           cfg_mono_ui != mono && cfg_gallery != gallery_mode && cfg_crt != crt);
    assert(library_merge(copy, 1) == 1 && cfg_language == language && cfg_theme == theme &&
           cfg_mono_ui == mono && cfg_gallery == gallery_mode && cfg_crt == crt);
    library_free(copy);
    FILE *f = fopen(archive, "r+b");
    assert(f && !fseek(f, 43, SEEK_SET));
    int byte = fgetc(f);
    assert(byte != EOF && !fseek(f, 43, SEEK_SET) && fputc(byte ^ 1, f) != EOF && !fclose(f));
    assert(!library_load(archive));
    assert((f = fopen(archive, "wb")) && fwrite("CGTBOOK1", 1, 8, f) == 8 && !fclose(f));
    assert(!library_load(archive));
    puts("Signal: library export, merge, duplicate, picture and corruption checks passed");
  }
  assert(vice_format("demo file.d64") && vice_format("INTRO.PRG") && vice_format("Disk.d81"));
  assert(!vice_format("../disk.d64") && !vice_format("disk.d64.exe") && !vice_format("disk:run.d64"));
  kbd_focus = FOCUS_TERM;
  drain_window_events();
  gfx_set_zoom(3);
  SDL_Surface *same = SDL_GetVideoSurface();
  int oldzoom = cfg_zoom;
  for (int mode = 0; mode < PROFILE_COUNT; mode++) {
    assert(tabs_prepare(mode, 0));
    const DisplayProfile *p = &profiles[mode];
    assert(cfg_display == mode && cfg_rows == p->rows && cfg_columns == p->columns);
    assert(SDL_GetVideoSurface() == same && oldzoom == cfg_zoom);
    if (mode == DOS_HIGH) {
      const char *seq = "\033[50;80HZ";
      while (*seq)
        ansi_out(*seq++);
      assert(gfx_cursy == 49 && gfx_0400[3999] == 'Z');
      ansi_out(10);
      assert(gfx_cursy == 49 && gfx_0400[3919] == 'Z');
    }
    if (mode == ATARI_800) {
      ansi_out(125);
      ansi_out('X');
      ansi_out(155);
      ansi_out(27);
      ansi_out(125);
      ansi_out(193);
      assert(gfx_0400[0] == 'X' && gfx_0400[40] == 125 && gfx_0400[41] == 193);
      drain_window_events();
      key(SDLK_UP, 0);
      assert(kbd_getkey() == 28);
      key(SDLK_RETURN, 13);
      assert(kbd_getkey() == 155);
    }
    if (p->platform == PLATFORM_AMIGA) {
      ansi_out(0x9b);
      ansi_out('2');
      ansi_out('J');
      ansi_out('A');
      assert(gfx_0400[0] == 'A');
    }
    for (cfg_crt = 0; cfg_crt <= 7; cfg_crt += 7) {
      gfx_set_offset(gfx_maxoffset);
      gfx_vbl();
      Thumbnail shot;
      assert(thumbnail_capture(&shot, same));
    }
    cfg_crt = 0;
  }
  assert(tabs_prepare(C64_ROM, 0));
  puts("Signal: 15 native profiles, fixed window, 50-row scroll, ATASCII, Amiga CSI and CRT passed");
  if (getenv("CGTERM_STRESS")) {
    for (int i = 0; i < 100; i++) {
      switch_tab(i % TABS);
      cfg_language = i % 3;
      if (!(i % 5)) gfx_set_zoom((i % 10) ? 2 : 4);
      key(SDLK_TAB, 0);
      key(SDLK_DOWN, 0);
      key(SDLK_F12, 0);
      orbit_show();
      assert(kbd_focus == FOCUS_TERM && !net_connected());
    }
    puts("Signal: 100 view cycles with language and zoom changes passed");
  }
  puts("Signal: directory, quick dial, keyboard, languages, capture, classic menu and loopback "
       "passed");
#ifndef WINDOWS
  if (shot_dir) shots();
#endif
  return 0;
}
