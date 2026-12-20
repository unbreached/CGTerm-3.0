/* A short, opt-in visual replay. Store raster differences, never terminal
 * commands, keystrokes or files. All calls run on the SDL event thread. */
#include <stdlib.h>
#include <string.h>
#include "replay.h"
#include "config.h"

enum { LIMIT = 16 * 1024 * 1024, MAX_MS = 180000, INTERVAL = 100 };
typedef struct {
  Uint8 y;
  Uint8 pixels[THUMB_W][3];
} Line;
typedef struct Frame {
  struct Frame *next;
  Uint32 ms;
  int lines;
  Line changed[];
} Frame;
static struct {
  Frame *head, *tail, *cursor;
  Thumbnail prior, output;
  Uint32 start, last, length, position;
  size_t used;
  int active;
} clip;

int replay_active(void) { return clip.active; }
Uint32 replay_length(void) { return clip.length; }

void replay_clear(void) {
  Frame *f = clip.head;
  while (f) {
    Frame *next = f->next;
    secret_clear(f, sizeof *f + f->lines * sizeof(Line));
    free(f);
    f = next;
  }
  secret_clear(&clip, sizeof clip);
}

void replay_start(Uint32 now) {
  replay_clear();
  clip.active = 1;
  clip.start = clip.last = now;
}

void replay_stop(Uint32 now) {
  if (!clip.active) return;
  clip.active = 0;
  if (clip.head) {
    Uint32 elapsed = now - clip.start;
    clip.length = elapsed > MAX_MS ? MAX_MS : elapsed ? elapsed : 1;
    clip.cursor = clip.head;
  }
}

void replay_record(const Thumbnail *image, Uint32 now) {
  if (!clip.active || !image) return;
  if (now - clip.start >= MAX_MS) {
    replay_stop(now);
    return;
  }
  int rows[THUMB_H], count = 0;
  clip.last = now;
  for (int y = 0; y < THUMB_H; y++)
    if (!clip.head || memcmp(clip.prior.rgb[y], image->rgb[y], sizeof image->rgb[y])) rows[count++] = y;
  if (!count) return;
  size_t bytes = sizeof(Frame) + count * sizeof(Line);
  Frame *f = bytes <= LIMIT - clip.used ? malloc(bytes) : NULL;
  if (!f) {
    replay_stop(now);
    return;
  }
  f->ms = clip.head ? now - clip.start : 0;
  f->lines = count;
  f->next = NULL;
  for (int i = 0; i < count; ++i) {
    int y = rows[i];
    f->changed[i].y = y;
    memcpy(f->changed[i].pixels, image->rgb[y], sizeof image->rgb[y]);
  }
  if (clip.tail)
    clip.tail->next = f;
  else
    clip.head = f;
  clip.tail = f;
  clip.prior = *image;
  clip.used += bytes;
}

void replay_sample(Uint32 now) {
  if (!clip.active || now - clip.last < INTERVAL) return;
  /* Playback is disabled while recording. Its buffer doubles as our
   * capture surface, and the first frame always replaces every row. */
  if (!thumbnail_capture(&clip.output, SDL_GetVideoSurface()))
    replay_stop(now);
  else
    replay_record(&clip.output, now);
}

const Thumbnail *replay_frame(Uint32 elapsed) {
  if (clip.active || !clip.head) return NULL;
  if (elapsed < clip.position) clip.cursor = clip.head;
  clip.position = elapsed;
  while (clip.cursor && clip.cursor->ms <= elapsed) {
    Frame *f = clip.cursor;
    for (int i = 0; i < f->lines; ++i)
      memcpy(clip.output.rgb[f->changed[i].y], f->changed[i].pixels, sizeof f->changed[i].pixels);
    clip.cursor = f->next;
  }
  return &clip.output;
}
