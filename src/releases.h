#ifndef SIGNAL_RELEASES_H
#define SIGNAL_RELEASES_H

#define RELEASE_PAGE "https://github.com/unbreached/CGTerm-3.0/releases"
typedef struct ReleaseCheck ReleaseCheck;
typedef struct {
  char stable[32], beta[32];
  int newer_stable, newer_beta;
} Releases;

int releases_parse(const char *feed, const char *installed, Releases *out);
ReleaseCheck *releases_start(void);
/* 0 while running, 1 for a complete feed, -1 for any failure. */
int releases_poll(ReleaseCheck *request, Releases *out);
void releases_free(ReleaseCheck *request);
#endif
