#ifndef CGTERM_PROFILES_H
#define CGTERM_PROFILES_H

/* 0 and 1 retain the original bookmark meanings. Never serialize an index. */
enum BoardProfile {
  C64_ROM,
  DOS_ANSI,
  C64_PRO,
  AMIGA_PLUS,
  AMIGA_SCENE,
  AMIGA_TOPAZ,
  AMIGA_MICRO,
  AMIGA_SOUL,
  ATARI_ST,
  ATARI_ST8,
  ATARI_800,
  DOS_CLASSIC,
  DOS_HIGH,
  DOS_EGA,
  DOS_CGA,
  PROFILE_COUNT
};
enum Platform { PLATFORM_C64, PLATFORM_AMIGA, PLATFORM_ATARI, PLATFORM_PC };
typedef struct {
  const char *token, *name, *face;
  int platform, columns, rows, width, height;
} DisplayProfile;
extern const DisplayProfile profiles[PROFILE_COUNT];
static inline int platform_default(int platform) {
  static const int defaults[] = {C64_PRO, AMIGA_PLUS, ATARI_ST, DOS_ANSI};
  return defaults[platform];
}
extern const char *const platform_names[4];
extern int cfg_display, cfg_crt;
enum { CRT_SCANLINES = 1, CRT_GLOW = 2, CRT_CURVE = 4 };
static inline int profile_ansi(int p) { return p != C64_ROM && p != C64_PRO; }
static inline const char *profile_encoding(int p) {
  if (p == ATARI_800) return "ATASCII";
  if (!profile_ansi(p)) return "PETSCII";
  return p == ATARI_ST || p == ATARI_ST8      ? "Atari ST"
         : p >= AMIGA_PLUS && p <= AMIGA_SOUL ? "Amiga ASCII"
                                              : "ANSI";
}
#endif
