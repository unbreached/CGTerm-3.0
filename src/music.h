void music_preload_mikmod(void);
int music_init(void);
int music_init_terminal(int volume);
int music_play_local(const char *filename);
int music_play(const char *filename);
void music_stop(void);
void music_set_volume(int vol);  /* 0-128 */
int music_is_playing(void);
void music_shutdown(void);
int music_load_sfx(const char *filename);
int music_load_sfx_raw(void *buf, unsigned int len);
void music_free_sfx(int id);
void music_play_sfx(int id);
int music_sfx_playing(void);
int music_native_sid(void);
int music_play_sid(const char *filename);
const char *music_sid_title(void);
void music_pause_local(int paused);
