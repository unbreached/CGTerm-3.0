#ifndef CGTERM_SID_PLAYER_H
#define CGTERM_SID_PLAYER_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct SidPlayer SidPlayer;
SidPlayer *sid_open(const char *path);
void sid_close(SidPlayer *player);
int sid_render(SidPlayer *player, short *samples, int frames);
const char *sid_title(const SidPlayer *player);
#ifdef __cplusplus
}
#endif
#endif
