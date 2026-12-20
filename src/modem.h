#ifndef CGTERM_MODEM_H
#define CGTERM_MODEM_H

#include "modem_audio.h"

typedef struct {
  int16_t *pcm;
  int slot, mixer;
  unsigned started, duration;
} ModemPlayer;

/* Zero-initialize before first use. Stop also releases a finished track. */
int modem_start(ModemPlayer *player, const char *number, enum ModemTrack track);
int modem_playing(const ModemPlayer *player);
void modem_stop(ModemPlayer *player);
int modem_connect(const char *host, int port, void (*status)(int, char *));

#endif
