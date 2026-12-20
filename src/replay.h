#ifndef SIGNAL_REPLAY_H
#define SIGNAL_REPLAY_H
#include "thumbnail.h"
void replay_start(Uint32 now);
void replay_stop(Uint32 now);
void replay_clear(void);
int replay_active(void);
Uint32 replay_length(void);
void replay_record(const Thumbnail *frame, Uint32 now);
void replay_sample(Uint32 now);
const Thumbnail *replay_frame(Uint32 elapsed);
#endif
