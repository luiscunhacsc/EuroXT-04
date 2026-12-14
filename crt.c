#include "xt.h"
// 2x horizontal resolution. Split each source line into a bright and dark
// band. The curved coordinates keep the full raster within the glass.
static u32 scale(u32 c, unsigned level) {
  return ((((c & 0xff00ff) * level) >> 8) & 0xff00ff) |
         ((((c & 0xff00) * level) >> 8) & 0xff00);
}
void tube(const u32 *src, int w, int h, u32 *dest, int lines) {
  int W = 2 * w, H = 2 * h;
  for (int y = 0; y < H; y++) {
    float v = (y + .5f - h) / h;
    float bend = .015f * v * v;
    for (int i = 0; i < W; i++) {
      float u = (i + .5f - w) / w;
      int col = (int)(i + .5f + u * bend * w);
      int row = (int)(y + .5f + v * .015f * u * u * h);
      if ((unsigned)col >= (unsigned)W || (unsigned)row >= (unsigned)H) {
        *dest++ = 0x070806;
        continue;
      }
      int k = (row / 2) * w + col / 2;
      u32 c = src[k], other = c;
      if ((col & 1) && col + 1 < W)
        other = src[k + 1];
      else if (!(col & 1) && col)
        other = src[k - 1];
      unsigned intensity = (lines && (row & 1)) ? 188 : 256;
      *dest++ = scale(c, intensity * 7 / 8) + scale(other, intensity / 8);
    }
  }
}
