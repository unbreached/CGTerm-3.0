/* Ultimate firmware 3.11+ Ident service, JSON format.
 * Replies are suggestions only. The user chooses an address and performs
 * the REST check separately. Never include a password in discovery. */
#ifdef WINDOWS
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
typedef int SOCKET;
#define INVALID_SOCKET (-1)
#define closesocket close
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "ultimate.h"
#include "net.h"

struct UltimateSearch {
  SOCKET fd;
  Uint32 started;
  char token[24];
};

void ultimate_close_search(UltimateSearch *search) {
  if (!search) return;
  if (search->fd != INVALID_SOCKET) closesocket(search->fd);
  free(search);
}

UltimateSearch *ultimate_find(void) {
  static unsigned sequence;
  if (!net_curl_init()) return NULL; /* Includes Winsock on Windows. */
  UltimateSearch *s = calloc(1, sizeof *s);
  if (!s) return NULL;
  s->fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (s->fd == INVALID_SOCKET) goto fail;
#ifdef WINDOWS
  u_long nb = 1;
  if (ioctlsocket(s->fd, FIONBIO, &nb)) goto fail;
#else
  if (fcntl(s->fd, F_SETFL, O_NONBLOCK) || fcntl(s->fd, F_SETFD, FD_CLOEXEC)) goto fail;
#endif
  int enabled = 1;
  if (setsockopt(s->fd, SOL_SOCKET, SO_BROADCAST, (const char *)&enabled, sizeof enabled)) goto fail;
  struct sockaddr_in dest = {0};
  dest.sin_family = AF_INET;
#ifdef CGTERM_IDENT_TEST
  /* The test binary can only contact its ephemeral loopback fixture. */
  dest.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const char *port = getenv("CGTERM_TEST_IDENT_PORT");
  if (!port) goto fail;
  dest.sin_port = htons(atoi(port));
#else
  dest.sin_addr.s_addr = htonl(INADDR_BROADCAST);
  dest.sin_port = htons(64);
#endif
  s->started = SDL_GetTicks();
  snprintf(s->token, sizeof s->token, "jsoncg%08x%08x", (unsigned)s->started, ++sequence);
  int n = (int)strlen(s->token);
  if (sendto(s->fd, s->token, n, 0, (struct sockaddr *)&dest, sizeof dest) != n) goto fail;
  return s;
fail:
  ultimate_close_search(s);
  return NULL;
}

/* Return 1 while listening, 0 after the deadline and -1 on socket error.
 * Bound work per frame even on a noisy network. */
int ultimate_collect(UltimateSearch *s, UltimateList *list) {
  if (!s || !list) return -1;
  if (SDL_GetTicks() - s->started >= 2000) return 0;
  for (int i = 0; i < 16; i++) {
    struct sockaddr_in from = {0};
    socklen_t len = sizeof from;
    char buf[2048];
    int n = (int)recvfrom(s->fd, buf, sizeof buf, 0, (struct sockaddr *)&from, &len);
    if (n < 0) {
#ifdef WINDOWS
      int err = WSAGetLastError();
      if (err == WSAEMSGSIZE) continue;
      return err == WSAEWOULDBLOCK ? 1 : -1;
#else
      return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ? 1 : -1;
#endif
    }
    if (!n || n >= (int)sizeof buf) continue;
    if (!buf[n - 1]) --n;
    if (memchr(buf, 0, n)) continue;
    buf[n] = 0;
    char ip[16];
    unsigned a = ntohl(from.sin_addr.s_addr);
    snprintf(ip, sizeof ip, "%u.%u.%u.%u", a >> 24, (a >> 16) & 255, (a >> 8) & 255, a & 255);
    ultimate_ident_reply(list, s->token + 4, ip, buf);
  }
  return 1;
}
