#ifndef CGTERM_RADIO_H
#define CGTERM_RADIO_H
#include <SDL.h>

enum { RADIO_STATIONS = 4, RADIO_BANDS = 32 };
typedef struct {
  const char *name, *host, *url;
} RadioStation;
extern const RadioStation stations[RADIO_STATIONS];

enum RadioState { RADIO_OFF, RADIO_BUFFERING, RADIO_LIVE, RADIO_ERROR };
typedef struct {
  enum RadioState state;
  int volume, peak;
  char title[160];
  int station;
} RadioInfo;

void radio_monitor_local(int on);
int radio_start(int station);
void radio_toggle_mute(void);
void radio_spectrum(float levels[RADIO_BANDS]);
void radio_stop(void);
void radio_volume(int percent);
void radio_duck(int on);
RadioInfo radio_info(void);
/* SDL callback only. Never performs I/O or takes the device lock. */
void radio_mix(void *unused, Uint8 *stream, int len);
#endif
