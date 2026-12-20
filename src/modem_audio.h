#ifndef CGTERM_MODEM_AUDIO_H
#define CGTERM_MODEM_AUDIO_H

#include <stdint.h>

/* Mono signed PCM, shared by both SDL backends. Times are milliseconds. */
enum {
  MODEM_RATE = 22050,
  MODEM_DIGITS = 10,
  MODEM_DIAL = 990,
  MODEM_DIGIT_MS = 155,
  MODEM_RING = 2900,
  MODEM_ANSWER = 5320,
  MODEM_MENU = 6430,
  MODEM_PROBE = 7505,
  MODEM_TRAIN = 9720,
  MODEM_DURATION = 13500,
  MODEM_SAMPLES = MODEM_DURATION * MODEM_RATE / 1000
};

void modem_phone(const char *host, int port, char number[MODEM_DIGITS + 1]);
enum ModemTrack { HANDSHAKE, BUSY_TONE, RING_OUT, VACANT_LINE };
unsigned modem_duration(enum ModemTrack track);
/* Caller owns the mono buffer. Length is modem_duration(track) in ms. */
int16_t *modem_render(const char *number, enum ModemTrack track);

#endif
