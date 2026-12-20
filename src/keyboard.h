#include <stdio.h>
typedef enum focus {
  FOCUS_TERM = 0,
  FOCUS_MENU,
  FOCUS_INPUTCALL,
  FOCUS_XFER,
  FOCUS_REQUESTER,
  FOCUS_BOOKMARKS,
  FOCUS_SELECTDIR,
  FOCUS_BKGCOL,
  FOCUS_DIRECTION,
  FOCUS_RECTANGLE
} Focus;

extern Focus kbd_focus;

int kbd_init(char *keyboardcfg);
int kbd_reload(char *keyboardcfg);
int kbd_getkey();
unsigned char kbd_petscii(const SDL_keysym *sym);
void kbd_add_focus(Focus focus, void (*handler)(SDL_keysym *));
void kbd_loadseq(char *filename);
void kbd_loadseq_stream(FILE *stream);
void kbd_loadseq_abort(void);
void kbd_set_event_hook(int (*handler)(SDL_Event *));
