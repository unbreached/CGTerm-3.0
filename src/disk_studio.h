#ifndef CGTERM_DISK_STUDIO_H
#define CGTERM_DISK_STUDIO_H

#include "diskimage.h"
#include "dir.h"

enum { STUDIO_UNDO_DEPTH = 8, STUDIO_ROWS = 8 };
typedef struct {
  char folder[256], name[256], query[64];
  DiskImage *disk;
  Dir *listing;
  DirEntry **rows;
  int count, selected, first;
} StudioPane;

typedef struct {
  StudioPane pane[2];
  DiskImage *undo[STUDIO_UNDO_DEPTH];
  int undo_count[STUDIO_UNDO_DEPTH];
  int depth, additions;
  char basename[256]; /* Optional output stem. The disk format stays fixed. */
} DiskStudio;

typedef enum { STUDIO_FAILED, STUDIO_ADDED, STUDIO_DUPLICATE } StudioResult;

int studio_format(const char *name);
int studio_source(const DirEntry *entry);
int studio_folder(DiskStudio *studio, int side, const char *folder);
int studio_image(DiskStudio *studio, int side, const char *folder, const char *name);
void studio_filter(DiskStudio *studio, int side);
int studio_swap(DiskStudio *studio);
int studio_marked(const DiskStudio *studio);
int studio_name(DiskStudio *studio, const char *stem);
StudioResult studio_copy(DiskStudio *studio);
int studio_undo(DiskStudio *studio);
int studio_output(const DiskStudio *studio, char path[544]);
void studio_close(DiskStudio *studio);

#endif
