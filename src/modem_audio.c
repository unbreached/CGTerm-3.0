/* A local soundtrack for the ATDT simulation. The exchanges are modelled
 * on ITU-T V.8 (11/2000) and V.34 (02/1998), with a fixed, abbreviated
 * call timeline. No PCM from the board, no demodulation or rate inference. */
#include "modem_audio.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846
#define RAD (2.0 * PI / MODEM_RATE)
#define MS(t) ((t)*MODEM_RATE / 1000)

void modem_phone(const char *host, int port, char number[MODEM_DIGITS + 1]) {
  /* Stable across 32/64-bit builds. Keep the synthetic number in 555-01xx. */
  static const char *areas[] = {"212", "312", "415", "503", "617", "702", "818", "919"};
  uint32_t hash = 5381;
  for (; *host; host++) {
    unsigned char c = (unsigned char)*host;
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    hash = 33 * hash + c;
  }
  hash = hash * 33 + (uint32_t)port;
  snprintf(number, MODEM_DIGITS + 1, "%s55501%02u", areas[hash / 100 % 8], (unsigned)(hash % 100));
}

/* Smooth the edges of keyed tones without softening phase reversals. */
static double edge(int i, int length) {
  int distance = i < length / 2 ? i : length - 1 - i;
  return distance < MS(3) ? (double)distance / MS(3) : 1;
}

static void tone(float *line, int start, int duration, int f1, double a1, int f2, double a2) {
  int n = MS(duration);
  for (int i = 0; i < n; ++i) {
    double t = i * RAD;
    line[MS(start) + i] += edge(i, n) * (a1 * sin(f1 * t) + a2 * sin(f2 * t));
  }
}

static void relay(float *line, int start, double gain) {
  for (int i = 0; i < MS(20); ++i) {
    double t = i * RAD;
    line[MS(start) + i] += gain * (cos(810 * t) + .65 * cos(2530 * t)) * exp(-i / 44.);
  }
}

static void dial(float *line, const char *number) {
  static const int low[] = {941, 697, 697, 697, 770, 770, 770, 852, 852, 852};
  static const int high[] = {1336, 1209, 1336, 1477, 1209, 1336, 1477, 1209, 1336, 1477};
  relay(line, 12, .48);
  relay(line, 24, -.22);
  tone(line, 124, 830, 350, .20, 440, .20);
  for (int i = 0; i < MODEM_DIGITS; ++i) {
    int digit = number[i] - '0';
    tone(line, MODEM_DIAL + MODEM_DIGIT_MS * i, 90, low[digit], .184, high[digit], .228);
  }
}

/* V.21 low and high channels. Repeat a 60-bit V.8 menu, framed 8N1,
 * then end the caller's transmission with three zero octets (CJ). */
static void menu_signal(float *line, int answering) {
  static const unsigned char menu[] = {0xe0, 0xc1, 0x45, 0x13, 0x90};
  int start = MODEM_MENU + (answering ? 400 : 0);
  int n = MS(answering ? 600 : 900);
  double phase = 0;
  for (int i = 0; i < n; ++i) {
    int b = i * 300 / MODEM_RATE;
    int slot = b % 60 / 10;
    int octet = slot ? menu[slot - 1] : 0;
    int frame = slot ? (octet << 1) | 512 : 1023;
    if (!answering && b >= 240) frame = 512;
    int mark = (frame >> (b % 10)) & 1;
    phase += RAD * ((answering ? 1650 : 980) + (mark ? 0 : 200));
    line[MS(start) + i] += edge(i, n) * (answering ? .21 : .17) * sin(phase);
  }
}

static void answer(float *line) {
  int n = MS(MODEM_MENU + 400 - MODEM_ANSWER);
  for (int i = 0; i < n; ++i) {
    double t = i * RAD;
    int sign = (i * 1000 / (MODEM_RATE * 450)) % 2 ? -1 : 1;
    line[MS(MODEM_ANSWER) + i] += .234 * sign * edge(i, n) * (1 + .2 * sin(15 * t)) * sin(2100 * t);
  }
  menu_signal(line, 0);
  menu_signal(line, 1);
}

/* The two short, raspy "bongs" are a comb of tones, each with a
 * particular starting phase (V.34 table 17). One period is 147 samples. */
static void probe(float *line, int start, double gain) {
  static const int signs[] = {1, -1, 1, 1, 1,  0, 1,  0,  1,  1,  -1, 0, 1,
                              1, -1, 0, 1, -1, 1, -1, -1, -1, -1, 1,  1};
  double cycle[MODEM_RATE / 150] = {0};
  for (int i = 0; i < MODEM_RATE / 150; ++i)
    for (int h = 1; h <= 25; ++h)
      cycle[i] += signs[h - 1] * cos(i * RAD * 150 * h);
  for (int i = 0; i < MS(560); ++i) {
    double level = i < MS(160) ? 2 : 1;
    line[MS(start) + i] += gain * level * cycle[i % (MODEM_RATE / 150)] * edge(i, MS(560));
  }
}

/* Approximate the short phase-coded INFO bursts, followed by A/B
 * carriers and a phase reversal. The payload is decorative. */
static void carrier(float *line, int start, int ms, int info_ms, int answering) {
  int sign = 1, last = -1;
  int f = answering ? 2400 : 1200;
  for (int i = 0; i < MS(ms); ++i) {
    int b = i * 600 / MODEM_RATE;
    if (i < MS(info_ms) && b != last && (0x4ef72ab1u >> (b % 32) & 1)) sign = -sign;
    last = b;
    if (i == MS(ms - 10)) sign = -sign;
    double v = sign * sin(f * RAD * i);
    if (answering) v += .5 * sin(1800 * RAD * i);
    line[MS(start) + i] += (answering ? .19 : .16) * v * edge(i, MS(ms));
  }
}

static void probing(float *line) {
  carrier(line, MODEM_PROBE, 225, 85, 0);
  carrier(line, MODEM_PROBE, 175, 85, 1);
  carrier(line, 7760, 90, 0, 1);
  probe(line, 7850, .051);
  carrier(line, 8400, 280, 0, 0);
  carrier(line, 8560, 60, 0, 1);
  probe(line, 8680, .042);
  carrier(line, 9220, 195, 175, 0);
  carrier(line, 9240, 155, 0, 1);
  carrier(line, 9415, 235, 235, 1);
}

/* Build the training waveform one complex symbol at a time. At 3200 baud
 * the impulse response repeats every 64 symbol offsets on our sample grid.
 * Cache a short, windowed sinc for the sub-sample delays. */
enum { BAUD = 3200, PHASES = 64, RADIUS = 27 };
typedef double Pulse[PHASES][2 * RADIUS + 1];

static void make_pulse(Pulse pulse) {
  for (int p = 0; p < PHASES; ++p)
    for (int j = -RADIUS; j <= RADIUS; ++j) {
      double t = (j - (double)p / PHASES) * BAUD / MODEM_RATE;
      double x = PI * t;
      pulse[p][j + RADIUS] = x == 0 ? 1 : sin(x) / x * (.5 + .5 * cos(x / 4));
    }
}

static void training(float *line, Pulse pulse, int start, int duration, int answering, int duplex) {
  int n = MS(duration);
  double carrier_hz = answering ? 1920 : 12800. / 7;
  double gain = duplex ? .20 : (answering ? .30 : .25);
  uint32_t state = 0;
  for (int s = 0; s * MODEM_RATE / BAUD < n; ++s) {
    double angle, level = 1;
    if (s < 144) {
      /* S and inverted S. */
      angle = (s % 2) * PI / 2 + (s >= 128 ? PI : 0);
    } else if (!duplex && s < 144 + 288) {
      int k = (s - 144) / 4;
      angle = PI / 6 * (k * (s % 4) + (k % 3 == 1 ? 4 : 0)); /* PP, equation 10-1 */
    } else {
      /* TRN: each direction scrambles a string of ones at symbol rate. */
      for (int b = 0; b < (duplex ? 4 : 2); ++b) {
        unsigned bit = 1 ^ (state >> (answering ? 4 : 17)) ^ (state >> 22);
        state = (state << 1) | (bit & 1);
      }
      angle = -(int)(state & 3) * (PI / 2);
      if (duplex) {
        double x = state & 4 ? 3 : 1, y = state & 8 ? 3 : 1;
        level = sqrt((x * x + y * y) / 10);
        angle += atan2(y, x);
      }
    }
    int center = s * MODEM_RATE / BAUD;
    int phase = s * MODEM_RATE % BAUD * PHASES / BAUD;
    double a = gain * level * cos(angle), b = gain * level * sin(angle);
    for (int j = -RADIUS; j <= RADIUS; ++j) {
      int i = center + j;
      if (i < 0 || i >= n) continue;
      double t = RAD * carrier_hz * i;
      line[MS(start) + i] += pulse[phase][j + RADIUS] * edge(i, n) * (a * cos(t) - b * sin(t));
    }
  }
}

/* Cascaded two-pole Butterworth filters for the narrow phone line and
 * small speaker. Use the same filter history across all stage transitions. */
static void filter(float *line, int samples, double hz, int highpass) {
  double k = tan(PI * hz / MODEM_RATE);
  double norm = 1 / (1 + sqrt(2.) * k + k * k);
  double b = highpass ? norm : k * k * norm;
  double a1 = 2 * (k * k - 1) * norm, a2 = 1 - 2 * sqrt(2.) * k * norm;
  double z1 = 0, z2 = 0;
  for (int i = 0; i < samples; ++i) {
    double x = line[i] * b, y = x + z1;
    z1 = (highpass ? -2 : 2) * x - a1 * y + z2;
    z2 = x - a2 * y;
    line[i] = y;
  }
}

static void speaker(float *line, int16_t *out, int samples) {
  uint32_t state = 0x86b324u;
  for (int i = 0; i < samples; ++i) {
    state = state * 1664525u + 1013904223u;
    line[i] += .005 * ((state >> 16) / 32768. - 1);
    if (i >= MS(19)) line[i] += .075 * line[i - MS(19)];
  }
  filter(line, samples, 285, 1);
  filter(line, samples, 3480, 0);
  filter(line, samples, 3550, 0);
  for (int i = 0; i < samples; ++i)
    out[i] = (int16_t)(23000 * edge(i, samples) * tanh(1.17 * line[i]));
}

unsigned modem_duration(enum ModemTrack track) {
  switch (track) {
  case HANDSHAKE:
    return MODEM_DURATION;
  case BUSY_TONE:
    return 4700;
  case RING_OUT:
    return 5910;
  case VACANT_LINE:
    return 4300;
  }
  return 0;
}

int16_t *modem_render(const char *number, enum ModemTrack track) {
  int samples = MS(modem_duration(track));
  if (!samples || !number || strlen(number) != MODEM_DIGITS ||
      strspn(number, "0123456789") != MODEM_DIGITS)
    return NULL;
  int16_t *out = malloc(samples * sizeof *out);
  if (!out) return NULL;
  float *line = calloc(samples, sizeof *line);
  if (!line) {
    free(out);
    return NULL;
  }
  dial(line, number);
  if (track == BUSY_TONE) {
    for (int i = 0; i < 2; i++)
      tone(line, MODEM_RING + 1000 * i, 500, 480, .16, 620, .16);
  } else if (track == VACANT_LINE) {
    for (int i = 0; i < 3; i++)
      tone(line, MODEM_RING + 335 * i, 330, 950 + 450 * i, .21, 0, 0);
  } else {
    tone(line, MODEM_RING, 2000, 440, .16, 480, .16);
    if (track == HANDSHAKE) {
      Pulse pulse;
      relay(line, 5025, -.28);
      answer(line);
      probing(line);
      make_pulse(pulse);
      training(line, pulse, MODEM_TRAIN, 1190, 1, 0);
      training(line, pulse, 10900, 1040, 0, 0);
      training(line, pulse, 11930, 1470, 1, 1);
      training(line, pulse, 11975, 1425, 0, 1);
    }
  }
  speaker(line, out, samples);
  free(line);
  return out;
}
