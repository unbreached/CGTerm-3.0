/* A view of one local directory. Only explicit favorites and annotations
 * write to the Signal profile. Scanning never opens a program or connects. */
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <SDL.h>
#include "config.h"
#include "scene_catalog.h"
#include "disk_studio.h"

enum SceneKind scene_kind(const char *name) {
  const char *ext = name ? strrchr(name, '.') : NULL;
  if (!ext || ext == name || strpbrk(name, "/\\\n\r\t")) return SCENE_ALL;
  if (studio_format(name)) return SCENE_DISK;
  if (!SDL_strcasecmp(ext, ".prg") || !SDL_strcasecmp(ext, ".p00")) return SCENE_RUN;
  if (!SDL_strcasecmp(ext, ".sid") || !SDL_strcasecmp(ext, ".mod") || !SDL_strcasecmp(ext, ".xm") ||
      !SDL_strcasecmp(ext, ".s3m") || !SDL_strcasecmp(ext, ".it"))
    return SCENE_SOUND;
  if (!SDL_strcasecmp(ext, ".seq") || !SDL_strcasecmp(ext, ".nfo") || !SDL_strcasecmp(ext, ".txt"))
    return SCENE_TEXT;
  return SCENE_ALL;
}

void scene_free(SceneCatalog *c) {
  if (!c) return;
  if (c->listing) dir_free(c->listing);
  free(c->entries);
  free(c->rows);
  free(c);
}

static int notes_file(char path[1024]) {
  if (!cfg_userdir || strlen(cfg_userdir) > 980) return 0;
  cfg_user_file(path, 1024, "scene-library-v1");
  return 1;
}

static int load_notes(SceneCatalog *c) {
  char path[1024], line[768];
  if (!notes_file(path)) return 0;
  errno = 0;
  FILE *fp = cfg_private_read(path);
  if (!fp) return errno == ENOENT;
  int ok = 1;
  while (fgets(line, sizeof line, fp)) {
    char *end = strchr(line, '\n'), *tab = strchr(line, '\t');
    if (!end || !tab || tab != line + 1 || (line[0] != '0' && line[0] != '1') ||
        c->used >= SCENE_NOTES) {
      ok = 0;
      break;
    }
    *end = 0;
    char *name = tab + 1, *note = strchr(name, '\t');
    if (!note) {
      ok = 0;
      break;
    }
    *note++ = 0;
    SceneNote *record = &c->notes[c->used];
    if (!*name || strlen(name) >= sizeof record->path || strlen(note) >= sizeof record->note ||
        strpbrk(note, "\t\r")) {
      ok = 0;
      break;
    }
    record->star = line[0] == '1';
    strcpy(record->path, name);
    strcpy(record->note, note);
    ++c->used;
  }
  if (ferror(fp)) ok = 0;
  fclose(fp);
  return ok;
}

static int recent_first(const void *av, const void *bv) {
  const DirEntry *a = ((const SceneEntry *)av)->file, *b = ((const SceneEntry *)bv)->file;
  if (a->mtime != b->mtime) return a->mtime > b->mtime ? -1 : 1;
  return SDL_strcasecmp(a->name, b->name);
}

SceneCatalog *scene_load(const char *folder) {
  struct stat st;
  if (!folder || strlen(folder) >= 256 || stat(folder, &st) || !S_ISDIR(st.st_mode)) return NULL;
  SceneCatalog *c = calloc(1, sizeof *c);
  if (!c) return NULL;
  strcpy(c->folder, folder);
  c->listing = dir_read_browser(folder);
  if (!c->listing || c->listing->blocksfree >= 0 || c->listing->numentries < 0 ||
      c->listing->numentries > 1000000)
    goto fail;
  int n = c->listing->numentries + 1;
  c->entries = calloc(n, sizeof *c->entries);
  c->rows = calloc(n, sizeof *c->rows);
  if (!c->entries || !c->rows) goto fail;
  c->readonly = strpbrk(folder, "\n\r\t") || !load_notes(c);
  for (DirEntry *f = c->listing->firstentry; f && c->count < n; f = f->next) {
    enum SceneKind kind = scene_kind(f->name);
    if (!kind || f->pseudo || (f->type == T_DIR && kind != SCENE_DISK)) continue;
    char path[512];
    int len = snprintf(path, sizeof path, "%s/%s", folder, f->name);
    if (len <= 0 || len >= (int)sizeof path || stat(path, &st) || !S_ISREG(st.st_mode)) continue;
    SceneEntry *e = &c->entries[c->count++];
    *e = (SceneEntry){f, kind, -1};
    for (int j = 0; j < c->used; ++j)
      if (!strcmp(path, c->notes[j].path)) {
        e->mark = j;
        break;
      }
  }
  qsort(c->entries, c->count, sizeof *c->entries, recent_first);
  scene_filter(c, SCENE_ALL, "");
  return c;
fail:
  scene_free(c);
  return NULL;
}

static int contains(const char *s, const char *query) {
  size_t len = strlen(query);
  if (!len) return 1;
  for (; *s; ++s)
    if (!SDL_strncasecmp(s, query, len)) return 1;
  return 0;
}

void scene_filter(SceneCatalog *c, enum SceneKind kind, const char *query) {
  c->visible = 0;
  for (int i = 0; i < c->count; ++i) {
    SceneEntry *e = &c->entries[i];
    SceneNote *note = e->mark >= 0 ? &c->notes[e->mark] : NULL;
    if (kind == SCENE_STAR ? (!note || !note->star) : (kind && kind != e->kind)) continue;
    if (contains(e->file->name, query) || (note && contains(note->note, query)))
      c->rows[c->visible++] = i;
  }
}

/* Reuse cleared slots without invalidating indices held by other rows.
 * Publish the in-memory change only after the profile was saved. */
int scene_annotate(SceneCatalog *c, SceneEntry *e, int star, const char *note) {
  char path[1024];
  SceneNote update = {0};
  if (c->readonly || !notes_file(path) || !note || strlen(note) >= sizeof update.note ||
      strpbrk(note, "\t\r\n"))
    return 0;
  int at = e->mark;
  if (at < 0) {
    for (at = 0; at < c->used && *c->notes[at].path; ++at) {
    }
    if (at >= SCENE_NOTES) return 0;
  }
  if (star || *note) {
    snprintf(update.path, sizeof update.path, "%s/%s", c->folder, e->file->name);
    update.star = !!star;
    strcpy(update.note, note);
  }
  int n = c->used + (at == c->used);
  size_t capacity = n * 768u, used = 0;
  char *data = malloc(capacity);
  if (!data) return 0;
  for (int i = 0; i < n; ++i) {
    const SceneNote *r = i == at ? &update : c->notes + i;
    if (*r->path) {
      int len = snprintf(data + used, capacity - used, "%d\t%s\t%s\n", r->star, r->path, r->note);
      if (len < 0 || (size_t)len >= capacity - used) {
        free(data);
        return 0;
      }
      used += len;
    }
  }
  int ok = cfg_replace_binary(path, "", data, used);
  free(data);
  if (!ok) return 0;
  c->notes[at] = update;
  e->mark = *update.path ? at : -1;
  c->used = n;
  return 1;
}
