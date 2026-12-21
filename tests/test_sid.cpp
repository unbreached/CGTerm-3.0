#include "../src/sid_player.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <algorithm>
int main(int argc, char **argv) {
  assert(argc == 2);
  // One original synthesizer note. Init sets volume, ADSR, frequency and
  // gates a sawtooth, then the play routine just returns.
  const unsigned char code[] = {0xa9, 15,   0x8d, 0x18, 0xd4, 0xa9, 0xf0, 0x8d, 6,    0xd4, 0xa9,
                                30,   0x8d, 1,    0xd4, 0xa9, 0x21, 0x8d, 4,    0xd4, 0x60};
  unsigned char header[124] = {'P', 'S',  'I', 'D',  0,  2, 0, 124, 0x10,
                               0,   0x10, 0,   0x10, 20, 0, 1, 0,   1};
  memcpy(header + 22, "Test tone", 9);
  memcpy(header + 54, "CGTerm", 6);
  FILE *f = fopen(argv[1], "wb");
  assert(f && fwrite(header, 1, sizeof header, f) == sizeof header);
  assert(!fclose(f) && !sid_open(argv[1]));
  f = fopen(argv[1], "ab");
  assert(f && fwrite(code, 1, sizeof code, f) == sizeof code && !fclose(f));
  SidPlayer *p = sid_open(argv[1]);
  assert(p && strstr(sid_title(p), "Test tone") && strstr(sid_title(p), "CGTerm"));
  short pcm[22050];
  for (int i = 0; i < 30; ++i) assert(sid_render(p, pcm + 735 * i, 735));
  auto range = std::minmax_element(pcm, pcm + 22050);
  printf("SID: %s, 22050 mono samples, range %d to %d\n", sid_title(p), *range.first,
         *range.second);
  assert(*range.second - *range.first > 500);
  sid_close(p);
}
