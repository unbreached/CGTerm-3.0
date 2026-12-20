#ifndef SIGNAL_RELEASES_H
#define SIGNAL_RELEASES_H

#define RELEASE_PAGE "https://github.com/unbreached/CGTerm-3.0/releases"
typedef struct {
  char stable[32], beta[32];
  int newer_stable, newer_beta;
} Releases;

int releases_parse(const char *feed, const char *installed, Releases *out);
/* One nonblocking check shared by startup, the footer and the dialog. */
typedef enum { RELEASE_IDLE, RELEASE_CHECKING, RELEASE_READY, RELEASE_FAILED } ReleaseState;
ReleaseState releases_state(void);
const Releases *releases_latest(void);
void releases_startup(void);
void releases_check(void);
void releases_tick(void);
#endif
