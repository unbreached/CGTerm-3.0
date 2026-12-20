#import <Cocoa/Cocoa.h>
#import <ImageIO/ImageIO.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "thumbnail.h"

/* Identify Signal's horizontal toolbar rule and the panel below it. A Mac
 * window capture can include the title bar and unequal margins on each side.
 * Do not assume a particular title bar height or display scale. */
static int similar(const Uint8 *p, int r, int g, int b) {
  return abs(p[0] - r) <= 5 && abs(p[1] - g) <= 5 && abs(p[2] - b) <= 5;
}

static int frame(Thumbnail *out, Uint8 *pixels, int width, int height) {
  int z = width / THUMB_W;
  if (!z || z > 8 || width - THUMB_W * z > 200 || height < THUMB_H * z) return 0;
  for (int y = THUMB_H * z; y + 3 * z < height; y++) {
    Uint8 *line = pixels + y * width * 4;
    int x = 0;
    while (x <= width - THUMB_W * z && !similar(line + 4 * x, 49, 53, 67))
      x++;
    if (x > width - THUMB_W * z) continue;
    int n = 0;
    for (int i = 0; i < THUMB_W; i++) {
      Uint8 *p = line + 4 * (x + i * z);
      if (similar(p, 49, 53, 67) && similar(p + 4 * width * z, 27, 30, 43)) n++;
    }
    if (n < THUMB_W - 4) continue;
    SDL_Surface *s = SDL_CreateRGBSurfaceFrom(pixels + 4 * ((y - THUMB_H * z) * width + x), THUMB_W * z,
                                              THUMB_H * z, 32, width * 4, 0xff, 0xff00, 0xff0000, 0);
    if (!s) return 0;
    int ok = thumbnail_capture(out, s);
    SDL_FreeSurface(s);
    return ok;
  }
  return 0;
}

int thumbnail_import(Thumbnail *out, const char *path) {
  @autoreleasepool {
    if (!out || !path) return 0;
    NSString *name = [NSString stringWithUTF8String:path];
    if (!name) return 0;
    NSURL *url = [NSURL fileURLWithPath:name];
    CGImageSourceRef src = CGImageSourceCreateWithURL((__bridge CFURLRef)url, NULL);
    if (!src) return 0;
    NSDictionary *meta = CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(src, 0, NULL));
    NSInteger width = [meta[(__bridge NSString *)kCGImagePropertyPixelWidth] integerValue];
    NSInteger height = [meta[(__bridge NSString *)kCGImagePropertyPixelHeight] integerValue];
    CGImageRef image = NULL;
    if (width > 0 && height > 0 && width <= 8192 && height <= 8192 && width * height <= 16777216)
      image = CGImageSourceCreateImageAtIndex(src, 0, NULL);
    CFRelease(src);
    if (!image) return 0;
    CGColorSpaceRef rgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGBitmapInfo alpha = (CGBitmapInfo)kCGImageAlphaPremultipliedLast;
    CGContextRef ctx = CGBitmapContextCreate(NULL, width, height, 8, 4 * width, rgb, alpha);
    int ok = 0;
    if (ctx) {
      CGContextDrawImage(ctx, CGRectMake(0, 0, width, height), image);
      ok = frame(out, CGBitmapContextGetData(ctx), (int)width, (int)height);
      CGContextRelease(ctx);
    }
    if (!ok) {
      /* Plain screenshots and custom logos fit without clipping. */
      double scale = MIN((double)THUMB_W / width, (double)THUMB_H / height);
      ctx = CGBitmapContextCreate(NULL, THUMB_W, THUMB_H, 8, THUMB_W * 4, rgb, alpha);
      if (ctx) {
        CGContextSetRGBFillColor(ctx, 0, 0, 0, 1);
        CGContextFillRect(ctx, CGRectMake(0, 0, THUMB_W, THUMB_H));
        CGContextDrawImage(ctx,
                           CGRectMake((THUMB_W - width * scale) / 2, (THUMB_H - height * scale) / 2,
                                      width * scale, height * scale),
                           image);
        const Uint8 *data = CGBitmapContextGetData(ctx);
        for (int y = 0; y < THUMB_H; y++)
          for (int x = 0; x < THUMB_W; x++)
            memcpy(out->rgb[y][x], data + 4 * (y * THUMB_W + x), 3);
        CGContextRelease(ctx);
        ok = 1;
      }
    }
    CGColorSpaceRelease(rgb);
    CGImageRelease(image);
    return ok;
  }
}

int thumbnail_choose(Thumbnail *out) {
  @autoreleasepool {
    NSOpenPanel *panel = [NSOpenPanel openPanel];
    panel.allowedContentTypes = @[ UTTypePNG, UTTypeJPEG, UTTypeBMP ];
    panel.allowsMultipleSelection = NO;
    panel.canChooseDirectories = NO;
    if (panel.runModal != NSModalResponseOK) return 0;
    return thumbnail_import(out, panel.URL.fileSystemRepresentation) ? 1 : -1;
  }
}
