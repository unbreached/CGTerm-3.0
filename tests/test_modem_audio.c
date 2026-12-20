/* Listen numerically to the actual PCM. No SDL, devices, clocks or BBS. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "modem_audio.h"

#define MS(t) ((t)*MODEM_RATE / 1000)
static double level(const int16_t *pcm, int start, int ms, double hz) {
  int n = MS(ms);
  double a = 0, b = 0, step = hz * 6.283185307179586 / MODEM_RATE;
  for (int i = 0; i < n; ++i) {
    double v = pcm[MS(start) + i];
    a += v * cos(step * i);
    b += v * sin(step * i);
  }
  return 2 * hypot(a, b) / n;
}

static double rms(const int16_t *pcm, int start, int ms) {
  double sum = 0;
  for (int i = 0; i < MS(ms); ++i) {
    double v = pcm[MS(start) + i];
    sum += v * v;
  }
  return sqrt(sum / MS(ms));
}

int main(void) {
  char phone[11], again[11];
  modem_phone("bbs.test", 6400, phone);
  modem_phone("BBS.TEST", 6400, again);
  assert(!strcmp(phone, again) && !strncmp(phone + 3, "55501", 5));
  modem_phone("bbs.test", 6401, again);
  assert(strcmp(phone, again));
  assert(!modem_render(NULL, HANDSHAKE) && !modem_render("12", HANDSHAKE));
  assert(!modem_render("123456789X", HANDSHAKE));
  int16_t *pcm = modem_render("0123456789", HANDSHAKE);
  assert(pcm && !pcm[0] && !pcm[MODEM_SAMPLES - 1]);
  int16_t *repeat = modem_render("0123456789", HANDSHAKE);
  assert(repeat && !memcmp(repeat, pcm, MODEM_SAMPLES * sizeof *pcm));
  free(repeat);
  for (int i = 0; i < MODEM_SAMPLES; i++)
    assert(abs(pcm[i]) < 23001);
  assert(level(pcm, 220, 500, 350) > 3000 && level(pcm, 220, 500, 440) > 3000);
  const int row[] = {697, 770, 852, 941}, col[] = {1209, 1336, 1477};
  for (int i = 0; i < 10; i++) {
    int t = MODEM_DIAL + MODEM_DIGIT_MS * i;
    assert(level(pcm, t + 10, 70, row[i ? (i - 1) / 3 : 3]) > 3000);
    assert(level(pcm, t + 10, 70, col[i ? (i - 1) % 3 : 1]) > 3000);
    assert(rms(pcm, t + 115, 32) < 100);
  }
  assert(level(pcm, 3100, 500, 440) > 3000 && level(pcm, 3100, 500, 480) > 3000);
  /* The ANSam sidebands must be audible and reverse with the carrier. */
  assert(level(pcm, 5360, 400, 2100) > 4000);
  assert(level(pcm, 5360, 400, 2085) > 330 && level(pcm, 5360, 400, 2115) > 330);
  assert(level(pcm, MODEM_ANSWER, 900, 2100) < 200);
  assert(level(pcm, 6900, 300, 980) > 500 && level(pcm, 6900, 300, 1650) > 500);
  assert(level(pcm, 7860, 100, 1500) > 1300 && level(pcm, 7860, 100, 1200) < 200);
  double drop = rms(pcm, 7860, 100) / rms(pcm, 8100, 100);
  assert(drop > 1.7 && drop < 2.1);
  assert(rms(pcm, 10200, 450) > 3000 && rms(pcm, 13460, 35) < 100);
  /* A broadband random hiss has much higher sample-to-sample energy. */
  double diff = 0;
  for (int i = MS(10200); i < MS(10650); ++i) {
    double d = pcm[i] - pcm[i - 1];
    diff += d * d;
  }
  assert(sqrt(diff / MS(450)) < .8 * rms(pcm, 10200, 450));
  free(pcm);
  for (int t = BUSY_TONE; t <= VACANT_LINE; t++) {
    pcm = modem_render(phone, t);
    assert(pcm && !pcm[MS(modem_duration(t)) - 1]);
    if (t == BUSY_TONE) assert(level(pcm, 3000, 200, 620) > 3000 && rms(pcm, 3500, 200) < 100);
    if (t == RING_OUT) assert(rms(pcm, 5420, 400) < 100);
    if (t == VACANT_LINE) assert(level(pcm, 2960, 200, 950) > 3000);
    free(pcm);
  }
  puts("ATDT: DTMF, cadence, answer tone, V.21, probes, training and local demo passed");
}
