/* Included by gfx.c alongside its screen planes. Build a native raster first,
 * then fit it to the existing viewport with nearest-neighbor sampling. The optional CRT pass only sees
 * terminal pixels. */
static SDL_Surface *strikes, *output;
static Uint32 raster[400][720];

static Uint32 rgb(SDL_Color c) { return ((Uint32)c.r << 16) | ((Uint32)c.g << 8) | c.b; }

static Uint32 phosphor(Uint32 c, Uint32 l, Uint32 r) {
  Uint32 value = 0;
  for (int shift = 0; shift <= 16; shift += 8) {
    unsigned lum = ((c >> shift) & 255) + (((l >> shift) & 255) + ((r >> shift) & 255)) / 9;
    value |= (lum > 255 ? 255 : lum) << shift;
  }
  return value;
}

static int load_strikes(void) {
  if (strikes) return 1;
  char path[1024];
  path_build_asset(path, sizeof path, "fonts/boards.bmp");
  strikes = SDL_LoadBMP(path);
  if (!strikes) return 0;
  if (strikes->w != 9 * 256 || strikes->h != 16 * 16 || strikes->format->BytesPerPixel != 1) {
    SDL_FreeSurface(strikes);
    strikes = NULL;
    return 0;
  }
  return 1;
}

static void platform_colors(int mode, Uint32 colors[16]) {
  for (int i = 0; i < 16; ++i)
    colors[i] = rgb(font == 2 ? vga_palette[i] : palette[i]);
  if (mode == ATARI_800) {
    for (int i = 1; i < 16; i++)
      colors[i] = 0x9ac1ff;
    colors[0] = 0x103686;
  } else if (profiles[mode].platform == PLATFORM_AMIGA) {
    /* Workbench blue, orange and grey with the ANSI foreground order. */
    colors[6] = 0x0055aa;
    colors[9] = 0xff8800;
    colors[15] = 0xaaaaaa;
    colors[14] = 0x55aaff;
    colors[3] = 0x00aaaa;
    colors[7] = 0xffff55;
  } else if (profiles[mode].platform == PLATFORM_ATARI) {
    for (int i = 0; i < 16; ++i) {
      unsigned value = 0;
      for (int shift = 0; shift <= 16; shift += 8)
        value |= ((((colors[i] >> shift) & 255) * 7 + 127) / 255 * 255 / 7) << shift;
      colors[i] = value;
    }
  }
}

static int monitor_frame(int top) {
  int mode = font == 2 ? (profile_ansi(cfg_display) ? cfg_display : DOS_ANSI)
             : cfg_display == C64_PRO && !cfg_charset ? C64_PRO
                                                      : C64_ROM;
  int rows = font == 2 ? cfg_rows : 25;
  const DisplayProfile *profile = &profiles[mode];
  int cw = profile->width, ch = profile->height;
  int width = cw * cfg_columns, height = ch * rows;
  if (width > 720 || height > 400) return 0;
  if (mode != C64_ROM && !load_strikes()) return 0;
  if (output && (output->w != gfx_width || output->h != gfx_height)) {
    SDL_FreeSurface(output);
    output = NULL;
  }
  if (!output)
    output = SDL_CreateRGBSurface(SDL_SWSURFACE, gfx_width, gfx_height, 32, 0xff0000, 0xff00, 0xff, 0);
  if (!output) return 0;
  Uint32 colors[16];
  platform_colors(mode, colors);
  int slot = mode == C64_PRO && !font ? PROFILE_COUNT : mode;
  for (int y = 0; y < rows; y++) {
    const Uint8 *text = view_line(y, gfx_0400), *ink = view_line(y, gfx_d800),
                *bg = view_line(y, gfx_bg);
    for (int x = 0; x < cfg_columns; x++) {
      int c = text[x];
      Uint32 paper = colors[(font == 2 ? bg[x] : bgcolor) & 15], pen = colors[ink[x] & 15];
      int cursor = font == 2 && ansi_cursor_on && gfx_offset == gfx_maxoffset && x == gfx_cursx &&
                   y == gfx_cursy;
      for (int j = 0; j < ch; j++) {
        const Uint8 *bits = mode == C64_ROM
                                ? (Uint8 *)rawfont[font]->pixels +
                                      ((c / 32) * 8 + j) * rawfont[font]->pitch + (c % 32) * 8
                                : (Uint8 *)strikes->pixels + (16 * slot + j) * strikes->pitch + 9 * c;
        for (int i = 0; i < cw; i++)
          raster[y * ch + j][x * cw + i] = ((bits[i] != 0) ^ cursor) ? pen : paper;
      }
    }
  }
  /* Integer zoom ratios replicate each pixel exactly. Other sizes use
   * nearest samples so switching profiles never changes window geometry. */
  int xmap[8 * GFX_WIDTH];
  if (gfx_width > (int)(sizeof xmap / sizeof *xmap)) return 0;
  for (int x = 0; x < gfx_width; ++x)
    xmap[x] = ((2 * x + 1) * width) / (2 * gfx_width);
  int previous = -1;
  for (int y = 0; y < gfx_height; y++) {
    Uint32 *out = (Uint32 *)((Uint8 *)output->pixels + y * output->pitch);
    int line = ((2 * y + 1) * height) / (2 * gfx_height);
    if (!cfg_crt && line == previous) {
      memcpy(out, (Uint8 *)out - output->pitch, gfx_width * sizeof *out);
      continue;
    }
    previous = line;
    double v = (2. * y + 1) / gfx_height - 1.;
    for (int x = 0; x < gfx_width; x++) {
      int u = xmap[x], w = line;
      if (cfg_crt & CRT_CURVE) {
        double h = (2. * x + 1) / gfx_width - 1.;
        double fx = .5 * (1. + h * (1. + .035 * v * v)), fy = .5 * (1. + v * (1. + .035 * h * h));
        if (fx < 0 || fx >= 1 || fy < 0 || fy >= 1) {
          out[x] = 0;
          continue;
        }
        u = (int)(fx * width);
        w = (int)(fy * height);
      }
      Uint32 color = raster[w][u];
      if (cfg_crt & CRT_GLOW)
        color = phosphor(color, raster[w][u ? u - 1 : u], raster[w][u + 1 < width ? u + 1 : u]);
      if ((cfg_crt & CRT_SCANLINES) && (y & 1)) color -= ((color >> 2) & 0x3f3f3f);
      out[x] = color;
    }
  }
  SDL_Rect dst = {0, top, gfx_width, gfx_height};
  SDL_BlitSurface(output, NULL, gfx_screen, &dst);
  if (menu_visible && menu_composite) {
    SDL_Rect menu = {gfx_menu_xpos, top + gfx_menu_ypos, gfx_menu_width, gfx_menu_height};
    SDL_BlitSurface(menu_composite, NULL, gfx_screen, &menu);
  }
  return 1;
}
