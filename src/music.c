/*
 * music.c — XM/MOD/IT tracker music playback.
 * macOS/Linux: native libopenmpt + raw SDL audio.
 * Windows release zip: SDL_mixer + libmikmod (bundled with the zip).
 * Native MSYS2 build without SDL_mixer 1.2: the libopenmpt path below.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <SDL.h>
#include "music.h"
#ifdef CGTERM_NATIVE_SID
#include "sid_player.h"
static SidPlayer *sid;
#endif
#include "radio.h"
#include "paths.h"
#include "sound.h"

#if defined(WINDOWS) && defined(HAVE_SDL_MIXER)

#include <SDL_mixer.h>

static Mix_Music *current_music = NULL;
static int music_initok = 0;

#define MAX_SFX 8
static Mix_Chunk *sfx_chunks[MAX_SFX];
static int sfx_is_wav[MAX_SFX];   /* 1 = Mix_LoadWAV (Mix_FreeChunk), 0 = raw (free) */
static int sfx_count = 0;         /* number of slots in use */

int music_init(void) {
  if (music_initok) return 0;
  if (Mix_OpenAudio(22050, AUDIO_S16, 1, 1024) < 0) {
    printf("SDL_mixer init failed: %s\n", Mix_GetError());
    return 1;
  }
  Mix_AllocateChannels(4);
  Mix_SetPostMix(radio_mix, NULL);
  music_initok = 1;
  printf("[+] SDL_mixer initialized (XM/MOD/IT support via libmikmod)\n");
  return 0;
}

int music_play(const char *filename) {
  if (!music_initok) return 1;
  /* Keep the active tune if a replacement cannot be decoded. */
  Mix_Music *next = Mix_LoadMUS(filename);
  if (!next) {
    printf("Couldn't load music %s: %s\n", filename, Mix_GetError());
    return 1;
  }
  if (Mix_PlayMusic(next, -1) < 0) {
    printf("Couldn't play music: %s\n", Mix_GetError());
    Mix_FreeMusic(next);
    return 1;
  }
  if (current_music) Mix_FreeMusic(current_music);
  current_music = next;
  return 0;
}

void music_stop(void) {
  if (!music_initok) return;
  Mix_HaltMusic();
  if (current_music) {
    Mix_FreeMusic(current_music);
    current_music = NULL;
  }
}

void music_set_volume(int vol) {
  if (!music_initok) return;
  Mix_VolumeMusic(vol);
}

int music_is_playing(void) {
  if (!music_initok) return 0;
  return Mix_PlayingMusic();
}

/* find a free SFX slot, or -1 if the table is full */
static int sfx_find_free_slot(void) {
  int i;
  for (i = 0; i < MAX_SFX; i++) {
    if (sfx_chunks[i] == NULL) return i;
  }
  return -1;
}

int music_load_sfx(const char *filename) {
  Mix_Chunk *chunk;
  int slot;
  if (!music_initok) return -1;
  if ((slot = sfx_find_free_slot()) < 0) return -1;
  chunk = Mix_LoadWAV(filename);
  if (!chunk) {
    printf("Couldn't load SFX %s: %s\n", filename, Mix_GetError());
    return -1;
  }
  sfx_chunks[slot] = chunk;
  sfx_is_wav[slot] = 1;
  sfx_count++;
  return slot;
}

int music_load_sfx_raw(void *buf, unsigned int len) {
  Mix_Chunk *chunk;
  int slot;
  if (!music_initok) return -1;
  if ((slot = sfx_find_free_slot()) < 0) return -1;
  chunk = (Mix_Chunk *)malloc(sizeof(Mix_Chunk));
  if (!chunk) return -1;
  chunk->allocated = 0;
  chunk->abuf = (Uint8 *)buf;
  chunk->alen = len;
  chunk->volume = MIX_MAX_VOLUME;
  sfx_chunks[slot] = chunk;
  sfx_is_wav[slot] = 0;
  sfx_count++;
  return slot;
}

void music_free_sfx(int id) {
  if (!music_initok || id < 0 || id >= MAX_SFX) return;
  if (sfx_chunks[id]) {
    Mix_HaltChannel(-1);
    if (sfx_is_wav[id]) {
      Mix_FreeChunk(sfx_chunks[id]);   /* Mix owns abuf — must use Mix_FreeChunk */
    } else {
      free(sfx_chunks[id]);            /* raw chunk: abuf is owned by the caller */
    }
    sfx_chunks[id] = NULL;
    sfx_is_wav[id] = 0;
    if (sfx_count > 0) sfx_count--;    /* reclaim the slot so the table can't exhaust */
  }
}

void music_play_sfx(int id) {
  if (!music_initok || id < 0 || id >= MAX_SFX || !sfx_chunks[id]) return;
  Mix_PlayChannel(-1, sfx_chunks[id], 0);
}

int music_sfx_playing(void) {
  if (!music_initok) return 0;
  return Mix_Playing(-1);
}

void music_shutdown(void) {
  int i;
  music_stop();
  for (i = 0; i < MAX_SFX; i++) {
    if (sfx_chunks[i]) {
      if (sfx_is_wav[i]) Mix_FreeChunk(sfx_chunks[i]);
      else free(sfx_chunks[i]);
      sfx_chunks[i] = NULL;
      sfx_is_wav[i] = 0;
    }
  }
  sfx_count = 0;
  if (music_initok) {
    Mix_CloseAudio();
    music_initok = 0;
  }
}

#else /* macOS/Linux, and Windows without SDL_mixer: libopenmpt + raw SDL audio */

#define USE_SIMPLE_AUDIO

#ifdef USE_SIMPLE_AUDIO

#include <libopenmpt/libopenmpt.h>
#define HAVE_OPENMPT

static int music_initok = 0;
static int music_playing = 0;
static int paused;
static int current_volume = 64; /* 0-128 */

/* Simple music sequencer for C64-style melodies */
typedef struct {
    double frequency;
    int duration;  /* in samples */
} Note;

/* Simple melody inspired by retro computer music */
static Note demo_melody[] = {
    {523.25, 11025},  /* C5 - 0.5 seconds */
    {659.25, 11025},  /* E5 */
    {783.99, 11025},  /* G5 */
    {1046.5, 11025},  /* C6 */
    {783.99, 11025},  /* G5 */
    {659.25, 11025},  /* E5 */
    {523.25, 22050},  /* C5 - 1 second */
    {493.88, 11025},  /* B4 */
    {523.25, 11025},  /* C5 */
    {587.33, 11025},  /* D5 */
    {659.25, 22050},  /* E5 - 1 second */
    {0, 0}            /* End marker */
};

static int current_note = 0;
static int note_samples_played = 0;

/* Native XM module playback support */
#ifdef HAVE_OPENMPT
static openmpt_module *xm_module = NULL;
static int xm_loaded = 0;
#endif

#ifdef HAVE_OPENMPT
/* Native XM module loader using libopenmpt */
static int load_xm_file(const char *filename) {
  FILE *file;
  long file_size;
  unsigned char *file_data;

  /* Open and read the XM file */
  file = fopen(filename, "rb");
  if (!file) {
    printf("[!] Cannot open XM file: %s\n", filename);
    return 0;
  }

  /* Get file size */
  fseek(file, 0, SEEK_END);
  file_size = ftell(file);
  fseek(file, 0, SEEK_SET);

  if (file_size <= 0 || file_size > 16 * 1024 * 1024) {
    printf("[!] Invalid or empty XM file: %s\n", filename);
    fclose(file);
    return 0;
  }

  /* Allocate buffer and read file */
  file_data = malloc(file_size);
  if (!file_data) {
    printf("[!] Cannot allocate XM file buffer\n");
    fclose(file);
    return 0;
  }

  if (fread(file_data, 1, file_size, file) != file_size) {
    printf("[!] Error reading XM file\n");
    free(file_data);
    fclose(file);
    return 0;
  }
  fclose(file);

  /* Create OpenMPT module, then publish it to the callback atomically. */
  {
    openmpt_module *mod = openmpt_module_create_from_memory2(file_data, file_size,
                                                   NULL, NULL, NULL, NULL,
                                                   NULL, NULL, NULL);
    free(file_data);

    if (!mod) {
      printf("[!] Failed to load XM module: %s\n", filename);
      return 0;
    }

    openmpt_module_set_repeat_count(mod, -1);   /* gapless loop, no seek glitch */

    /* Do not discard the current track if its replacement fails. */
    SDL_LockAudio();
    openmpt_module *old = xm_module;
#ifdef CGTERM_NATIVE_SID
    SidPlayer *old_sid = sid;
    sid = NULL;
#endif
    xm_module = mod;
    xm_loaded = 1;
    paused = 0;
    SDL_UnlockAudio();
#ifdef CGTERM_NATIVE_SID
    sid_close(old_sid);
#endif
    if (old) openmpt_module_destroy(old);
  }
  return 1;
}
#else
static int load_xm_file(const char *filename) {
  printf("[!] XM module support requires libopenmpt: %s\n", filename);
  return 0;
}
#endif

/* Audio callback for XM module playback */
static void music_audio_callback(void *userdata, Uint8 *stream, int len) {
  /* Clear the audio buffer first */
  memset(stream, 0, len);

  /* Sound effects (bell, modem dial) are mixed in at the end, so they play
   * with or without music; the device is therefore never paused. */
  if (music_playing && !paused) {
    Sint16 *samples = (Sint16*)stream;
    int sample_count = len / 2; /* 16-bit samples */
    int xm_rendered = 0;

#ifdef CGTERM_NATIVE_SID
    if (sid) {
      if (!sid_render(sid, samples, sample_count)) music_playing = 0;
      for (int i = 0; i < sample_count; i++)
        samples[i] = (Sint16)(samples[i] * current_volume / 128);
      xm_rendered = 1;
    }
#endif
    /* Render tracker audio if loaded. */
#ifdef HAVE_OPENMPT
    if (xm_loaded && xm_module) {
      size_t frames_rendered = openmpt_module_read_mono(
        xm_module,
        22050,  /* sample rate */
        sample_count,
        samples
      );

      /* Apply volume scaling */
      double volume_scale = current_volume / 128.0;
      for (int i = 0; i < frames_rendered; i++) {
        samples[i] = (Sint16)(samples[i] * volume_scale);
      }

      /* If module finished, restart it */
      if (frames_rendered < sample_count) {
        openmpt_module_set_position_seconds(xm_module, 0.0);
      }
      xm_rendered = 1;
    }
#endif

    /* Priority 2: Fall back to melody if no XM */
    if (!xm_rendered) {
      static double phase = 0.0;
      double sample_rate = 22050.0;
      double amplitude = 12000.0 * (current_volume / 128.0);

      for (int i = 0; i < sample_count; i++) {
        /* Check if current note is finished */
        if (demo_melody[current_note].frequency == 0) {
          current_note = 0;
          note_samples_played = 0;
          phase = 0.0;
        }

        /* Check if we need to advance to next note */
        if (note_samples_played >= demo_melody[current_note].duration) {
          current_note++;
          note_samples_played = 0;
          phase = 0.0;
          if (demo_melody[current_note].frequency == 0) {
            current_note = 0;
          }
        }

        /* Generate current note */
        double frequency = demo_melody[current_note].frequency;
        double sample = 0.0;

        if (frequency > 0) {
          sample = sin(phase) * amplitude;
          phase += (2.0 * M_PI * frequency) / sample_rate;
          if (phase >= 2.0 * M_PI) {
            phase -= 2.0 * M_PI;
          }
        }

        samples[i] = (Sint16)sample;
        note_samples_played++;
      }
    }
  }

  radio_mix(NULL, stream, len);
  sound_mix_into((Sint16 *)stream, len / 2);
}

int music_init(void) {
  SDL_AudioSpec want, have;

  if (music_initok) return 0;

  /* Configure audio specifications */
  memset(&want, 0, sizeof(want));
  want.freq = 22050;
  want.format = AUDIO_S16SYS;
  want.channels = 1;
  want.samples = 512;
  want.callback = music_audio_callback;
  want.userdata = NULL;

  /* obtained == NULL: SDL converts to whatever the backend really gives us,
   * so the callback can always render 22050 Hz / S16 / mono. */
  if (SDL_OpenAudio(&want, NULL) < 0) {
    printf("SDL audio init failed: %s\n", SDL_GetError());
    return 1;
  }
  (void)have;

  music_initok = 1;
  sound_attach_to_music_device();
  SDL_PauseAudio(0);   /* run the device so sound effects work before any music */
  printf("[+] Audio initialized (22050 Hz mono, XM via libopenmpt, SFX mixed)\n");
  return 0;
}


int music_play(const char *filename) {
  if (!music_initok) {
    printf("[!] Audio not initialized - cannot play music\n");
    return 1;
  }

  /* Try to load XM module first */
  if (load_xm_file(filename)) {
    printf("[+] Playing native XM module: %s\n", filename);
  } else {
    printf("[+] XM load failed, using fallback melody for: %s\n", filename);
    /* Reset music sequencer for melody fallback */
    current_note = 0;
    note_samples_played = 0;
  }

  /* Start audio playback */
  SDL_LockAudio();
  music_playing = 1;
  paused = 0;
  SDL_UnlockAudio();
  SDL_PauseAudio(0); /* Unpause audio - start playback */

  printf("[+] Audio playback started (volume: %d/128)\n", current_volume);
  return 0;
}


void music_stop(void) {
  if (!music_initok) return;

  /* keep the device running: sound effects are mixed by the same callback */
  SDL_LockAudio();
  music_playing = 0;
#ifdef CGTERM_NATIVE_SID
  SidPlayer *old_sid = sid;
  sid = NULL;
#endif
  SDL_UnlockAudio();
#ifdef CGTERM_NATIVE_SID
  sid_close(old_sid);
#endif
  printf("[+] Music stopped\n");
}

void music_set_volume(int vol) {
  if (!music_initok) return;

  SDL_LockAudio();
  current_volume = (vol > 128) ? 128 : ((vol < 0) ? 0 : vol);
  SDL_UnlockAudio();
  printf("[+] Volume set to %d\n", current_volume);
}

int music_is_playing(void) {
  if (!music_initok) return 0;
  SDL_LockAudio();
  int playing = music_playing;
  SDL_UnlockAudio();
  return playing;
}


/* Sound effects: samples live in sound.c's table and are mixed into this
 * device's callback (sound_mix_into). These used to be printf-only stubs,
 * which left the bell and the whole modem dial soundtrack silent on
 * macOS/Linux. */
int music_load_sfx(const char *filename) {
  if (!music_initok) return -1;
  return sound_load_sample(filename);
}

/* buf stays owned by the caller (modem.c frees it after music_free_sfx) */
int music_load_sfx_raw(void *buf, unsigned int len) {
  if (!music_initok) return -1;
  return sound_register_buffer((Uint8 *)buf, len);
}

void music_free_sfx(int id) {
  if (!music_initok) return;
  sound_unregister_buffer(id);
}

void music_play_sfx(int id) {
  if (!music_initok) return;
  sound_start_sample(id);
}

int music_sfx_playing(void) {
  if (!music_initok) return 0;
  return sound_is_playing();
}

void music_shutdown(void) {
  music_stop();

  /* Clean up XM module under the audio lock: classic SDL 1.2 may still be
   * inside the callback rendering it. */
#ifdef HAVE_OPENMPT
  if (xm_module) {
    SDL_LockAudio();
    xm_loaded = 0;
    openmpt_module_destroy(xm_module);
    xm_module = NULL;
    SDL_UnlockAudio();
  }
#endif

  if (music_initok) {
    SDL_CloseAudio();
    music_initok = 0;
    printf("[+] Audio system shutdown\n");
  }
}

#else  /* !USE_SIMPLE_AUDIO — stubs */

int music_init(void) {
  printf("[*] Music system disabled (no audio support compiled)\n");
  return 1;
}

int music_play(const char *filename) {
  printf("[*] Music play requested but disabled: %s\n", filename);
  (void)filename;
  return 1;
}

void music_stop(void) {
  printf("[*] Music stop requested but disabled\n");
}

void music_set_volume(int vol) {
  printf("[*] Volume change requested but disabled: %d\n", vol);
  (void)vol;
}

int music_is_playing(void) { return 0; }
void music_shutdown(void) {}
int music_load_sfx(const char *filename) { (void)filename; return -1; }
int music_load_sfx_raw(void *buf, unsigned int len) { (void)buf; (void)len; return -1; }
void music_free_sfx(int id) { (void)id; }
void music_play_sfx(int id) { (void)id; }
int music_sfx_playing(void) { return 0; }

#endif /* USE_SIMPLE_AUDIO */

#endif /* WINDOWS / !WINDOWS */

/* Called on startup and when enabling audio after a muted launch. */
int music_init_terminal(int volume) {
  static int ready;
  if (!ready) {
    char bell[1024];
    path_build_asset(bell, sizeof bell, "bell.wav");
    music_preload_mikmod();
    if (music_init() == 0) {
      sound_bell = music_load_sfx(bell);
      sound_set_sfx_hook(music_play_sfx);
    } else if (sound_init() == 0) {
      sound_bell = sound_load_sample(bell);
    } else {
      return 0;
    }
    ready = 1;
  }
  music_set_volume(volume);
  return 1;
}

/* User media must report decode errors. The built-in intro is the only
 * place where playing a fallback melody is appropriate. */
int music_play_local(const char *filename) {
#if defined(WINDOWS) && defined(HAVE_SDL_MIXER)
  return music_play(filename) == 0;
#elif defined(HAVE_OPENMPT)
  if (!music_initok || !load_xm_file(filename)) return 0;
  SDL_LockAudio();
  music_playing = 1;
  paused = 0;
  SDL_UnlockAudio();
  SDL_PauseAudio(0);
  return 1;
#else
  (void)filename;
  return 0;
#endif
}

int music_native_sid(void) {
#ifdef CGTERM_NATIVE_SID
  return 1;
#else
  return 0;
#endif
}

/* Owned and swapped by the main thread. A failed load preserves the
 * previous tune. Keep file I/O and object destruction outside the lock. */
int music_play_sid(const char *filename) {
#ifdef CGTERM_NATIVE_SID
  if (!music_initok) return 0;
  SidPlayer *next = sid_open(filename);
  if (!next) return 0;
  SDL_LockAudio();
  SidPlayer *old = sid;
  openmpt_module *old_module = xm_module;
  xm_module = NULL;
  xm_loaded = 0;
  sid = next;
  music_playing = 1;
  paused = 0;
  SDL_UnlockAudio();
  if (old_module) openmpt_module_destroy(old_module);
  sid_close(old);
  SDL_PauseAudio(0);
  return 1;
#else
  (void)filename;
  return 0;
#endif
}

const char *music_sid_title(void) {
#ifdef CGTERM_NATIVE_SID
  return sid_title(sid);
#else
  return "";
#endif
}

void music_pause_local(int pause) {
  if (!music_initok) return;
#if defined(WINDOWS) && defined(HAVE_SDL_MIXER)
  if (pause)
    Mix_PauseMusic();
  else
    Mix_ResumeMusic();
#else
  SDL_LockAudio();
  paused = pause;
  SDL_UnlockAudio();
#endif
}
