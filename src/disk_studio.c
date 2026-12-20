/* Split browser. Each disk is an in-memory snapshot with no writable filename.
 * Browser navigation never changes the terminal's mounted disk or transfer path. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <SDL.h>
#include "disk_studio.h"

int studio_format(const char *name) {
  const char *ext = name ? strrchr(name, '.') : NULL;
  return ext &&
         (!SDL_strcasecmp(ext, ".d64") || !SDL_strcasecmp(ext, ".d71") || !SDL_strcasecmp(ext, ".d81"));
}

int studio_source(const DirEntry *e) {
  return e && e->name && !e->pseudo && e->closed && e->track && e->size &&
         (e->type == T_PRG || e->type == T_SEQ || e->type == T_USR);
}

static void clear_pane(StudioPane *p) {
  free(p->rows);
  if (p->listing) dir_free(p->listing);
  if (p->disk) di_free_image(p->disk);
  *p = (StudioPane){0};
}

void studio_close(DiskStudio *s) {
  clear_pane(&s->pane[0]);
  clear_pane(&s->pane[1]);
  while (s->depth)
    di_free_image(s->undo[--s->depth]);
  s->additions = 0;
}

static int matches(const char *text, const char *query) {
  if (!*query) return 1;
  size_t len = strlen(query);
  for (; *text; ++text)
    if (!SDL_strncasecmp(text, query, len)) return 1;
  return 0;
}

void studio_filter(DiskStudio *s, int side) {
  StudioPane *p = &s->pane[side], *other = &s->pane[1 - side];
  if (!p->listing) return;
  p->count = p->selected = p->first = 0;
  for (DirEntry *e = p->listing->firstentry; e && p->count < p->listing->numentries; e = e->next) {
    if (!e->name) continue;
    if (p->disk) {
      if (e->pseudo) continue;
    } else {
      if (e->pseudo && strcmp(e->name, FS_BACK_ENTRY) && strcmp(e->name, FS_HOME_ENTRY)) continue;
      if (!e->pseudo && (e->type != T_DIR || (path_is_disk_image(e->name) && !studio_format(e->name))))
        continue;
      if (other->disk && !strcmp(other->folder, p->folder) && !strcmp(other->name, e->name)) continue;
      if (!matches(e->name, p->query)) continue;
    }
    p->rows[p->count++] = e;
  }
}

/* Build the entire new view before releasing the old one. A failed operation
 * leaves both the previous listing and its disk under the caller's ownership. */
static int replace_view(DiskStudio *s, int side, const char *folder, const char *name,
                        DiskImage *disk) {
  StudioPane view = {0};
  if (!folder || strlen(folder) >= sizeof view.folder || strlen(name) >= sizeof view.name) return 0;
  strcpy(view.folder, folder);
  strcpy(view.name, name);
  view.listing = disk ? dir_read_image(disk) : dir_read_browser(folder);
  if (!view.listing) return 0;
  int n = view.listing->numentries;
  if (n <= 0 || n > 1000000 || (!disk && view.listing->blocksfree >= 0) ||
      !(view.rows = calloc(n, sizeof *view.rows))) {
    dir_free(view.listing);
    return 0;
  }
  view.disk = disk;
  int disk_changed = !!disk != !!s->pane[side].disk;
  clear_pane(&s->pane[side]);
  s->pane[side] = view;
  studio_filter(s, side);
  /* Only the newly opened or closed image changes what the other folder
   * may offer. Keep the opposite cursor on the same entry when possible. */
  StudioPane *other = &s->pane[1 - side];
  if (disk_changed && !other->disk && other->listing) {
    DirEntry *stay = other->count ? other->rows[other->selected] : NULL;
    int first = other->first;
    studio_filter(s, 1 - side);
    for (int i = 0; i < other->count; ++i)
      if (other->rows[i] == stay) {
        other->selected = i;
        other->first = first <= i ? first : i;
        break;
      }
  }
  return 1;
}

int studio_folder(DiskStudio *s, int side, const char *folder) {
  struct stat st;
  return !s->additions && folder && !stat(folder, &st) && S_ISDIR(st.st_mode) &&
         replace_view(s, side, folder, "", NULL);
}

int studio_image(DiskStudio *s, int side, const char *folder, const char *name) {
  if (s->additions || !folder || !studio_format(name) || strpbrk(name, "/\\") ||
      strlen(folder) >= 256 || strlen(name) >= 256)
    return 0;
  StudioPane *other = &s->pane[1 - side];
  char path[516];
  snprintf(path, sizeof path, "%s/%s", folder, name);
  struct stat st;
  if (stat(path, &st) || !S_ISREG(st.st_mode)) return 0;
  if (other->disk) {
    char current[516];
    snprintf(current, sizeof current, "%s/%s", other->folder, other->name);
#ifdef WINDOWS
    if (!SDL_strcasecmp(current, path)) return 0;
#else
    struct stat src;
    if (!stat(current, &src) && src.st_dev == st.st_dev && src.st_ino == st.st_ino) return 0;
#endif
  }
  DiskImage *disk = di_working_copy(path);
  if (!disk) return 0;
  if (replace_view(s, side, folder, name, disk)) return 1;
  di_free_image(disk);
  return 0;
}

int studio_swap(DiskStudio *s) {
  if (s->additions || !s->pane[0].disk || !s->pane[1].disk) return 0;
  StudioPane tmp = s->pane[0];
  s->pane[0] = s->pane[1];
  s->pane[1] = tmp;
  return 1;
}

StudioResult studio_copy(DiskStudio *s) {
  StudioPane *left = &s->pane[0], *right = &s->pane[1];
  if (!left->disk || !right->disk || (unsigned)left->selected >= (unsigned)left->count)
    return STUDIO_FAILED;
  DirEntry *e = left->rows[left->selected];
  if (!studio_source(e)) return STUDIO_FAILED;
  if (!di_entry_info(right->disk, e->rawname, NULL, NULL, NULL, NULL)) return STUDIO_DUPLICATE;
  unsigned char *data = NULL;
  int bytes = di_read_entry(left->disk, e->rawname, e->type, (TrackSector){e->track, e->sector},
                            e->size, &data);
  DiskImage *next = di_stage_entry(right->disk, e->rawname, e->type, data, bytes);
  free(data);
  if (!next) return STUDIO_FAILED;
  DiskImage *previous = right->disk;
  right->disk = NULL; /* retain this snapshot for Undo */
  if (!replace_view(s, 1, right->folder, right->name, next)) {
    right->disk = previous;
    di_free_image(next);
    return STUDIO_FAILED;
  }
  if (s->depth == STUDIO_UNDO_DEPTH) {
    di_free_image(s->undo[0]);
    memmove(s->undo, s->undo + 1, (--s->depth) * sizeof *s->undo);
  }
  s->undo[s->depth++] = previous;
  ++s->additions;
  for (int i = 0; i < right->count; ++i)
    if (!memcmp(right->rows[i]->rawname, e->rawname, 16)) right->selected = i;
  return STUDIO_ADDED;
}

int studio_undo(DiskStudio *s) {
  StudioPane *p = &s->pane[1];
  if (!s->depth || !replace_view(s, 1, p->folder, p->name, s->undo[s->depth - 1])) return 0;
  --s->depth;
  --s->additions;
  return 1;
}

int studio_output(const DiskStudio *s, char path[544]) {
  const StudioPane *p = &s->pane[1];
  const char *ext = strrchr(p->name, '.');
  if (!p->disk || !ext) return 0;
  int n = snprintf(path, 544, "%s/%.*s-copy%s", p->folder, (int)(ext - p->name), p->name, ext);
  return n > 0 && n < 544;
}
