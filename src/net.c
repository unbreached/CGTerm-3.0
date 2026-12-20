#include <sys/types.h>
#if defined(__WIN32__) || defined(WINDOWS)
# ifndef _WIN32_WINNT
#  define _WIN32_WINNT 0x0601   /* getaddrinfo / getnameinfo */
# endif
# include <winsock2.h>
# include <ws2tcpip.h>
#else
# include <sys/socket.h>
# include <netinet/in.h>
# include <arpa/inet.h>
# include <netdb.h>
# include <unistd.h>
#endif

#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <ctype.h>
#include <errno.h>
#include <time.h>
#include <signal.h>
#include <stdlib.h>
#include <SDL.h>
#include <curl/curl.h>
#include <SDL_thread.h>
#include "net.h"
#include "config.h"
#include "gfx.h"
#include "ansi.h"

#if defined(__WIN32__) || defined(WINDOWS)
/* Windows (socklen_t comes from ws2tcpip.h) */
#define WOULDBLOCK() (WSAGetLastError() == WSAEWOULDBLOCK)
#define CLOSESOCKET(s)  closesocket(s)
#else
/* Unix */
typedef int SOCKET;
#ifndef INVALID_SOCKET
#define INVALID_SOCKET -1
#endif
#define WOULDBLOCK() (errno == EWOULDBLOCK || errno == EAGAIN)
#define CLOSESOCKET(s)  close(s)
#endif

/* Linux: suppress SIGPIPE per call; macOS/BSD use SO_NOSIGPIPE at connect time;
 * both additionally ignore SIGPIPE process-wide (see net_connect). */
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif

#include "tab_limits.h"
#define ISCONNECTED() (stream->conn != INVALID_SOCKET)
#define BUFSIZE 1024
#if defined(__WIN32__) || defined(WINDOWS)
int winsockstarted = 0;
#endif
int net_user_hangup;
enum { TN_DATA = 0, TN_IAC, TN_OPT, TN_SB_OPT, TN_SB_DATA };

/* Each tab owns its transport, unread bytes and partially received Telnet
 * commands. Only the foreground stream may trigger application callbacks. */
typedef struct {
  SOCKET conn;
  CURL *tls;
  void (*net_status)(int, char *);
  unsigned char buffer[64 * BUFSIZE];
  int offset, buflen, eof;
  /* During desktop and tab idle time, parse only Telnet framing. Keep
   * application bytes separate so a resumed transfer never sees IAC twice. */
  unsigned char ready[64 * BUFSIZE], replies[4096];
  unsigned first, pending, reply_len;
  int columns, rows, ansi;
  int tn_offered_ttype, tn_offered_naws, tn_offered_sga, tn_naws_agreed;
  int tn_state;
  int tn_cmd;          /* WILL/WONT/DO/DONT while in TN_OPT */
  int tn_sb_opt;       /* subnegotiation option while in TN_SB_* */
  int tn_sb_prev;      /* previous byte, for detecting IAC SE */
  int tn_sb_iter;      /* subnegotiation byte counter (abuse cap) */
  int net_telnet_seen; /* peer negotiated Telnet -> escape outgoing 0xFF,
                                     un-escape incoming IAC IAC (also in raw mode) */
  int tn_pushback;    /* one byte held back for the next read (raw-peer 0xFF) */
  int tn_data_bytes;   /* data bytes delivered since connect (detection window) */
  int tn_replies;      /* negotiation replies sent this connection (flood cap) */
  int tn_sb_first;    /* first data byte of the current subnegotiation */
} NetStream;

static NetStream streams[MAX_BOARD_TABS] = {
  { .conn = INVALID_SOCKET, .tn_pushback = -1 }
};
static NetStream *stream = streams;
static int servicing;

static void remember_geometry(void) {
  stream->columns = cfg_columns;
  stream->rows = cfg_rows;
  stream->ansi = cfg_termmode == 1;
}
static int initialized_slots[MAX_BOARD_TABS] = {1};

void net_select_tab(int slot) {
  if ((unsigned)slot >= MAX_BOARD_TABS) return;
  stream = &streams[slot];
  if (!initialized_slots[slot]) {
    stream->conn = INVALID_SOCKET;
    stream->tn_pushback = -1;
    initialized_slots[slot] = 1;
  }
}

/* Called whenever a connection starts or ends, so the application can drop
 * anything still queued for the old peer (paste queue, login script). Left
 * NULL by programs that have no such state (cgchat, the tests). */
void (*net_session_reset_hook)(void) = NULL;

/* libcurl owns the verified TLS socket. CONNECT_ONLY performs the handshake
 * without an HTTP request, leaving the Telnet and transfer layers unchanged. */
int net_is_tls(void) { return stream->tls != NULL && ISCONNECTED(); }

static int tls_progress(void *arg, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d) {
  SDL_Event ev;
  (void)arg; (void)a; (void)b; (void)c; (void)d;
  while (SDL_PollEvent(&ev)) {
    if (ev.type == SDL_QUIT) exit(0);
    if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) return 1;
  }
  gfx_vbl();
  return 0;
}

static void tls_cleanup(void) {
  for (int i = 0; i < MAX_BOARD_TABS; ++i)
    if (streams[i].tls) curl_easy_cleanup(streams[i].tls);
  curl_global_cleanup();
}

/* Initialize on the UI thread, before the radio worker can start. */
int net_curl_init(void) {
  static int initialized;
  if (!initialized) {
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) return 0;
    initialized = 1;
    atexit(tls_cleanup);
  }
  return 1;
}

static int tls_connect(const char *host, int port) {
  char url[320];
  curl_socket_t socket_fd = CURL_SOCKET_BAD;
  CURLcode result = CURLE_FAILED_INIT;
  CURL *handle = NULL;
  /* Only a hostname or IP literal is accepted here. Never let a userinfo,
   * alternate scheme, embedded port or URL path change the requested peer. */
  if (!host[0] || strlen(host) > 249 || port < 1 || port > 65535 ||
      strspn(host,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._:") != strlen(host))
    goto fail;
  if (strchr(host, ':')) {
    struct in6_addr ip;
    if (inet_pton(AF_INET6, host, &ip) != 1) goto fail;
    snprintf(url,sizeof url,"https://[%s]:%d/",host,port);
  } else {
    snprintf(url,sizeof url,"https://%s:%d/",host,port);
  }
  if (!net_curl_init()) goto fail;
  handle = curl_easy_init();
  if (!handle) goto fail;
#define SET_TLS(option, value) do { if (curl_easy_setopt(handle,option,value) != CURLE_OK) goto fail; } while (0)
  SET_TLS(CURLOPT_URL,url);
  SET_TLS(CURLOPT_CONNECT_ONLY,1L);
  SET_TLS(CURLOPT_SSL_VERIFYPEER,1L);
  SET_TLS(CURLOPT_SSL_VERIFYHOST,2L);
  SET_TLS(CURLOPT_SSLVERSION,(long)CURL_SSLVERSION_TLSv1_2);
  SET_TLS(CURLOPT_SSL_ENABLE_ALPN,0L);
  SET_TLS(CURLOPT_NOSIGNAL,1L);
#ifndef CGTERM_CURL_NO_PROXY
  SET_TLS(CURLOPT_PROXY,"");
#endif
  SET_TLS(CURLOPT_TIMEOUT_MS,15000L);
  SET_TLS(CURLOPT_NOPROGRESS,0L);
  SET_TLS(CURLOPT_XFERINFOFUNCTION,tls_progress);
#ifdef CGTERM_TLS_TEST
  if (getenv("CGTERM_TEST_CA")) SET_TLS(CURLOPT_CAINFO,getenv("CGTERM_TEST_CA"));
#endif
  if (stream->net_status) stream->net_status(0,"Verifying TLS...");
  result = curl_easy_perform(handle);
  if (result != CURLE_OK || curl_easy_getinfo(handle,CURLINFO_ACTIVESOCKET,&socket_fd) != CURLE_OK ||
      socket_fd == CURL_SOCKET_BAD) goto fail;
#ifndef WINDOWS
  if (socket_fd >= FD_SETSIZE) goto fail;
#endif
  /* Handshake cancellation owns the event queue only while dialing. */
  SET_TLS(CURLOPT_NOPROGRESS,1L);
  stream->conn = socket_fd;
#undef SET_TLS
  stream->tls = handle;
  return 0;
fail:
  if (handle) curl_easy_cleanup(handle);
  if (stream->net_status) stream->net_status(2,result == CURLE_ABORTED_BY_CALLBACK ? "Cancelled" :
                           result == CURLE_PEER_FAILED_VERIFICATION ? "TLS certificate not trusted" :
                           "TLS connection failed");
  return 1;
}

/* A Telnet server negotiates at the very start of the connection. A raw
 * C64 board never does, but its PETSCII art can contain pi (0xFF) followed
 * by a graphics byte 0xFA-0xFE, which looks exactly like IAC SB/WILL/WONT/
 * DO/DONT. Honouring that latched Telnet mode for the rest of the session
 * and corrupted every later binary transfer (outgoing 0xFF doubled,
 * incoming 0xFF pairs eaten). So in PETSCII mode a first negotiation is
 * only believed inside this many data bytes from connect. */
#define TN_DETECT_WINDOW 512
/* ANSI art has the same problem with CP437 0xFF (a blank) in front of
 * 0xFA-0xFE, so ANSI mode gets a window too. It is wider because ANSI
 * boards are usually behind Telnet, and a real Telnet server answers the
 * offer this client sends at connect long before this much text. */
#define TN_DETECT_WINDOW_ANSI 4096
#define TN_MAX_REPLIES 256

static int tn_may_start(void) {
  return stream->net_telnet_seen ||
         stream->tn_data_bytes < ((servicing ? stream->ansi : cfg_termmode == 1) ? TN_DETECT_WINDOW_ANSI : TN_DETECT_WINDOW);
}

static void net_reset_telnet(void) {
  remember_geometry();
  stream->first = stream->pending = stream->reply_len = 0;
  stream->tn_state = TN_DATA;
  stream->tn_cmd = stream->tn_sb_opt = stream->tn_sb_prev = stream->tn_sb_iter = 0;
  stream->net_telnet_seen = 0;
  stream->tn_pushback = -1;
  stream->tn_data_bytes = 0;
  stream->tn_replies = 0;
  stream->tn_sb_first = -1;
}

static signed int net_raw_byte(void);

/* Write n bytes, coping with the non-blocking socket: a short write or
 * EAGAIN (peer not reading, kernel buffer full) waits for writability
 * instead of silently dropping the bytes - a dropped byte inside a Punter
 * or XMODEM block corrupts the transfer. Hard errors disconnect. */
static int write_all(const unsigned char *p, int n) {
  int total = 0;
  Uint32 last_progress = SDL_GetTicks();

  if (!ISCONNECTED()) {
    return 0;
  }
  while (total < n) {
    int r, retry;
    if (stream->tls) {
      size_t sent = 0;
      CURLcode rc = curl_easy_send(stream->tls, p + total, n - total, &sent);
      r = rc == CURLE_OK ? (int)sent : -1;
      retry = rc == CURLE_AGAIN;
    } else {
      r = (int)send(stream->conn, (const char *)p + total, n - total, SEND_FLAGS);
      retry = r < 0 && (WOULDBLOCK() || errno == EINTR);
    }
    if (r > 0) {
      total += r;
      last_progress = SDL_GetTicks();
      continue;
    }
    if (retry) {
      /* Wait in short slices and keep the window alive. A slow bridge
       * (tcpser at 1200 baud) can take many seconds to drain a kernel
       * buffer during an upload; only 30 s without a single byte going
       * out is a dead peer. */
      int writable = 0;
      while (SDL_GetTicks() - last_progress < 30000 && ISCONNECTED()) {
        fd_set wfds;
        struct timeval tv;
        FD_ZERO(&wfds);
        FD_SET(stream->conn, &wfds);
        tv.tv_sec = 0;
        tv.tv_usec = 100000;
        int ready = select((int)stream->conn + 1, NULL, &wfds, NULL, &tv);
        if (ready < 0 && errno != EINTR) break;
        if (ready > 0) {
          if (stream->tls) SDL_Delay(1);
          writable = 1;
          break;
        }
        gfx_vbl();
      }
      if (writable) {
        continue;
      }
      if (!ISCONNECTED()) {
        return 0;
      }
      if (stream->net_status) stream->net_status(2, "Send timed out");
      net_disconnect();
      return 0;
    }
    if (stream->net_status) stream->net_status(2, "Send failed");
    net_disconnect();
    return 0;
  }
  return 1;
}


/* Protocol replies have priority over the next user write. The maximum
 * reply is ten bytes and negotiation is capped at 256 replies per call. */
static int net_write(const unsigned char *p, int n) {
  if (servicing) {
    if ((unsigned)n > sizeof stream->replies - stream->reply_len) {
      stream->eof = 1;
      return 0;
    }
    memcpy(stream->replies + stream->reply_len, p, n);
    stream->reply_len += n;
    return 1;
  }
  if (stream->reply_len) {
    if (!write_all(stream->replies, stream->reply_len)) return 0;
    stream->reply_len = 0;
  }
  return write_all(p, n);
}

/* Never let a stalled sender block the foreground. */
static void flush_replies(NetStream *s) {
  if (!s->reply_len || s->eof) return;
  int n;
  if (s->tls) {
    size_t sent = 0;
    CURLcode rc = curl_easy_send(s->tls, s->replies, s->reply_len, &sent);
    if (rc == CURLE_AGAIN) return;
    n = rc == CURLE_OK ? (int)sent : -1;
  } else {
    n = (int)send(s->conn, (const char *)s->replies, s->reply_len, SEND_FLAGS);
    if (n < 0 && (WOULDBLOCK() || errno == EINTR)) return;
  }
  if (n <= 0) { s->eof = 1; return; }
  s->reply_len -= n;
  memmove(s->replies, s->replies + n, s->reply_len);
}

static void net_send_naws_sb(void) {
  unsigned char naws[9] = {0xFF, 0xFA, 0x1F,
    0, (unsigned char)(servicing ? stream->columns : cfg_columns),
    0, (unsigned char)(servicing ? stream->rows : cfg_rows),
    0xFF, 0xF0};
  net_write(naws, 9);
}

/* Called after a 40/80 column switch: tell a Telnet board the new size. */
void net_send_naws(void) {
  if (ISCONNECTED() && stream->net_telnet_seen && stream->tn_naws_agreed) {
    net_send_naws_sb();
  }
}

static void net_address_string(const struct sockaddr *sa, socklen_t len, char *out, size_t outsz) {
  if (getnameinfo(sa, len, out, (socklen_t)outsz, NULL, 0, NI_NUMERICHOST) != 0) {
    snprintf(out, outsz, "?");
  }
}

/* Text for a socket error. Winsock does not set errno and strerror() knows
 * nothing about WSA codes, so Windows users saw "No error" for a refused
 * connection. */
static const char *net_errstr(int err) {
#if defined(__WIN32__) || defined(WIN32) || defined(WINDOWS)
  static char buf[48];
  switch (err) {
  case WSAECONNREFUSED: return "Connection refused";
  case WSAETIMEDOUT:    return "Connection timed out";
  case WSAENETUNREACH:  return "Network unreachable";
  case WSAEHOSTUNREACH: return "Host unreachable";
  case WSAECONNRESET:   return "Connection reset by peer";
  case WSAECONNABORTED: return "Connection aborted";
  case WSAENETDOWN:     return "Network is down";
  case 0:               return "Connection failed";
  default:
    snprintf(buf, sizeof(buf), "Socket error %d", err);
    return buf;
  }
#else
  return err ? strerror(err) : "Connection failed";
#endif
}

static int net_lasterr(void) {
#if defined(__WIN32__) || defined(WIN32) || defined(WINDOWS)
  return WSAGetLastError();
#else
  return errno;
#endif
}

/* ---- Hostname lookup on a worker thread ----
 * getaddrinfo() can block for the whole resolver timeout (tens of seconds
 * with a dead DNS server). Run on the UI thread it froze the window with no
 * way to cancel, and again on every automatic redial. The job is heap
 * allocated and owned by whoever finishes last: if the user cancels, the
 * thread frees it when the lookup finally returns. */
typedef struct {
  char host[256];
  char port[16];
  struct addrinfo hints;
  struct addrinfo *result;
  int rc;
  int done;
  int abandoned;
  SDL_mutex *lock;
} ResolveJob;

static int net_resolve_thread(void *arg) {
  ResolveJob *job = (ResolveJob *)arg;
  struct addrinfo *res = NULL;
  int rc = getaddrinfo(job->host, job->port, &job->hints, &res);
  int abandoned;

  SDL_mutexP(job->lock);
  job->rc = rc;
  job->result = res;
  job->done = 1;
  abandoned = job->abandoned;
  SDL_mutexV(job->lock);
  if (abandoned) {
    if (res) freeaddrinfo(res);
    SDL_DestroyMutex(job->lock);
    free(job);
  }
  return 0;
}

/* Returns 0 with *out set, 1 on failure, 2 if the user pressed ESC. */
static int net_resolve(const char *host, const char *port, const struct addrinfo *hints, struct addrinfo **out) {
  ResolveJob *job = calloc(1, sizeof(*job));
  SDL_Thread *th;
  int rc;
  int cancel = 0;

  *out = NULL;
  if (!job) return 1;
  snprintf(job->host, sizeof(job->host), "%s", host);
  snprintf(job->port, sizeof(job->port), "%s", port);
  job->hints = *hints;
  job->lock = SDL_CreateMutex();
  th = job->lock ? SDL_CreateThread(net_resolve_thread, job) : NULL;
  if (!th) {
    /* no thread available: fall back to the blocking call */
    if (job->lock) SDL_DestroyMutex(job->lock);
    free(job);
    return (getaddrinfo(host, port, hints, out) != 0 || *out == NULL) ? 1 : 0;
  }

  for (;;) {
    SDL_Event ev;
    int done;

    SDL_mutexP(job->lock);
    done = job->done;
    SDL_mutexV(job->lock);
    if (done) break;

    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) exit(0);
      if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) cancel = 1;
    }
    if (cancel) {
      SDL_mutexP(job->lock);
      if (!job->done) {
        job->abandoned = 1;      /* the thread cleans up when it returns */
        SDL_mutexV(job->lock);
        return 2;
      }
      SDL_mutexV(job->lock);
      break;
    }
    gfx_vbl();
    SDL_Delay(20);
  }

  SDL_WaitThread(th, NULL);
  rc = job->rc;
  *out = job->result;
  SDL_DestroyMutex(job->lock);
  free(job);
  if (cancel) {
    /* ESC arrived just as the lookup finished: it is still a cancel */
    if (*out) { freeaddrinfo(*out); *out = NULL; }
    return 2;
  }
  if (rc != 0 || *out == NULL) {
    if (*out) { freeaddrinfo(*out); *out = NULL; }
    return 1;
  }
  return 0;
}

/* Non-blocking connect to one address with a 10 s limit and ESC to cancel.
 * Returns 0 connected (conn set), 1 failed (conn closed), 2 cancelled. */
static int net_try_connect(const struct addrinfo *ai) {
  char addrstr[64];
  char msg[128];

  if ((stream->conn = socket(ai->ai_family, SOCK_STREAM, 0)) == INVALID_SOCKET) {
    return 1;
  }
#ifndef WINDOWS
  if (stream->conn >= FD_SETSIZE) {
    CLOSESOCKET(stream->conn);
    stream->conn = INVALID_SOCKET;
    return 1;
  }
#endif
#ifdef SO_NOSIGPIPE
  {
    int one = 1;
    setsockopt(stream->conn, SOL_SOCKET, SO_NOSIGPIPE, (const void *)&one, sizeof(one));
  }
#endif
  net_address_string(ai->ai_addr, (socklen_t)ai->ai_addrlen, addrstr, sizeof(addrstr));
  snprintf(msg, sizeof(msg), "Connecting to %s...", addrstr);
  if (stream->net_status) stream->net_status(0, msg);

  {
#if defined(__WIN32__) || defined(WIN32) || defined(WINDOWS)
    u_long nb = 1;
    ioctlsocket(stream->conn, FIONBIO, &nb);
#else
    fcntl(stream->conn, F_SETFL, O_NONBLOCK);
#endif
  }

  if (connect(stream->conn, ai->ai_addr, (socklen_t)ai->ai_addrlen) < 0) {
#if defined(__WIN32__) || defined(WIN32) || defined(WINDOWS)
    int inprogress = (WSAGetLastError() == WSAEWOULDBLOCK);
#else
    int inprogress = (errno == EINPROGRESS || errno == EINTR);
#endif
    if (!inprogress) {
      /* Immediate failure (network unreachable, no route, ...) */
      if (stream->net_status) stream->net_status(2, (char *)net_errstr(net_lasterr()));
      CLOSESOCKET(stream->conn);
      stream->conn = INVALID_SOCKET;
      return 1;
    }
  }

  /* Poll with select() — 10 second timeout, check ESC every 200ms */
  {
    fd_set wfds, efds;
    struct timeval tv;
    int elapsed = 0;

    while (elapsed < 10000) {
      SDL_Event ev;

      FD_ZERO(&wfds);
      FD_SET(stream->conn, &wfds);
      FD_ZERO(&efds);
      FD_SET(stream->conn, &efds);   /* Winsock reports a failed connect here */
      tv.tv_sec = 0;
      tv.tv_usec = 200000;  /* 200ms */

      if (select((int)stream->conn + 1, NULL, &wfds, &efds, &tv) > 0) {
        int err = 0;
        socklen_t errlen = sizeof(err);
        getsockopt(stream->conn, SOL_SOCKET, SO_ERROR, (void *)&err, &errlen);
        if (err == 0 && !FD_ISSET(stream->conn, &efds)) {
          return 0;
        }
        /* Connect failed: say why (refused, unreachable, ...) */
        if (stream->net_status) stream->net_status(2, (char *)net_errstr(err));
        CLOSESOCKET(stream->conn);
        stream->conn = INVALID_SOCKET;
        return 1;
      }

      elapsed += 200;

      /* Pump SDL events — check for ESC to cancel */
      while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) exit(0);
        if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) {
          CLOSESOCKET(stream->conn);
          stream->conn = INVALID_SOCKET;
          if (stream->net_status) stream->net_status(2, "Cancelled");
          return 2;
        }
      }

      /* Update screen so it doesn't look frozen */
      gfx_vbl();
    }
  }

  CLOSESOCKET(stream->conn);
  stream->conn = INVALID_SOCKET;
  if (stream->net_status) stream->net_status(2, "Connection timed out");
  return 1;
}


int net_connect(const char *host, int port, void (*status)(int, char *)) {
  struct addrinfo hints, *result = NULL, *ai;
  char port_str[16];
  int pass, rc = 1;
#if defined(__WIN32__) || defined(WINDOWS)
  WSADATA wsaData;
#endif

  /* Reject NULL/empty host before any string indexing. */
  if (host == NULL || host[0] == 0) {
    if (status) status(2, "No host specified");
    return(1);
  }
  /* Never leak an existing connection (modem pre-flight fallbacks, redial). */
  if (ISCONNECTED()) {
    net_disconnect();
  }
  if (net_session_reset_hook) net_session_reset_hook();
#if !defined(__WIN32__) && !defined(WINDOWS)
  /* A write to a socket the peer already reset must not kill the process. */
  signal(SIGPIPE, SIG_IGN);
#endif
#if defined(__WIN32__) || defined(WINDOWS)
  if (!winsockstarted) {
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
      printf("WinSock startup failed\n");
      return(1);
    }
    atexit((void (*)(void))WSACleanup);
    winsockstarted = 1;
  }
#endif
  stream->net_status = status;

  stream->buflen = 0;
  stream->offset = stream->eof = 0;
  net_reset_telnet();
  stream->tn_offered_ttype = stream->tn_offered_naws = stream->tn_offered_sga = 0;
  stream->tn_naws_agreed = 0;
  ansi_reset();   /* fresh escape-parser state for the new session */

  if (!strncmp(host,"tls://",6)) {
    if (tls_connect(host + 6, port)) return 1;
    goto connected;
  }

  /* Resolve every address of the host (IPv4 and IPv6). Literal addresses
   * resolve too, so "c64node1" and "::1" both work. */
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
#ifdef AI_ADDRCONFIG
  hints.ai_flags = AI_ADDRCONFIG;   /* only families we actually have */
#endif
  snprintf(port_str, sizeof(port_str), "%d", port);
  if (stream->net_status) stream->net_status(0, "Resolving...");
  {
    int rr = net_resolve(host, port_str, &hints, &result);
    if (rr != 0) {
      if (stream->net_status) stream->net_status(2, rr == 2 ? "Cancelled" : "Hostname resolution failed");
      return(1);
    }
  }

  /* IPv4 first: most boards are IPv4-only and a stale AAAA record is a
   * common way to wait out a 10 s timeout for nothing. Then IPv6. */
  for (pass = 0; pass < 2 && rc != 0; pass++) {
    int want = (pass == 0) ? AF_INET : AF_INET6;
    for (ai = result; ai && rc != 0; ai = ai->ai_next) {
      if (ai->ai_family != want) continue;
      rc = net_try_connect(ai);
      if (rc == 2) {   /* ESC */
        freeaddrinfo(result);
        return(1);
      }
    }
  }
  freeaddrinfo(result);
  if (rc != 0) {
    return(1);
  }

connected:
  net_user_hangup = 0;
  if (stream->net_status) stream->net_status(1, "Connected");
  cfg_log_connection(host, port);
  {
    char wintitle[128];
    if (cfg_connect_name[0]) {
      snprintf(wintitle, sizeof(wintitle), "CGTerm - %s [CONNECTED]", cfg_connect_name);
    } else {
      snprintf(wintitle, sizeof(wintitle), "CGTerm - %s:%d [CONNECTED]", host, port);
    }
    gfx_set_title(wintitle);
  }

  /* In ANSI mode the board is a Telnet server: offer terminal type and
   * window size and ask for suppress-go-ahead up front (what SyncTERM and
   * friends do), so boards that never ask still get the right size and
   * type. PETSCII boards are often raw TCP, where IAC bytes would print as
   * garbage, so nothing is sent unasked there. */
  if (cfg_termmode == 1) {
    unsigned char offer[12] = {0xFF, 0xFB, 0x18,   /* WILL TERMINAL-TYPE */
                               0xFF, 0xFB, 0x1F,   /* WILL NAWS */
                               0xFF, 0xFD, 0x03,   /* DO SUPPRESS-GO-AHEAD */
                               0xFF, 0xFB, 0x03};  /* WILL SUPPRESS-GO-AHEAD */
    if (!net_write(offer, 12)) return 1;
    stream->tn_offered_ttype = stream->tn_offered_naws = stream->tn_offered_sga = 1;
  }
  return(0);
}


/* Nonblocking read. Background tabs take at most one chunk per frame.
 * Once the buffer fills, TCP flow control takes over. Never run login,
 * transfer detection or display code on behalf of an inactive peer. */
static int fill_stream(NetStream *s) {
  int n, room = (int)sizeof(s->buffer) - s->buflen;
  if (s->eof) return -2;
  if (!room) return -1;
  if (room > BUFSIZE) room = BUFSIZE;
  if (s->offset) {
    if (s->buflen) memmove(s->buffer, s->buffer + s->offset, s->buflen);
    s->offset = 0;
  }
  unsigned char *dst = s->buffer + s->buflen;
  if (s->tls) {
    size_t received = 0;
    CURLcode rc = curl_easy_recv(s->tls, dst, room, &received);
    if (rc == CURLE_AGAIN) return -1;
    n = rc == CURLE_OK ? (int)received : 0;
  } else {
    n = recv(s->conn, (char *)dst, room, 0);
    if (n < 0 && (WOULDBLOCK() || errno == EINTR)) return -1;
    if (n < 0 && !servicing && s == stream && s->net_status)
      s->net_status(2, (char *)net_errstr(net_lasterr()));
  }
  if (n <= 0) {
    s->eof = 1;
    return -2;
  }
  s->buflen += n;
  return n;
}

static signed int net_telnet_byte(void);

/* Called on the SDL thread. No application callback or blocking write is
 * allowed while the parser points at another tab. Raw boards stay byte-exact
 * until the peer actually starts a Telnet negotiation. */
static int service_stream(NetStream *s) {
  if (s->conn == INVALID_SOCKET) return -1;
  NetStream *active = stream;
  servicing = 1;
  stream = s;
  if (s->pending < sizeof s->ready && (!s->net_telnet_seen || s->buflen < BUFSIZE)) fill_stream(s);
  for (int i = 0; i < BUFSIZE && s->pending < sizeof s->ready && s->buflen; ++i) {
    if (!s->net_telnet_seen && s->tn_state == TN_DATA) {
      const unsigned char *p = s->buffer + s->offset;
      if (s->tn_pushback >= 0 || !tn_may_start() || s->buflen < 2 ||
          p[0] != 255 || p[1] < 250 || p[1] > 254) break;
    }
    int c = net_telnet_byte();
    if (c < 0) break;
    s->ready[(s->first + s->pending++) % sizeof s->ready] = (unsigned char)c;
  }
  flush_replies(s);
  stream = active;
  servicing = 0;
  return s->eof ? -1 : (s->pending || s->buflen);
}

int net_poll_tab(int slot) {
  if ((unsigned)slot >= MAX_BOARD_TABS || !initialized_slots[slot] || &streams[slot] == stream) return -1;
  return service_stream(&streams[slot]);
}

void net_snapshot_geometry(void) { remember_geometry(); }

void net_poll_desktop(void) {
  remember_geometry();
  service_stream(stream);
}

static int queued_byte(void) {
  --stream->pending;
  int c = stream->ready[stream->first];
  stream->first = (stream->first + 1) % sizeof stream->ready;
  return c;
}

static signed int net_raw_byte(void) {
  if (stream->tn_pushback >= 0) {
    int c = stream->tn_pushback;
    stream->tn_pushback = -1;
    return c;
  }
  if (!ISCONNECTED()) return -2;
  if (!stream->buflen) {
    if (servicing) return -1;
    int n = fill_stream(stream);
    if (n == -2) net_disconnect();
    if (n < 0) return n;
  }
  --stream->buflen;
  return stream->buffer[stream->offset++];
}


/* Byte receive for file transfer protocols. On a peer that never negotiated
 * Telnet every byte (including 0xFF) is passed through untouched. On a
 * Telnet peer the IAC layer is still applied, because such a server sends a
 * data byte 0xFF as IAC IAC and may inject option negotiation mid-stream;
 * passing those through raw corrupts Punter/XMODEM blocks (and is the
 * mirror image of net_send(), which doubles outgoing 0xFF on such links). */
signed int net_receive_raw(void) {
  flush_replies(stream);
  if (stream->pending) return queued_byte();
  if (stream->net_telnet_seen) {
    return net_telnet_byte();
  }
  if (stream->tn_state == TN_IAC) {
    /* The terminal loop read a 0xFF as the last byte before a transfer
     * started and is waiting to see what follows. On a raw board it is
     * data: hand it over now, in order, not after the transfer. */
    stream->tn_state = TN_DATA;
    return 0xFF;
  }
  return net_raw_byte();
}


signed int net_receive(void) {
  flush_replies(stream);
  if (stream->pending) return queued_byte();
  return net_telnet_byte();
}


static signed int net_telnet_byte(void) {
  signed int c;
  int work = 0;

  for (;;) {
    /* Bound the work done per call. A peer that streams only Telnet option
     * negotiation (e.g. a flood of IAC DO <opt>) never produces a data byte,
     * so without this the loop spins across recv() refills and starves the
     * main SDL loop. Yield with "no data"; tn_state is static, so the next
     * call resumes mid-stream. */
    if (++work > 4096) {
      return -1;
    }
    switch (stream->tn_state) {

    case TN_DATA:
      c = net_raw_byte();
      if (c < 0) return c;
      if (c != 0xFF) {
        if (stream->tn_data_bytes < TN_DETECT_WINDOW_ANSI) ++stream->tn_data_bytes;
        return c;
      }
      stream->tn_state = TN_IAC;
      break;

    case TN_IAC:
      c = net_raw_byte();
      if (c < 0) return c;    /* resume in TN_IAC on the next call */
      if (c == 0xFF) {
        stream->tn_state = TN_DATA;
        if (!stream->net_telnet_seen) {
          /* No negotiation seen yet: a raw C64 board sending two PETSCII
           * pi characters (0xFF) is far more likely than a Telnet escape. */
          stream->tn_pushback = 0xFF;
        }
        return 0xFF;          /* escaped 0xFF literal */
      } else if ((c == 0xFB || c == 0xFC || c == 0xFD || c == 0xFE) && tn_may_start()) {
        stream->net_telnet_seen = 1;   /* real negotiation: peer speaks Telnet */
        stream->tn_cmd = c;            /* WILL / WONT / DO / DONT */
        stream->tn_state = TN_OPT;
      } else if (c == 0xFA && tn_may_start()) {
        stream->net_telnet_seen = 1;
        stream->tn_state = TN_SB_OPT; /* subnegotiation */
      } else if (c >= 0xF0 && stream->net_telnet_seen) {
        stream->tn_state = TN_DATA;   /* two-byte command (NOP, GA, AYT...) — discard */
      } else {
        /* Not a Telnet command: a raw board sent PETSCII pi (0xFF) followed
         * by an ordinary byte. Deliver both instead of eating them. */
        stream->tn_state = TN_DATA;
        stream->tn_pushback = c;
        return 0xFF;
      }
      break;

    case TN_OPT:
      c = net_raw_byte();
      if (c < 0) return c;
      if (stream->tn_cmd == 0xFD) {
        /* DO — server asks us to enable an option */
        unsigned char response[3] = {0xFF, 0xFC, (unsigned char)c}; /* WONT by default */
        int already = (c == 0x18 && stream->tn_offered_ttype) || (c == 0x1F && stream->tn_offered_naws) ||
                      (c == 0x03 && stream->tn_offered_sga);
        if (c == 0x18 || c == 0x1F || c == 0x00 || c == 0x03) {
          /* Terminal Type / NAWS / Binary / SGA — we support these */
          response[1] = 0xFB; /* WILL */
        }
        if (!already && stream->tn_replies < TN_MAX_REPLIES) {
          ++stream->tn_replies;
          net_write(response, 3);   /* an answer to our own offer needs no echo */
        }
        if (c == 0x1F && !stream->tn_naws_agreed) {
          /* Send window size now that NAWS was agreed (once: a peer
           * repeating DO NAWS must not get a 9-byte reply every time) */
          stream->tn_naws_agreed = 1;
          net_send_naws_sb();
        }
      } else if (stream->tn_cmd == 0xFB) {
        /* WILL — server offers an option, respond with DO or DONT */
        unsigned char response[3] = {0xFF, 0xFE, (unsigned char)c}; /* DONT by default */
        if (c == 0x01 || c == 0x03) {
          /* Echo or Suppress Go Ahead — accept */
          response[1] = 0xFD; /* DO */
        }
        if (!(c == 0x03 && stream->tn_offered_sga) && stream->tn_replies < TN_MAX_REPLIES) {
          ++stream->tn_replies;
          net_write(response, 3);
        }
      }
      /* WONT(FC) and DONT(FE) — acknowledge silently */
      stream->tn_state = TN_DATA;
      break;

    case TN_SB_OPT:
      c = net_raw_byte();
      if (c < 0) return c;
      stream->tn_sb_opt = c;
      stream->tn_sb_prev = 0;
      stream->tn_sb_iter = 0;
      stream->tn_sb_first = -1;
      stream->tn_state = TN_SB_DATA;
      break;

    case TN_SB_DATA:
      /* Consume subnegotiation bytes until IAC SE (0xFF 0xF0). */
      c = net_raw_byte();
      if (c < 0) return c;
      if (stream->tn_sb_prev == 0xFF && c == 0xF0) {
        /* Respond to Terminal Type request (option 24, SEND=1) */
        /* ...and only to an actual SEND, within the reply budget */
        if (stream->tn_sb_opt == 0x18 && stream->tn_sb_first == 0x01 && stream->tn_replies < TN_MAX_REPLIES) {
          ++stream->tn_replies;
          /* CBM identifies us as a C64 client in PETSCII mode; ANSI otherwise */
          const char *ttype = (servicing ? stream->ansi : cfg_termmode == 1) ? "ANSI" : "CBM";
          unsigned char resp[64];
          int len = 0, ti;
          resp[len++] = 0xFF; /* IAC */
          resp[len++] = 0xFA; /* SB */
          resp[len++] = 0x18; /* Terminal Type */
          resp[len++] = 0x00; /* IS */
          for (ti = 0; ttype[ti] && len < 58; ti++)
            resp[len++] = ttype[ti];
          resp[len++] = 0xFF; /* IAC */
          resp[len++] = 0xF0; /* SE */
          net_write(resp, len);
        }
        stream->tn_state = TN_DATA;
      } else if (stream->tn_sb_prev == 0xFF && c == 0xFF) {
        stream->tn_sb_prev = 0;   /* escaped 0xFF inside the subnegotiation data */
      } else {
        if (stream->tn_sb_iter == 0) stream->tn_sb_first = c;
        stream->tn_sb_prev = c;
        if (++stream->tn_sb_iter >= 4096) {
          /* Unterminated subnegotiation — treat as protocol abuse. */
          if (servicing) { stream->eof = 1; stream->buflen = 0; }
          else net_disconnect();
          return -2;
        }
      }
      break;

    default:
      stream->tn_state = TN_DATA;
      break;
    }
  }
}


void net_send(unsigned char c) {
  if (ISCONNECTED()) {
    if (c == 0xFF && stream->net_telnet_seen) {
      /* On a Telnet connection a literal 0xFF data byte must be doubled,
       * otherwise the server interprets it as IAC and corrupts the stream
       * (PETSCII pi, and 0xFF inside Punter/XMODEM upload blocks). */
      unsigned char esc[2] = {0xFF, 0xFF};
      net_write(esc, 2);
    } else {
      net_write(&c, 1);
    }
  }
}


void net_send_string(const unsigned char *s) {
  while (*s) {
    net_send(*s++);
  }
}


static void close_stream(NetStream *s) {
  if (s->conn == INVALID_SOCKET) return;
  if (s->tls) {
    curl_easy_cleanup(s->tls);
    s->tls = NULL;
  } else {
    CLOSESOCKET(s->conn);
  }
  s->conn = INVALID_SOCKET;
  s->first = s->pending = s->reply_len = 0;
  s->buflen = s->offset = s->eof = 0;
}

void net_close_tab(int slot) {
  if ((unsigned)slot < MAX_BOARD_TABS && initialized_slots[slot] && &streams[slot] != stream)
    close_stream(&streams[slot]);
}

void net_disconnect(void) {
  if (ISCONNECTED()) {
    close_stream(stream);
    net_reset_telnet();
    if (net_session_reset_hook) net_session_reset_hook();
    cfg_connect_name[0] = 0;
    gfx_set_title("CGTerm [DISCONNECTED]");
  }
}


int net_connected(void) {
  return(ISCONNECTED());
}


#ifdef CGTERM_TEST
/* Test seam (tests/test_net.c, tests/fuzz_net.c): run the Telnet layer
 * over an already-connected descriptor such as one end of a socketpair,
 * as if net_connect() had just succeeded. Not compiled into the program. */
void net_test_attach(int fd) {
  stream->offset = stream->eof = 0;
  stream->conn = fd;
  stream->buflen = 0;
  net_reset_telnet();
  stream->tn_offered_ttype = stream->tn_offered_naws = stream->tn_offered_sga = 0;
  stream->tn_naws_agreed = 0;
}
#endif


/* Disconnect because the user asked to: the main loop must not redial. */
void net_hangup(void) {
  net_user_hangup = 1;
  net_disconnect();
}
