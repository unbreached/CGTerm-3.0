// Optional libsidplayfp 3.x bridge. Load one file from memory, never companion
// files or system ROMs. The SDL thread only consumes preallocated buffers.
#include "sid_player.h"
#include <sidplayfp/sidplayfp.h>
#include <sidplayfp/SidConfig.h>
#include <sidplayfp/SidTune.h>
#include <sidplayfp/SidTuneInfo.h>
#include <sidplayfp/builders/sidlite.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

struct SidPlayer {
  SIDLiteBuilder builder{"Signal"};
  SidTune tune;
  sidplayfp engine;
  short block[1024];
  int offset = 0, count = 0;
  char description[128] = {};

  SidPlayer(const unsigned char *data, unsigned length) : tune(data, length) {}
  bool prepare() {
    if (!tune.getStatus() || !tune.selectSong(0)) return false;
    SidConfig config = engine.config();
    config.frequency = 22050;
    config.sidEmulation = &builder;
    if (!engine.config(config) || !engine.load(&tune)) return false;
    engine.initMixer(false);
    const SidTuneInfo *info = tune.getInfo();
    if (info && info->numberOfInfoStrings() >= 2) {
      std::snprintf(description, sizeof description, "%.40s  /  %.40s", info->infoString(0),
                    info->infoString(1));
      for (char *p = description; *p; ++p)
        if ((unsigned char)*p < 32 || (unsigned char)*p > 126) *p = ' ';
    }
    return refill();
  }

  bool refill() {
    // At 22050 Hz ten thousand PAL or NTSC cycles yield about 220 samples.
    int n = engine.play(10000);
    if (n <= 0 || n > 1024) return false;
    offset = 0;
    count = engine.mix(block, n);
    return count == n;
  }
};

SidPlayer *sid_open(const char *path) {
  try {
    std::unique_ptr<FILE, decltype(&fclose)> file(fopen(path, "rb"), fclose);
    if (!file) return nullptr;
    std::vector<unsigned char> data(65536 + 0x7c + 3);
    size_t n = fread(data.data(), 1, data.size(), file.get());
    if (ferror(file.get()) || n < 118 || n == data.size() ||
        (memcmp(data.data(), "PSID", 4) && memcmp(data.data(), "RSID", 4)))
      return nullptr;
    std::unique_ptr<SidPlayer> player(new SidPlayer(data.data(), (unsigned)n));
    return player->prepare() ? player.release() : nullptr;
  } catch (...) {
    return nullptr;
  }
}

void sid_close(SidPlayer *player) { delete player; }
const char *sid_title(const SidPlayer *player) { return player ? player->description : ""; }

int sid_render(SidPlayer *p, short *samples, int frames) {
  try {
    int pos = 0;
    while (pos < frames) {
      if (p->offset >= p->count && !p->refill()) return 0;
      int n = std::min(frames - pos, p->count - p->offset);
      std::copy_n(p->block + p->offset, n, samples + pos);
      pos += n;
      p->offset += n;
    }
    return 1;
  } catch (...) {
    return 0;
  }
}
