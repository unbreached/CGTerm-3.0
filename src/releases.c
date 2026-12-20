/* Read-only release lookup. Never follow URLs from the feed, run
 * an installer or transmit the user's profile, platform or installed version. */
#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>
#include "net.h"
#include "config.h"
#include "version.h"
#include "releases.h"

typedef struct {
  int number[4];
} Version;

static int parse(const char *text, Version *v) {
  memset(v, 0, sizeof *v);
  for (int i = 0; i < 4; ++i) {
    const char *begin = text;
    while (*text >= '0' && *text <= '9') {
      if (text - begin >= 5) return 0;
      v->number[i] = v->number[i] * 10 + *text++ - '0';
    }
    if (begin == text || (text - begin > 1 && *begin == '0')) return 0;
    if (i < 2) {
      if (*text++ != '.') return 0;
    } else if (i == 2) {
      if (!*text) return 1;
      if (strncmp(text, "-beta.", 6)) return 0;
      text += 6;
    }
  }
  return !*text && v->number[3] > 0;
}

static int newer(Version a, Version b) {
  for (int i = 0; i < 3; ++i)
    if (a.number[i] != b.number[i]) return a.number[i] > b.number[i];
  /* A final release supersedes every beta of the same version. */
  return b.number[3] && (!a.number[3] || a.number[3] > b.number[3]);
}

int releases_parse(const char *feed, const char *installed, Releases *out) {
  Version current, best[2] = {0};
  memset(out, 0, sizeof *out);
  if (!parse(installed, &current) || !strstr(feed, "<feed ") || !strstr(feed, "</feed>")) return 0;
  static const char id[] = "<id>tag:github.com,2008:Repository/";
  const char *p = feed;
  while ((p = strstr(p, id))) {
    p += sizeof id - 1;
    size_t digits = strspn(p, "0123456789");
    if (!digits || strncmp(p + digits, "/v", 2)) continue;
    p += digits + 2;
    size_t n = strspn(p, "0123456789.beta-");
    if (!n || n >= sizeof out->stable || strncmp(p + n, "</id>", 5)) continue;
    char tag[32];
    memcpy(tag, p, n);
    tag[n] = 0;
    Version v;
    if (!parse(tag, &v)) continue;
    int beta = v.number[3] != 0;
    char *dest = beta ? out->beta : out->stable;
    if (!*dest || newer(v, best[beta])) {
      best[beta] = v;
      memcpy(dest, tag, n + 1);
    }
  }
  out->newer_stable = *out->stable && newer(best[0], current);
  out->newer_beta = *out->beta && newer(best[1], current) && (!*out->stable || newer(best[1], best[0]));
  return *out->beta || *out->stable;
}

typedef struct {
  CURL *easy;
  CURLM *multi;
  int attached;
  size_t used;
  char data[512 * 1024];
} ReleaseCheck;

static size_t receive(char *data, size_t size, size_t count, void *arg) {
  ReleaseCheck *r = arg;
  if (!size || count > (sizeof r->data - 1 - r->used) / size || memchr(data, 0, size * count)) return 0;
  memcpy(r->data + r->used, data, size * count);
  r->used += size * count;
  return size * count;
}

static void releases_free(ReleaseCheck *r) {
  if (!r) return;
  if (r->attached) curl_multi_remove_handle(r->multi, r->easy);
  if (r->easy) curl_easy_cleanup(r->easy);
  if (r->multi) curl_multi_cleanup(r->multi);
  free(r);
}

static ReleaseCheck *releases_start(void) {
  if (!net_curl_init()) return NULL;
  ReleaseCheck *r = calloc(1, sizeof *r);
  if (!r) return NULL;
  r->easy = curl_easy_init();
  r->multi = curl_multi_init();
  if (!r->easy || !r->multi) goto fail;
#define SET(k, v)                                                                                      \
  if (curl_easy_setopt(r->easy, k, v) != CURLE_OK) goto fail
  SET(CURLOPT_URL, RELEASE_PAGE ".atom");
  SET(CURLOPT_USERAGENT, "CGTerm-Signal/ReleaseCheck");
  SET(CURLOPT_FOLLOWLOCATION, 0L);
  SET(CURLOPT_SSL_VERIFYPEER, 1L);
  SET(CURLOPT_SSL_VERIFYHOST, 2L);
  SET(CURLOPT_NOSIGNAL, 1L);
  SET(CURLOPT_CONNECTTIMEOUT_MS, 5000L);
  SET(CURLOPT_TIMEOUT_MS, 10000L);
  SET(CURLOPT_WRITEFUNCTION, receive);
  SET(CURLOPT_WRITEDATA, r);
#undef SET
  if (curl_multi_add_handle(r->multi, r->easy) != CURLM_OK) goto fail;
  r->attached = 1;
  return r;
fail:
  releases_free(r);
  return NULL;
}

static int releases_poll(ReleaseCheck *r, Releases *out) {
  int running, left;
  long status = 0;
  if (!r || curl_multi_perform(r->multi, &running) != CURLM_OK) return -1;
  if (running) return 0;
  CURLMsg *done = curl_multi_info_read(r->multi, &left);
  if (!done || done->msg != CURLMSG_DONE || done->data.result != CURLE_OK ||
      curl_easy_getinfo(r->easy, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK || status != 200)
    return -1;
  return releases_parse(r->data, CGTERM_VERSION_LABEL, out) ? 1 : -1;
}

static ReleaseCheck *active;
static Releases latest;
static ReleaseState state;

ReleaseState releases_state(void) { return state; }
const Releases *releases_latest(void) { return &latest; }

static void release_cleanup(void) {
  releases_free(active);
  active = NULL;
}

void releases_check(void) {
  static int registered;
  if (active) return;
  active = releases_start();
  /* Register after curl initialization so the handle is freed first at exit. */
  if (active && !registered) {
    if (atexit(release_cleanup))
      release_cleanup();
    else
      registered = 1;
  }
  state = active ? RELEASE_CHECKING : RELEASE_FAILED;
}

void releases_startup(void) {
  if (!cfg_signal_profile || !cfg_check_updates || state != RELEASE_IDLE ||
      getenv("CGTERM_ORBIT_PREVIEW"))
    return;
  /* A synchronous resolver may block the first frame even with curl multi. */
  if (!net_curl_init() || !(curl_version_info(CURLVERSION_NOW)->features & CURL_VERSION_ASYNCHDNS)) {
    state = RELEASE_FAILED;
    return;
  }
  releases_check();
}

void releases_tick(void) {
  if (!active) return;
  Releases found;
  int result = releases_poll(active, &found);
  if (!result) return;
  release_cleanup();
  if (result > 0) latest = found;
  state = result > 0 ? RELEASE_READY : RELEASE_FAILED;
}
