#ifndef BOARD_TABS_H
#define BOARD_TABS_H
#include "tab_limits.h"
#include <SDL.h>

/* One foreground terminal always exists, even when offline. Indices are in
 * display order, independent of the slots holding the sockets and screens. */
int tabs_count(void);
int tabs_current(void);
int tabs_find(const char *host, int port);
const char *tabs_label(int index);
int tabs_activity(int index);
int tabs_platform(int index);
unsigned tabs_revision(void);
void tabs_poll(void);
void tabs_idle(void);
int tabs_checkpoint(void);
int tabs_previous(int *ids);
void tabs_recovery_init(void);
int tabs_wait(SDL_Event *event);
int tabs_activate(int index);
int tabs_prepare(int mode, int replace);
void tabs_address(int index, char *out, int size);
void tabs_move(int from, int to);
void tabs_close(int index);
void tabs_disconnect(void);

#endif
