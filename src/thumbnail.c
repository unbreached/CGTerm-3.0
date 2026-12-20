/* A board thumbnail is a fixed-size, binary PPM. The exact header binds the
 * picture to its endpoint. No input file controls dimensions or allocation. */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#ifndef WINDOWS
#include <fcntl.h>
#include <unistd.h>
#endif
#include "config.h"
#include "thumbnail.h"
#include "gfx.h"

typedef struct {
  char path[640], header[320];
} Location;
static Thumbnail cached;
static char cached_header[320];
static int present;

static int location(Location *loc, const char *host, int port) {
  unsigned long long id = 14695981039346656037ULL;
  char name[64], normalized[256];
  size_t i;
  if (!cfg_signal_profile || !cfg_userdir || !host || !*host || port < 1 || port > 65535) return 0;
  for (i = 0; host[i]; i++) {
    unsigned char c = (unsigned char)host[i];
    if (i >= sizeof(normalized) - 1 || c <= 32 || c >= 127) return 0;
    normalized[i] = (char)tolower(c);
    id = (id ^ (unsigned char)normalized[i]) * 1099511628211ULL;
  }
  normalized[i] = 0;
  /* Only digits and a fixed prefix enter the path, including for IPv6. */
  snprintf(name, sizeof name, "thumb-%016llx-%d.ppm", id, port);
  cfg_user_file(loc->path, sizeof loc->path, name);
  snprintf(loc->header, sizeof loc->header, "P6\n# CGTerm [%s]:%d\n%d %d\n255\n", normalized, port,
           THUMB_W, THUMB_H);
  return 1;
}

void thumbnail_forget_cache(void) {
  secret_clear(&cached, sizeof cached);
  cached_header[0] = 0;
  present = 0;
}

const Thumbnail *thumbnail_load(const char *host, int port) {
  Location loc;
  char header[sizeof loc.header];
  FILE *in;
  size_t n;
  if (!location(&loc, host, port)) return NULL;
  if (!strcmp(loc.header, cached_header)) return present ? &cached : NULL;
  strcpy(cached_header, loc.header);
  present = 0;
#ifdef WINDOWS
  in = cfg_windows_file(loc.path, 0);
#else
  {
    struct stat st;
    int fd = open(loc.path, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return NULL;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() || st.st_nlink != 1 ||
        !(in = fdopen(fd, "rb"))) {
      close(fd);
      return NULL;
    }
  }
#endif
  if (!in) return NULL;
  n = strlen(loc.header);
  present = fread(header, 1, n, in) == n && !memcmp(header, loc.header, n) &&
            fread(cached.rgb, 1, sizeof cached.rgb, in) == sizeof cached.rgb && fgetc(in) == EOF &&
            !ferror(in);
  fclose(in);
  return present ? &cached : NULL;
}

int thumbnail_save(const char *host, int port, const Thumbnail *image) {
  Location loc;
  if (!image || !location(&loc, host, port)) return 0;
  thumbnail_forget_cache();
  return cfg_replace_binary(loc.path, loc.header, image->rgb, sizeof image->rgb);
}

int thumbnail_remove(const char *host, int port) {
  Location loc;
  if (!location(&loc, host, port) || !thumbnail_load(host, port)) return 0;
  thumbnail_forget_cache();
  return remove(loc.path) == 0;
}

/* The small marker holds no screen data. It survives history rotation and
 * lets a user dismiss a prompt for one address without affecting others. */
static int marker(Location *loc, const char *host, int port) {
  if (!location(loc, host, port)) return 0;
  strcpy(loc->path + strlen(loc->path) - 3, "asked");
  return 1;
}
int thumbnail_should_offer(const char *host, int port) {
  Location loc;
  struct stat st;
  return marker(&loc, host, port) && stat(loc.path, &st) != 0 && !thumbnail_load(host, port);
}
int thumbnail_prompt_seen(const char *host, int port, int seen) {
  Location loc;
  if (!marker(&loc, host, port)) return 0;
  if (!seen) return remove(loc.path) == 0;
  return cfg_replace_binary(loc.path, "1\n", "", 0);
}

/* Sample only the 25 visible rows. Averaging over a complete zoom block
 * keeps narrow 80-column ANSI characters legible in a 320-wide preview. */
int thumbnail_capture(Thumbnail *out, SDL_Surface *screen) {
  int x, y, dx, dy, z, bpp;
  if (!out || !screen) return 0;
  int top = screen == SDL_GetVideoSurface() ? gfx_terminal_top() : 0;
  z = screen->w / THUMB_W;
  bpp = screen->format->BytesPerPixel;
  if (z < 1 || z > 8 || screen->w != z * THUMB_W || screen->h < top + z * THUMB_H || bpp < 1 || bpp > 4)
    return 0;
  if (SDL_MUSTLOCK(screen) && SDL_LockSurface(screen) < 0) return 0;
  for (y = 0; y < THUMB_H; y++) {
    for (x = 0; x < THUMB_W; x++) {
      int r = 0, g = 0, b = 0;
      for (dy = 0; dy < z; dy++) {
        const Uint8 *p = (Uint8 *)screen->pixels + (top + y * z + dy) * screen->pitch + x * z * bpp;
        for (dx = 0; dx < z; dx++, p += bpp) {
          Uint32 pixel = 0;
          Uint8 red, green, blue;
          memcpy(&pixel, p, bpp);
#if SDL_BYTEORDER == SDL_BIG_ENDIAN
          pixel >>= (4 - bpp) * 8;
#endif
          SDL_GetRGB(pixel, screen->format, &red, &green, &blue);
          r += red;
          g += green;
          b += blue;
        }
      }
      out->rgb[y][x][0] = (r + z * z / 2) / (z * z);
      out->rgb[y][x][1] = (g + z * z / 2) / (z * z);
      out->rgb[y][x][2] = (b + z * z / 2) / (z * z);
    }
  }
  if (SDL_MUSTLOCK(screen)) SDL_UnlockSurface(screen);
  return 1;
}
