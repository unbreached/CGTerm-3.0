/* One request at a time, polled by the dialog. Only explicit, literal LAN
 * destinations, fixed routes and generated upload names enter HTTP headers. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <curl/curl.h>
#include <SDL.h>
#include "ultimate.h"
#include "diskimage.h"
#include "paths.h"
#include "net.h"
#include "vault.h"

struct Ultimate {
  CURL *easy;
  CURLM *multi;
  struct curl_slist *headers;
  int attached, check;
  UltimateResult result;
  char *data, reply[4096], version[32];
  size_t used;
};

static const char *extension(const char *name) {
  static const char *const types[] = {"d64", "d71", "d81", "g64", "g71", "sid", "mod", "prg", NULL};
  if (!name || strpbrk(name, "/\\:\"\r\n")) return NULL;
  const char *dot = strrchr(name, '.');
  for (int i = 0; dot && types[i]; i++)
    if (!SDL_strcasecmp(dot + 1, types[i])) return types[i];
  return NULL;
}
UltimateMedia ultimate_media(const char *name) {
  const char *ext = extension(name);
  if (!ext) return U_NONE;
  if (!strcmp(ext, "sid")) return U_SID;
  if (!strcmp(ext, "mod")) return U_MOD;
  if (!strcmp(ext, "prg")) return U_PROGRAM;
  return U_DISK;
}

const char *ultimate_entry(const unsigned char rawname[16], int type, unsigned char **data,
                           int *bytes) {
  if (!rawname || !bytes || !data || !*data || *bytes < 0) return NULL;
  int n = 16;
  while (n && rawname[n - 1] == 0xa0)
    n--;
  if (*bytes >= 4 && (!memcmp(*data, "PSID", 4) || !memcmp(*data, "RSID", 4) ||
                      (n >= 4 && !SDL_strncasecmp((const char *)rawname + n - 4, ".sid", 4))))
    return "entry.sid";
  if ((*bytes >= 1084 && (!memcmp(*data + 1080, "M.K.", 4) || !memcmp(*data + 1080, "M!K!", 4))) ||
      (*bytes >= 4 && n >= 4 && !SDL_strncasecmp((const char *)rawname + n - 4, ".mod", 4)))
    return "entry.mod";
  if (type == T_PRG && *bytes >= 3 && *bytes <= 65538) return "entry.prg";
  unsigned char *disk = NULL;
  int size = di_wrap_entry(rawname, (FileType)type, *data, *bytes, &disk);
  if (!size) return NULL;
  free(*data);
  *data = disk;
  *bytes = size;
  return size == 174848 ? "entry.d64" : size == 349696 ? "entry.d71" : "entry.d81";
}

int ultimate_address(const char *s) {
  /* Reject aliases, octal forms, credentials, URL syntax and public hosts. */
  unsigned a[5];
  if (!s) return 0;
  for (int i = 0; i < 5; i++) {
    if (*s < '0' || *s > '9' || (*s == '0' && s[1] >= '0' && s[1] <= '9')) return 0;
    a[i] = 0;
    do {
      a[i] = a[i] * 10 + (*s++ - '0');
      if (a[i] > (i < 4 ? 255u : 65535u)) return 0;
    } while (*s >= '0' && *s <= '9');
    if (i == 3 && !*s) break;
    if (i == 4) {
      if (*s || !a[i]) return 0;
      break;
    }
    if (*s++ != (i == 3 ? ':' : '.')) return 0;
  }
  return a[0] == 10 || (a[0] == 192 && a[1] == 168) || (a[0] == 172 && a[1] >= 16 && a[1] <= 31) ||
         (a[0] == 127 && a[1] == 0 && a[2] == 0 && a[3] == 1);
}

static size_t receive(char *bytes, size_t size, size_t n, void *arg) {
  Ultimate *u = arg;
  if (!size || n > (sizeof u->reply - u->used - 1) / size || memchr(bytes, 0, n * size)) return 0;
  memcpy(u->reply + u->used, bytes, n * size);
  u->used += n * size;
  return n * size;
}
static const char *space(const char *p) { return p + strspn(p, " \t\r\n"); }
/* These routes return flat objects with string or integer fields and one
 * errors array. Reject unrecognized shapes and missing/duplicate status. */
static const char *string_end(const char *p) {
  if (*p != '"') return NULL;
  while (*++p != '"') {
    if ((unsigned char)*p < 32) return NULL;
    if (*p == '\\' && (!*++p || !strchr("\"\\/bfnrtu", *p))) return NULL;
  }
  return p;
}
/* Ident replies are flat JSON objects. Only accept printable text for
 * device labels. The actual IP is always taken from the datagram source. */
int ultimate_ident_reply(UltimateList *list, const char *token, const char *ip, const char *reply) {
  UltimateDevice d = {0};
  char echo[33] = {0};
  if (!list || list->count >= ULTIMATE_MAX_DEVICES || !token || !*token || !reply ||
      !ultimate_address(ip) || strchr(ip, ':') || strlen(ip) >= sizeof d.address)
    return 0;
  struct {
    const char *name;
    char *out;
    size_t size;
  } fields[] = {{"hostname", d.hostname, sizeof d.hostname},
                {"product", d.product, sizeof d.product},
                {"unique_id", d.id, sizeof d.id},
                {"your_string", echo, sizeof echo}};
  const char *p = space(reply);
  if (*p++ != '{') return 0;
  for (;;) {
    const char *key = space(p), *end = string_end(key);
    if (!end) return 0;
    size_t n = end - key - 1;
    p = space(end + 1);
    if (*p++ != ':') return 0;
    p = space(p);
    if (*p == '"') {
      end = string_end(p);
      if (!end) return 0;
      for (size_t i = 0; i < sizeof fields / sizeof *fields; i++) {
        if (n != strlen(fields[i].name) || memcmp(key + 1, fields[i].name, n)) continue;
        size_t len = end - p - 1;
        if (*fields[i].out || len >= fields[i].size) return 0;
        for (size_t j = 1; j <= len; j++)
          if ((unsigned char)p[j] > 126 || p[j] == '\\') return 0;
        memcpy(fields[i].out, p + 1, len);
      }
      p = end + 1;
    } else {
      size_t len = strcspn(p, ",} \t\r\n");
      if (!len) return 0;
      p += len;
    }
    p = space(p);
    if (*p == '}') break;
    if (*p++ != ',') return 0;
  }
  if (*space(p + 1) || !*d.product || strcmp(echo, token)) return 0;
  for (int i = 0; i < list->count; i++) {
    UltimateDevice *old = &list->devices[i];
    if (!strcmp(old->address, ip) || (*d.id && !strcmp(d.id, old->id))) return 0;
  }
  strcpy(d.address, ip);
  list->devices[list->count++] = d;
  return 1;
}

static UltimateResult parse_reply(Ultimate *u) {
  const char *p = space(u->reply);
  if (*p++ != '{') return U_INVALID;
  int ok = 0;
  for (;;) {
    const char *key = space(p), *end = string_end(key);
    if (!end) return U_INVALID;
    p = space(end + 1);
    if (*p++ != ':') return U_INVALID;
    p = space(p);
    if (!strncmp(key, "\"errors\"", 8)) {
      if (ok || *p++ != '[') return U_INVALID;
      p = space(p);
      if (*p++ != ']') return U_DEVICE;
      ok = 1;
    } else if (*p == '"') {
      end = string_end(p);
      if (!end) return U_INVALID;
      if (!strncmp(key, "\"version\"", 9)) {
        size_t len = end - p - 1;
        if (*u->version || !len || len >= sizeof u->version || strspn(p + 1, "0123456789.") != len)
          return U_INVALID;
        memcpy(u->version, p + 1, len);
      }
      p = end + 1;
    } else {
      if (*p == '-') p++;
      size_t len = strspn(p, "0123456789");
      if (!len) return U_INVALID;
      p += len;
    }
    p = space(p);
    if (*p == '}') break;
    if (*p++ != ',') return U_INVALID;
  }
  return ok && (!u->check || *u->version) && !*space(p + 1) ? U_OK : U_INVALID;
}
static int add_header(Ultimate *u, const char *h) {
  struct curl_slist *out = curl_slist_append(u->headers, h);
  if (out) u->headers = out;
  return out != NULL;
}
static long read_media(Ultimate *u, const char *dir, const char *file, UltimateMedia kind) {
  char path[1024];
  struct stat st;
  if (!dir || !path_is_absolute(dir)) return 0;
  int n = snprintf(path, sizeof path, "%s/%s", dir, file);
  if (n <= 0 || n >= (int)sizeof path) return 0;
#ifndef WINDOWS
  if (lstat(path, &st) || !S_ISREG(st.st_mode)) return 0;
#else
  if (stat(path, &st) || !S_ISREG(st.st_mode)) return 0;
#endif
  if (st.st_size < 3 || st.st_size > (kind == U_PROGRAM ? 65538 : 8 * 1024 * 1024)) return 0;
  size_t size = (size_t)st.st_size;
  u->data = malloc(size);
  if (!u->data) return 0;
  FILE *fp = fopen(path, "rb");
  if (!fp) return 0;
  int ok = fread(u->data, 1, size, fp) == size && fgetc(fp) == EOF && !ferror(fp);
  fclose(fp);
  return ok ? (long)size : 0;
}

static Ultimate *request(const char *address, const char *password, const char *directory,
                         const char *name, int alternate, const unsigned char *data, size_t size) {
  UltimateMedia kind = ultimate_media(name);
  if (!ultimate_address(address) || !password || strlen(password) > 128 || (name && !kind)) return NULL;
  for (const unsigned char *p = (const unsigned char *)password; *p; p++)
    if (*p < 32 || *p == 127) return NULL;
  if (!net_curl_init()) return NULL;
  Ultimate *u = calloc(1, sizeof *u);
  if (!u) return NULL;
  u->check = !name;
  u->multi = curl_multi_init();
  u->easy = curl_easy_init();
  if (!u->multi || !u->easy) goto fail;
  char url[160], header[160], mount[90];
  const char *route = "version";
#define SET(k, v)                                                                                      \
  do {                                                                                                 \
    if (curl_easy_setopt(u->easy, k, v) != CURLE_OK) goto fail;                                        \
  } while (0)
  if (name) {
    long bytes = 0;
    if (data) {
      if (size >= 3 && size <= (kind == U_PROGRAM ? 65538 : 8 * 1024 * 1024)) {
        u->data = malloc(size);
        if (!u->data) goto fail;
        memcpy(u->data, data, size);
        bytes = (long)size;
      }
    } else
      bytes = read_media(u, directory, name, kind);
    if (!bytes) {
      u->result = U_FILE;
      return u;
    }
    if (kind == U_DISK) {
      snprintf(mount, sizeof mount, "drives/%c:mount?type=%s&mode=readonly", alternate ? 'b' : 'a',
               extension(name));
      route = mount;
    } else if (kind == U_PROGRAM)
      route = alternate ? "runners:run_prg" : "runners:load_prg";
    else
      route = kind == U_SID ? "runners:sidplay" : "runners:modplay";
    snprintf(header, sizeof header, "Content-Disposition: attachment; filename=\"cgterm.%s\"",
             extension(name));
    if (!add_header(u, header) || !add_header(u, "Content-Type: application/octet-stream") ||
        !add_header(u, "Expect:"))
      goto fail;
    SET(CURLOPT_POSTFIELDSIZE, bytes);
    SET(CURLOPT_POSTFIELDS, u->data);
  }
  if (*password) {
    snprintf(header, sizeof header, "X-Password: %s", password);
    int ok = add_header(u, header);
    secret_clear(header, sizeof header);
    if (!ok) goto fail;
  }
  snprintf(url, sizeof url, "http://%s/v1/%s", address, route);
  SET(CURLOPT_URL, url);
  SET(CURLOPT_HTTPHEADER, u->headers);
#ifndef CGTERM_CURL_NO_PROXY
  SET(CURLOPT_PROXY, "");
#endif
  SET(CURLOPT_FOLLOWLOCATION, 0L);
  SET(CURLOPT_NOSIGNAL, 1L);
  SET(CURLOPT_CONNECTTIMEOUT_MS, 3000L);
  SET(CURLOPT_TIMEOUT_MS, name ? 30000L : 6000L);
  SET(CURLOPT_WRITEFUNCTION, receive);
  SET(CURLOPT_WRITEDATA, u);
#undef SET
  if (curl_multi_add_handle(u->multi, u->easy) != CURLM_OK) goto fail;
  u->attached = 1;
  return u;
fail:
  ultimate_free(u);
  return NULL;
}
Ultimate *ultimate_start(const char *address, const char *password, const char *directory,
                         const char *name, int alternate) {
  return request(address, password, directory, name, alternate, NULL, 0);
}
Ultimate *ultimate_upload(const char *address, const char *password, const char *name,
                          const unsigned char *data, size_t size, int alternate) {
  if (!name || !data) return NULL;
  return request(address, password, NULL, name, alternate, data, size);
}
UltimateResult ultimate_poll(Ultimate *u) {
  if (!u) return U_INVALID;
  if (u->result != U_BUSY) return u->result;
  int active = 0, left = 0;
  if (curl_multi_perform(u->multi, &active) != CURLM_OK) return u->result = U_FAILED;
  if (active) return U_BUSY;
  CURLMsg *done = curl_multi_info_read(u->multi, &left);
  long status = 0;
  curl_easy_getinfo(u->easy, CURLINFO_RESPONSE_CODE, &status);
  if (status == 403 || status == 401) return u->result = U_AUTH;
  if (!done || done->msg != CURLMSG_DONE || done->data.result != CURLE_OK) return u->result = U_FAILED;
  return u->result = status == 200 ? parse_reply(u) : U_DEVICE;
}
const char *ultimate_version(Ultimate *u) { return u ? u->version : ""; }
void ultimate_free(Ultimate *u) {
  if (!u) return;
  if (u->attached) curl_multi_remove_handle(u->multi, u->easy);
  if (u->easy) curl_easy_cleanup(u->easy);
  if (u->multi) curl_multi_cleanup(u->multi);
  for (struct curl_slist *p = u->headers; p; p = p->next)
    secret_clear(p->data, strlen(p->data));
  curl_slist_free_all(u->headers);
  free(u->data);
  free(u);
}
