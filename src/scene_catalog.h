#ifndef SCENE_CATALOG_H
#define SCENE_CATALOG_H

#include "dir.h"
enum SceneKind {
  SCENE_ALL,
  SCENE_DISK,
  SCENE_RUN,
  SCENE_SOUND,
  SCENE_TEXT,
  SCENE_STAR,
  SCENE_KINDS
};
enum { SCENE_NOTES = 512 };
typedef struct {
  char path[512], note[192];
  int star;
} SceneNote;

typedef struct {
  DirEntry *file; /* owned by the directory */
  enum SceneKind kind;
  int mark; /* index in notes, -1 if absent */
} SceneEntry;

typedef struct {
  char folder[256];
  Dir *listing;
  SceneEntry *entries;
  int count, *rows, visible;
  SceneNote notes[SCENE_NOTES];
  int used, readonly;
} SceneCatalog;

enum SceneKind scene_kind(const char *name);
SceneCatalog *scene_load(const char *folder);
void scene_filter(SceneCatalog *c, enum SceneKind kind, const char *query);
int scene_annotate(SceneCatalog *c, SceneEntry *e, int star, const char *note);
void scene_free(SceneCatalog *c);
#endif
