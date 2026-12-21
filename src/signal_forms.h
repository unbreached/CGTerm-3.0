#ifndef SIGNAL_FORMS_H
#define SIGNAL_FORMS_H
#include <SDL.h>
void signal_menu_init(void);
int signal_menu_event(SDL_Event *event);
/* Returns the saved row, -1 on cancel or -2 on removal. */
int signal_board_form(int index, const char *name, const char *host, int port, int mode,
                      int remove);
int signal_disk_format(void);
void signal_macros(int send);
void signal_folder(int which);
void signal_about(void);
void signal_dialer(int preview);
void signal_radio(void);
const char *signal_track(void);
void signal_track_stop(void);
void signal_track_volume(void);
void signal_library(int restore);
void signal_catalog(void);
void signal_releases(void);
void signal_vice(void);
void signal_ultimate(const char *dir, const char *name);
void signal_notes(const char *name, const char *host, int port);
int signal_post_speed(const char *file);
int signal_script(const char *host, int port, int state);
int signal_disk_prompt(const char *question, const char *info);
int signal_replay(int can_record);
void signal_help(void);
void signal_find_text(void);
int signal_choose(const char *title, const char *hint, const char *const *items, int count,
                  const char *confirm);
#endif
