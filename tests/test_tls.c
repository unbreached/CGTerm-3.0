/* A synthetic PETSCII session over loopback TLS. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <SDL.h>
#include "net.h"
#ifdef main
#undef main
#endif
int cfg_termmode, cfg_columns = 40, cfg_rows = 25;
char cfg_connect_name[128] = "";
void cfg_log_connection(const char *h, int p) { (void)h; (void)p; }
void gfx_set_title(const char *s) { (void)s; }
void gfx_vbl(void) {}
void ansi_reset(void) {}
static void status(int level, char *message) {
  (void)level;
  puts(message);
}
int main(int argc, char **argv) {
  assert(argc == 3);
  assert(!SDL_Init(0));
  int result = net_connect("tls://127.0.0.1", atoi(argv[1]), status);
  if (!atoi(argv[2])) {
    assert(result && !net_is_tls() && !net_connected());
  } else {
    assert(!result && net_is_tls() && net_connected());
    net_send('A');
    net_select_tab(1);
    assert(!net_is_tls() && !net_connected());
    for (int i = 0; i < 500 && net_poll_tab(0) == 0; ++i) usleep(10000);
    net_select_tab(0);
    assert(net_is_tls() && net_connected());
    int c = -1;
    for (int i = 0; i < 500 && c == -1; i++) {
      usleep(10000);
      c = net_receive();
    }
    assert(c == 'Z');
    net_disconnect();
    assert(!net_is_tls() && !net_connected());
  }
  SDL_Quit();
  return 0;
}
