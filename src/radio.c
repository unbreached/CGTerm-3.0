/* The only sources are the public mounts below. All I/O and decoding
 * run on a worker. No user or board data goes into the request. */
#include <math.h>
#include <curl/curl.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "radio.h"
#include "net.h"
#include "modem_audio.h"

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "vendor/dr_mp3.h"

#define STREAM(name, host, path)                                                                       \
  { name, host, "https://" host "/listen/" path }
const RadioStation stations[RADIO_STATIONS] = {
    STREAM("24/7 Chiptune Radio", "radio.zelerk.com", "chiptune/stream.mp3"),
    STREAM("The SID Station", "c64radio.com", "the_sid_station/radio.mp3"),
    STREAM("The MOD Station", "amiga-radio.com", "the_mod_station/radio.mp3"),
    STREAM("The DOS Station", "dosradio.com", "the-dos-station/radio.mp3")};
#undef STREAM
enum { WINDOW_SAMPLES = 1024 };
static Sint16 recent[WINDOW_SAMPLES];
static unsigned written;
static float spectrum[RADIO_BANDS];
enum { CAPACITY = 5 * MODEM_RATE };
static SDL_Thread *worker;
static atomic_int stopping;
static RadioInfo info = {.volume = 40};
static Sint16 queue[CAPACITY];
static unsigned head, queued;
static int duck, monitor_local;

void radio_monitor_local(int on) {
  SDL_LockAudio();
  monitor_local = on;
  written = 0;
  memset(recent, 0, sizeof recent);
  SDL_UnlockAudio();
}

typedef struct {
  drmp3dec decoder;
  Uint8 compressed[8192];
  int filled;
  unsigned interval, music_left, tag_left, tag_size;
  char tag[255 * 16 + 1];
} Receiver;

void radio_mix(void *unused, Uint8 *stream, int len) {
  (void)unused;
  if (monitor_local) {
    const Sint16 *samples = (const Sint16 *)stream;
    for (int i = 0; i < len / 2; ++i) recent[written++ % WINDOW_SAMPLES] = samples[i];
    return;
  }
  if (info.state != RADIO_LIVE) return;
  Sint16 *out = (Sint16 *)stream;
  int gain = duck ? info.volume / 8 : info.volume;
  int peak = 0;
  for (int i = 0; i < len / 2 && queued; i++) {
    int sample = queue[head];
    recent[written++ % WINDOW_SAMPLES] = (Sint16)sample;
    if (abs(sample) > peak) peak = abs(sample);
    int v = out[i] + sample * gain / 100;
    out[i] = v < -32768 ? -32768 : v > 32767 ? 32767 : v;
    head = (head + 1) % CAPACITY;
    queued--;
  }
  info.peak = peak;
  if (!queued) info.state = RADIO_BUFFERING;
}

static int enqueue(const Sint16 *samples, int frames, int channels) {
  /* All four MP3 feeds use 44.1 kHz. Average each stereo pair and two
   * consecutive frames for the existing 22.05 kHz mono SDL device. */
  int count = frames / 2;
  for (;;) {
    if (atomic_load(&stopping)) return 0;
    SDL_LockAudio();
    if (CAPACITY - queued >= (unsigned)count) break;
    SDL_UnlockAudio();
    SDL_Delay(10);
  }
  for (int i = 0; i < count; ++i) {
    int sum = 0;
    for (int j = 0; j < channels * 2; ++j)
      sum += *samples++;
    queue[(head + queued++) % CAPACITY] = sum / (channels * 2);
  }
  if (queued >= MODEM_RATE / 2) info.state = RADIO_LIVE;
  SDL_UnlockAudio();
  return 1;
}

static int decode(Receiver *r, const Uint8 *data, size_t bytes) {
  while (bytes) {
    size_t n = sizeof r->compressed - r->filled;
    if (n > bytes) n = bytes;
    memcpy(r->compressed + r->filled, data, n);
    r->filled += (int)n;
    data += n;
    bytes -= n;
    /* Leave enough headroom for complete frames and sync detection. */
    int used = 0;
    while (r->filled - used >= 4096) {
      Sint16 pcm[DRMP3_MAX_SAMPLES_PER_FRAME];
      drmp3dec_frame_info f = {0};
      int frames = drmp3dec_decode_frame(&r->decoder, r->compressed + used, r->filled - used, pcm, &f);
      if (f.frame_bytes <= 0 || f.frame_bytes > r->filled - used) return 0;
      used += f.frame_bytes;
      if (frames && (f.sample_rate != 44100 || f.layer != 3 || (f.channels != 1 && f.channels != 2) ||
                     !enqueue(pcm, frames, f.channels)))
        return 0;
    }
    r->filled -= used;
    if (used) memmove(r->compressed, r->compressed + used, r->filled);
  }
  return 1;
}

/* ICY metadata may be split anywhere across curl callbacks. Never use
 * StreamUrl or interpret titles as terminal data. */
static void song(Receiver *r) {
  r->tag[r->tag_size] = 0;
  const char *s = strstr(r->tag, "StreamTitle='");
  if (!s) return;
  s += 13;
  const char *end = strstr(s, "';");
  if (!end) return;
  char title[sizeof info.title] = {0};
  size_t n = end - s;
  if (n >= sizeof title) n = sizeof title - 1;
  for (size_t i = 0; i < n; ++i)
    title[i] = (unsigned char)s[i] < 32 || s[i] == 127 ? ' ' : s[i];
  SDL_LockAudio();
  memcpy(info.title, title, sizeof title);
  SDL_UnlockAudio();
}

static size_t receive(char *ptr, size_t size, size_t count, void *arg) {
  Receiver *r = arg;
  size_t left = size * count;
  while (left) {
    if (atomic_load(&stopping)) return 0;
    if (!r->interval) return decode(r, (Uint8 *)ptr, left) ? size * count : 0;
    if (r->music_left) {
      size_t n = left < r->music_left ? left : r->music_left;
      if (!decode(r, (Uint8 *)ptr, n)) return 0;
      r->music_left -= n;
      ptr += n;
      left -= n;
    } else if (!r->tag_left) {
      r->tag_size = 0;
      r->tag_left = (Uint8)*ptr++ * 16;
      left--;
      if (!r->tag_left) r->music_left = r->interval;
    } else {
      size_t n = left < r->tag_left ? left : r->tag_left;
      memcpy(r->tag + r->tag_size, ptr, n);
      r->tag_size += n;
      r->tag_left -= n;
      left -= n;
      ptr += n;
      if (!r->tag_left) {
        song(r);
        r->music_left = r->interval;
      }
    }
  }
  return size * count;
}

static size_t headers(char *ptr, size_t size, size_t count, void *arg) {
  Receiver *r = arg;
  size_t n = size * count;
  if (n > 12 && n < 48 && !SDL_strncasecmp(ptr, "icy-metaint:", 12)) {
    char value[48] = {0};
    memcpy(value, ptr + 12, n - 12);
    unsigned long interval = strtoul(value, NULL, 10);
    if (!interval || interval > 1048576) return 0;
    r->interval = r->music_left = (unsigned)interval;
  }
  return n;
}

static int stream_station(void *arg) {
  const RadioStation *station = arg;
  Receiver *r = calloc(1, sizeof *r);
  CURL *easy = curl_easy_init();
  CURLM *multi = curl_multi_init();
  struct curl_slist *icy = curl_slist_append(NULL, "Icy-MetaData: 1");
  if (!r || !easy || !multi || !icy) goto done;
  drmp3dec_init(&r->decoder);
#define SET(opt, val)                                                                                  \
  if (curl_easy_setopt(easy, opt, val) != CURLE_OK) goto done
  SET(CURLOPT_URL, station->url);
  SET(CURLOPT_HTTPHEADER, icy);
  SET(CURLOPT_USERAGENT, "CGTerm-Signal/BBS-Radio");
  SET(CURLOPT_NOSIGNAL, 1L);
  SET(CURLOPT_FAILONERROR, 1L);
  SET(CURLOPT_CONNECTTIMEOUT_MS, 8000L);
  SET(CURLOPT_LOW_SPEED_LIMIT, 512L);
  SET(CURLOPT_LOW_SPEED_TIME, 15L);
  SET(CURLOPT_SSL_VERIFYPEER, 1L);
  SET(CURLOPT_SSL_VERIFYHOST, 2L);
  SET(CURLOPT_HEADERFUNCTION, headers);
  SET(CURLOPT_HEADERDATA, r);
  SET(CURLOPT_WRITEFUNCTION, receive);
  SET(CURLOPT_WRITEDATA, r);
#undef SET
  if (curl_multi_add_handle(multi, easy) != CURLM_OK) goto done;
  while (!atomic_load(&stopping)) {
    int running = 0;
    if (curl_multi_perform(multi, &running) != CURLM_OK || !running ||
        curl_multi_poll(multi, NULL, 0, 60, NULL) != CURLM_OK)
      break;
  }
  curl_multi_remove_handle(multi, easy);
done:
  if (multi) curl_multi_cleanup(multi);
  if (easy) curl_easy_cleanup(easy);
  curl_slist_free_all(icy);
  free(r);
  SDL_LockAudio();
  if (!atomic_load(&stopping)) info.state = RADIO_ERROR;
  SDL_UnlockAudio();
  return 0;
}

void radio_stop(void) {
  if (!worker && info.state == RADIO_OFF) return;
  if (worker) {
    atomic_store(&stopping, 1);
    SDL_WaitThread(worker, NULL);
    worker = NULL;
  }
  memset(spectrum, 0, sizeof spectrum);
  SDL_LockAudio();
  info.state = RADIO_OFF;
  info.title[0] = 0;
  info.peak = head = queued = written = 0;
  memset(recent, 0, sizeof recent);
  SDL_UnlockAudio();
}

int radio_start(int station) {
  static int registered;
  if ((unsigned)station >= RADIO_STATIONS) return 0;
  radio_stop();
  if (!net_curl_init() || SDL_GetAudioStatus() != SDL_AUDIO_PLAYING) return 0;
  if (!registered) {
    if (atexit(radio_stop)) return 0;
    registered = 1;
  }
  atomic_store(&stopping, 0);
  SDL_LockAudio();
  info.state = RADIO_BUFFERING;
  info.station = station;
  SDL_UnlockAudio();
  worker = SDL_CreateThread(stream_station, (void *)&stations[station]);
  if (!worker) {
    SDL_LockAudio();
    info.state = RADIO_ERROR;
    SDL_UnlockAudio();
  }
  return worker != NULL;
}

RadioInfo radio_info(void) {
  if (!worker) return info;
  SDL_LockAudio();
  RadioInfo snapshot = info;
  SDL_UnlockAudio();
  return snapshot;
}

void radio_volume(int percent) {
  if (worker) SDL_LockAudio();
  info.volume = percent < 0 ? 0 : percent > 100 ? 100 : percent;
  if (worker) SDL_UnlockAudio();
}

void radio_duck(int on) {
  if (worker) SDL_LockAudio();
  duck = on;
  if (worker) SDL_UnlockAudio();
}

void radio_toggle_mute(void) {
  static int previous = 40;
  int level = radio_info().volume;
  if (level) previous = level;
  radio_volume(level ? 0 : previous);
}

/* Only copy the last 46 ms while holding the audio lock. Windowing and
 * the log-spaced Goertzel filters run on the UI thread, once per block. */
void radio_spectrum(float levels[RADIO_BANDS]) {
  static unsigned last;
  static double window[WINDOW_SAMPLES], coeff[RADIO_BANDS];
  Sint16 raw[WINDOW_SAMPLES];
  double frame[WINDOW_SAMPLES];
  if (worker || monitor_local) SDL_LockAudio();
  unsigned count = written;
  int live = monitor_local || info.state == RADIO_LIVE;
  if (live && count != last) {
    unsigned pos = count % WINDOW_SAMPLES;
    memcpy(raw, recent + pos, (WINDOW_SAMPLES - pos) * sizeof *raw);
    memcpy(raw + WINDOW_SAMPLES - pos, recent, pos * sizeof *raw);
  }
  if (worker || monitor_local) SDL_UnlockAudio();
  if (!live) {
    last = 0;
    memset(spectrum, 0, sizeof spectrum);
  } else if (count != last) {
    if (!window[1]) {
      const double tau = 6.283185307179586;
      for (int i = 0; i < WINDOW_SAMPLES; i++)
        window[i] = .5 - .5 * cos(tau * i / (WINDOW_SAMPLES - 1));
      for (int b = 0; b < RADIO_BANDS; b++) {
        double hz = 65 * pow(145., (double)b / (RADIO_BANDS - 1));
        coeff[b] = 2 * cos(tau * hz / MODEM_RATE);
      }
    }
    for (int i = 0; i < WINDOW_SAMPLES; i++)
      frame[i] = raw[i] * window[i];
    double decay = fmin(1., (count - last) * 2.8 / MODEM_RATE);
    last = count;
    for (int b = 0; b < RADIO_BANDS; b++) {
      double a = 0, z = 0;
      for (int i = 0; i < WINDOW_SAMPLES; i++) {
        double next = frame[i] + coeff[b] * a - z;
        z = a;
        a = next;
      }
      double power = (a * a + z * z - coeff[b] * a * z) / (256. * 256.);
      double level = (10. * log10(1. + power) - 17. + .35 * b) / 65.;
      spectrum[b] = (float)fmax(0, fmax(spectrum[b] - decay, fmin(level, 1)));
    }
  }
  memcpy(levels, spectrum, sizeof spectrum);
}
