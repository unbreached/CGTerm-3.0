/* Exercise the complete terminal loop, including the paste queue and local
 * echo, with a known test script. Only the two input calls are scripted. */
#include <assert.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <SDL.h>
#ifdef main
#undef main
#endif
#define main run_terminal
#define orbit_show scripted_directory
#define kbd_getkey scripted_input
#include "../src/cgterm.c"
#undef main
#undef orbit_show
#undef kbd_getkey
extern void orbit_show(void);

static int listener, peer;
static char log_path[512];

/* DNS polling consumes keys before the confirm dialog. Inject the
 * deliberate answer from a timer after the local dial completes. */
static Uint32 approve(Uint32 interval) {
  SDL_Event ev = {0};
  (void)interval;
  ev.type = SDL_KEYDOWN;
  ev.key.keysym.sym = SDLK_y;
  SDL_PushEvent(&ev);
  return 0;
}

void scripted_directory(void) {
  SDL_Event ev;
  struct sockaddr_in addr;
  socklen_t len = sizeof(addr);
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  listener = socket(AF_INET, SOCK_STREAM, 0);
  assert(listener >= 0);
  assert(bind(listener, (struct sockaddr *)&addr, len) == 0);
  assert(getsockname(listener, (struct sockaddr *)&addr, &len) == 0);
  assert(listen(listener, 1) == 0);
  assert(cfg_numbookmarks > 0);
  assert(!cfg_check_updates && releases_state() == RELEASE_IDLE);
  assert(cfg_zoom == 2 && !gfx_status_enabled() && !cfg_splash);
  free(cfg_bookmark_host[0]);
  cfg_bookmark_host[0] = strdup("127.0.0.1");
  cfg_bookmark_port[0] = ntohs(addr.sin_port);
  assert(cfg_set_bookmark_note(cfg_bookmark_host[0], cfg_bookmark_port[0], "login=s:sample;cr"));
  cfg_localecho = 1;
  cfg_user_file(log_path, sizeof(log_path), "script-test.log");
  assert(session_capture_open(log_path));
  memset(&ev, 0, sizeof(ev));
  ev.type = SDL_KEYDOWN;
  ev.key.keysym.sym = SDLK_RETURN;
  assert(SDL_PushEvent(&ev) == 0);
  cfg_modem = 0;
  assert(SDL_InitSubSystem(SDL_INIT_TIMER) == 0);
  assert(SDL_SetTimer(750, approve) == 0);
  alarm(15);
  orbit_show();
  alarm(0);
  assert(net_connected() && login_active());
  peer = accept(listener, NULL, NULL);
  assert(peer >= 0);
}

int scripted_input(void) {
  static int control;
  char data[1024];
  FILE *f;
  assert(timer_get_ticks() < 15000);
  if (login_active() || clipboard_paste_pending()) return 0;
  if (!control++) {
    assert(!session_capture_active());
    assert(session_capture_open(log_path));
    return 'K';
  } /* Ordinary typing should still echo. */
  net_hangup();
  session_capture_close();
  assert(recv(peer, data, 8, MSG_WAITALL) == 8);
  assert(memcmp(data, "SAMPLE\rK", 8) == 0);
  close(peer);
  close(listener);
  f = fopen(log_path, "rb");
  assert(f);
  data[fread(data, 1, sizeof(data) - 1, f)] = 0;
  fclose(f);
  assert(strstr(data, "] K") && !strstr(data, "SAMPLE"));
  assert(gfx_cursx == 1 && gfx_cursy == 0);
  puts("Signal: loopback received the script, only manual input reached local echo and capture");
  exit(0);
}

#ifdef __APPLE__
#define main SDL_main
#endif
int main(int argc, char **argv) {
  char *args[] = {argv[0], "-s", NULL};
  (void)argc;
  assert(getenv("CGTERM_TEST_HOME"));
  assert(setenv("HOME", getenv("CGTERM_TEST_HOME"), 1) == 0);
  char path[512];
  assert(!unsetenv("CGTERM_SIGNAL_SYSTEM_CONFIG"));
  cfg_signal_profile = 1;
  assert(!cfg_init(argv[0]));
  cfg_user_file(path, sizeof path, "cgtermrc");
  FILE *profile=fopen(path,"w");
  assert(profile);
  fputs("zoom = 2\nstatusline = no\nsplash = no\ncheckupdates = 0\n",profile);
  assert(!fclose(profile));
  return run_terminal(2, args);
}
