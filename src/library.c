/* Portable Signal directory. Only allow-listed display preferences and
 * bookmark records. Never deserialize paths, login scripts or commands.
 * All integer fields are big-endian. FNV guards against accidental damage,
 * not intentional changes. A backup may contain private screen images. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "config.h"
#include "replace.h"
#include "thumbnail.h"
#include "library.h"

#define MAGIC "CGTBOOK1"
enum {
  HEADER = 15,
  ENTRY_MAX = 512 + sizeof(Thumbnail),
  LIMIT = HEADER + MAX_BOOKMARKS * ENTRY_MAX + 4
};
typedef struct {
  char name[256], host[256];
  int mode, favorite, port;
  const Thumbnail *image;
} Entry;

struct Library {
  unsigned char *data;
  size_t size;
  int count, pictures;
  Entry rows[MAX_BOOKMARKS];
};

static uint32_t checksum(const unsigned char *p, size_t bytes) {
  uint32_t value = 2166136261u;
  while (bytes--)
    value = (value ^ *p++) * 16777619u;
  return value;
}

static int valid_name(const char *s) {
  if (!*s || strlen(s) > 64 || strchr(s, ',')) return 0;
  for (; *s; ++s)
    if ((unsigned char)*s < 32 || *s == 127) return 0;
  return 1;
}

int library_save(const char *path) {
  if (!cfg_signal_profile || cfg_numbookmarks < 1 || cfg_numbookmarks > MAX_BOOKMARKS) return 0;
  size_t cap = HEADER + 4;
  for (int i = 0; i < cfg_numbookmarks; ++i) {
    if (!cfg_bookmark_alias[i] || !cfg_bookmark_host[i] || !valid_name(cfg_bookmark_alias[i]) ||
        !cfg_valid_host(cfg_bookmark_host[i]) || strlen(cfg_bookmark_host[i]) > 255 ||
        (unsigned)cfg_bookmark_termmode[i] >= PROFILE_COUNT || cfg_bookmark_port[i] < 1 ||
        cfg_bookmark_port[i] > 65535)
      return 0;
    cap += 512;
    if (thumbnail_load(cfg_bookmark_host[i], cfg_bookmark_port[i])) cap += sizeof(Thumbnail);
  }
  unsigned char *data = malloc(cap);
  if (!data) return 0;
  int ok = 0;
  memcpy(data, MAGIC, 8);
  data[8] = cfg_numbookmarks >> 8;
  data[9] = cfg_numbookmarks;
  data[10] = cfg_language;
  data[11] = cfg_theme;
  data[12] = cfg_mono_ui;
  data[13] = cfg_gallery;
  data[14] = cfg_crt;
  size_t used = HEADER;
  for (int i = 0; i < cfg_numbookmarks; ++i) {
    const char *name = cfg_bookmark_alias[i], *host = cfg_bookmark_host[i];
    const char *profile = profiles[cfg_bookmark_termmode[i]].token;
    const Thumbnail *shot = thumbnail_load(host, cfg_bookmark_port[i]);
    size_t n = strlen(name), h = strlen(host), p = strlen(profile);
    if (!p || p > 32 || used + 6 + n + h + p + (shot ? sizeof *shot : 0) + 4 > cap) goto done;
    data[used++] = n;
    data[used++] = h;
    data[used++] = p;
    data[used++] = cfg_bookmark_port[i] >> 8;
    data[used++] = cfg_bookmark_port[i];
    data[used++] = (cfg_favorite[i] ? 1 : 0) | (shot ? 2 : 0);
    memcpy(data + used, name, n);
    used += n;
    memcpy(data + used, host, h);
    used += h;
    memcpy(data + used, profile, p);
    used += p;
    if (shot) {
      memcpy(data + used, shot, sizeof *shot);
      used += sizeof *shot;
    }
  }
  uint32_t hash = checksum(data, used);
  for (int shift = 24; shift >= 0; shift -= 8)
    data[used++] = (unsigned char)(hash >> shift);
  ok = write_new_file(path, data, used);
done:
  secret_clear(data, used);
  free(data);
  return ok;
}

void library_free(Library *lib) {
  if (!lib) return;
  if (lib->data) {
    secret_clear(lib->data, lib->size);
    free(lib->data);
  }
  secret_clear(lib, sizeof *lib);
  free(lib);
}

Library *library_load(const char *path) {
  if (!cfg_signal_profile) return NULL;
  FILE *fp = cfg_private_read(path);
  if (!fp) return NULL;
  Library *lib = calloc(1, sizeof *lib);
  if (!lib || fseek(fp, 0, SEEK_END)) goto fail;
  long length = ftell(fp);
  if (length < HEADER + 4 || length > LIMIT || fseek(fp, 0, SEEK_SET)) goto fail;
  lib->size = (size_t)length;
  unsigned char *p = lib->data = malloc(lib->size);
  if (!p || fread(p, 1, lib->size, fp) != lib->size || fgetc(fp) != EOF || ferror(fp)) goto fail;
  unsigned char *end = p + lib->size - 4;
  uint32_t hash = checksum(p, lib->size - 4);
  for (int i = 0; i < 4; ++i)
    if (end[i] != (unsigned char)(hash >> (24 - i * 8))) goto fail;
  if (memcmp(p, MAGIC, 8) || p[10] > 2 || p[11] >= SIGNAL_THEME_COUNT || p[12] > 1 || p[13] > 1 ||
      p[14] > 7)
    goto fail;
  lib->count = p[8] * 256 + p[9];
  if (!lib->count || lib->count > MAX_BOOKMARKS) goto fail;
  p += HEADER;
  for (int i = 0; i < lib->count; ++i) {
    Entry *r = &lib->rows[i];
    if (end - p < 6) goto fail;
    int n = p[0], h = p[1], len = p[2], flags = p[5];
    r->port = p[3] * 256 + p[4];
    r->favorite = flags & 1;
    p += 6;
    if (!n || !h || !len || len > 32 || flags > 3 || !r->port || end - p < n + h + len ||
        memchr(p, 0, n + h + len))
      goto fail;
    memcpy(r->name, p, n);
    p += n;
    memcpy(r->host, p, h);
    p += h;
    if (!valid_name(r->name) || !cfg_valid_host(r->host)) goto fail;
    for (r->mode = 0; r->mode < PROFILE_COUNT; ++r->mode) {
      const char *token = profiles[r->mode].token;
      if (strlen(token) == (size_t)len && !memcmp(token, p, len)) break;
    }
    if (r->mode == PROFILE_COUNT) goto fail;
    p += len;
    if (flags & 2) {
      if ((size_t)(end - p) < sizeof(Thumbnail)) goto fail;
      r->image = (const Thumbnail *)p;
      p += sizeof(Thumbnail);
      lib->pictures++;
    }
  }
  if (p != end) goto fail;
  fclose(fp);
  return lib;
fail:
  fclose(fp);
  library_free(lib);
  return NULL;
}

int library_count(const Library *lib) { return lib->count; }
int library_pictures(const Library *lib) { return lib->pictures; }
int library_missing(const Library *lib) {
  int count = 0;
  for (int i = 0; i < lib->count; ++i) {
    const Entry *r = &lib->rows[i];
    if (cfg_find_bookmark(r->host, r->port) >= 0) continue;
    int j = 0;
    while (j < i && (r->port != lib->rows[j].port || strcmp(r->host, lib->rows[j].host)))
      ++j;
    if (i == j) ++count;
  }
  return count;
}

/* One atomic directory update. Keep existing aliases, settings, logins
 * and pictures. Return -1 for a partial picture/preference restore. */
int library_merge(Library *lib, int preferences) {
  if (!lib || !cfg_signal_profile || library_missing(lib) > BOOKMARK_LIMIT - cfg_numbookmarks) return 0;
  int initial = cfg_numbookmarks;
  for (int i = 0; i < lib->count; ++i) {
    const Entry *r = &lib->rows[i];
    if (cfg_find_bookmark(r->host, r->port) >= 0) continue;
    int j = cfg_numbookmarks++;
    cfg_bookmark_alias[j] = strdup(r->name);
    cfg_bookmark_host[j] = strdup(r->host);
    if (!cfg_bookmark_alias[j] || !cfg_bookmark_host[j]) goto rollback;
    cfg_bookmark_port[j] = r->port;
    cfg_bookmark_termmode[j] = r->mode;
    cfg_favorite[j] = r->favorite;
  }
  if (cfg_numbookmarks != initial && !cfg_write_bookmarks()) goto rollback;
  int ok = 1;
  for (int i = 0; i < lib->count; ++i) {
    const Entry *r = &lib->rows[i];
    if (r->image && !thumbnail_load(r->host, r->port) && !thumbnail_save(r->host, r->port, r->image))
      ok = 0;
  }
  if (preferences) {
    const unsigned char *p = lib->data;
    const char *lang[] = {"en", "sv", "de"};
    char theme[2] = {(char)('0' + p[11]), 0}, crt[2] = {(char)('0' + p[14]), 0};
    ok &= cfg_save_setting("language", lang[cfg_language = p[10]]);
    cfg_theme = p[11];
    ok &= cfg_save_setting("uitheme", theme);
    cfg_mono_ui = p[12];
    ok &= cfg_save_setting("titlefont", cfg_mono_ui ? "mono" : "inter");
    cfg_gallery = p[13];
    ok &= cfg_save_setting("boardview", cfg_gallery ? "gallery" : "list");
    cfg_crt = p[14];
    ok &= cfg_save_setting("crt", crt);
  }
  return ok ? 1 : -1;
rollback:
  while (cfg_numbookmarks > initial) {
    int j = --cfg_numbookmarks;
    free(cfg_bookmark_alias[j]);
    free(cfg_bookmark_host[j]);
    cfg_bookmark_host[j] = cfg_bookmark_alias[j] = NULL;
    cfg_bookmark_termmode[j] = cfg_bookmark_port[j] = cfg_favorite[j] = 0;
  }
  return 0;
}
