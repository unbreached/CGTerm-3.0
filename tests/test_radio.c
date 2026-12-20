/* Exercise fragmented ICY framing and the mixer with no network. The live
 * station check is opt-in and uses the same dummy SDL device. */
#include <assert.h>
#include "../src/radio.c"

int net_curl_init(void) { return curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK; }
static void audio(void *arg, Uint8 *stream, int len) {
  memset(stream, 0, len);
  radio_mix(arg, stream, len);
}

int main(int argc, char **argv) {
  assert(SDL_Init(SDL_INIT_AUDIO) == 0);
  SDL_AudioSpec want = {0};
  want.freq = MODEM_RATE;
  want.channels = 1;
  want.format = AUDIO_S16SYS;
  want.samples = 512;
  want.callback = audio;
  assert(!SDL_OpenAudio(&want, NULL));
  Receiver *r = calloc(1, sizeof *r);
  assert(r);
  char h[] = "IcY-MeTaInT: 3\r\n";
  assert(headers(h, 1, strlen(h), r) == strlen(h));
  char body[] = "abc\x02"
                "StreamTitle='line\none';         "
                "def\0ghi";
  for (size_t i = 0; i < sizeof body - 1; i++)
    assert(receive(body + i, 1, 1, r) == 1);
  assert(!strcmp(info.title, "line one"));
  assert(r->filled == 9 && !memcmp(r->compressed, "abcdefghi", 9));
  char max[4081] = {0};
  max[0] = (char)255;
  assert(receive(max, 1, sizeof max, r) == sizeof max && r->music_left == 3);
  free(r);

  Sint16 in[] = {4000, 4000, 6000, 6000, 16000, 16000, 16000, 16000};
  Sint16 out[] = {0, 25000};
  assert(enqueue(in, 4, 2));
  info.state = RADIO_LIVE;
  radio_volume(200);
  radio_mix(NULL, (Uint8 *)out, sizeof out);
  assert(out[0] == 5000 && out[1] == 32767 && !queued && info.state == RADIO_BUFFERING);
  assert(enqueue(in, 4, 2));
  info.state = RADIO_LIVE;
  radio_volume(40);
  radio_duck(1);
  memset(out, 0, sizeof out);
  radio_mix(NULL, (Uint8 *)out, sizeof out);
  assert(out[0] == 250 && out[1] == 800);
  radio_duck(0);
  radio_volume(65);
  radio_toggle_mute();
  assert(radio_info().volume == 0);
  radio_toggle_mute();
  assert(radio_info().volume == 65);
  assert(!radio_start(-1) && !radio_start(RADIO_STATIONS));
  for (int trial = 0; trial < 3; trial++) {
    float levels[RADIO_BANDS];
    Sint16 output[WINDOW_SAMPLES] = {0};
    head = 0;
    queued = WINDOW_SAMPLES + 1;
    double hz = trial == 0 ? 105. : trial == 1 ? 4250. : 0.;
    for (int i = 0; i < WINDOW_SAMPLES; i++)
      queue[i] = (Sint16)(9000 * sin(6.28318530718 * hz * i / MODEM_RATE));
    info.state = RADIO_LIVE;
    memset(spectrum, 0, sizeof spectrum);
    radio_mix(NULL, (Uint8 *)output, sizeof output);
    radio_spectrum(levels);
    int peak = 0;
    for (int i = 1; i < RADIO_BANDS; i++)
      if (levels[i] > levels[peak]) peak = i;
    if (trial == 0) assert(peak < 7 && levels[peak] > .6);
    if (trial == 1) assert(peak > 20 && levels[peak] > .5);
    if (trial == 2) assert(levels[peak] == 0);
  }
  radio_stop();
  radio_volume(40);
  puts("BBS Radio: fragmented ICY, metadata limits, mixing, volume and modem ducking passed");
  if (argc > 1 && !strcmp(argv[1], "--live")) {
    SDL_PauseAudio(0);
    for (int i = 0; i < RADIO_STATIONS; ++i) {
      printf("Testing %s\n", stations[i].host);
      assert(radio_start(i));
      int samples = 0;
      for (int j = 0; j < 120 && samples < 10; j++) {
        SDL_Delay(100);
        RadioInfo now = radio_info();
        if (now.state == RADIO_LIVE && now.peak && now.station == i) samples++;
        if (now.state == RADIO_ERROR) break;
      }
      radio_stop();
      assert(samples == 10 && radio_info().state == RADIO_OFF);
    }
    puts("BBS Radio: all stations, decoded audio and stop passed");
    curl_global_cleanup();
  }
  SDL_CloseAudio();
  SDL_Quit();
  return 0;
}
