#ifndef SIGNAL_THUMBNAIL_H
#define SIGNAL_THUMBNAIL_H
#include <SDL.h>

enum { THUMB_W = 320, THUMB_H = 200 };
typedef struct {
  Uint8 rgb[THUMB_H][THUMB_W][3];
} Thumbnail;

int thumbnail_capture(Thumbnail *out, SDL_Surface *screen);
int thumbnail_save(const char *host, int port, const Thumbnail *image);
const Thumbnail *thumbnail_load(const char *host, int port);
int thumbnail_remove(const char *host, int port);
void thumbnail_forget_cache(void);
int thumbnail_should_offer(const char *host, int port);
int thumbnail_prompt_seen(const char *host, int port, int seen);
#ifdef __APPLE__
int thumbnail_choose(Thumbnail *out);
int thumbnail_import(Thumbnail *out, const char *path);
#endif
#endif
