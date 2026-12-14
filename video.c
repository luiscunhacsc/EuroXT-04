#include "xt.h"
static const u32 palette[] = {0x000000, 0x0000aa, 0x00aa00, 0x00aaaa,
                              0xaa0000, 0xaa00aa, 0xaa5500, 0xaaaaaa,
                              0x555555, 0x5555ff, 0x55ff55, 0x55ffff,
                              0xff5555, 0xff55ff, 0xffff55, 0xffffff};
void raster(const XT *x, const u8 *font, u32 *p, int *w, int *h, int blink) {
  int mono = x->mono, mode = x->ports[mono ? 0x3b8 : 0x3d8],
      config = x->ports[0x3bf];
  if (x->firmware ? ((mode & 10) == 10 && (!mono || (config & 1)))
                  : x->graphics) {
    if (!x->firmware)
      mono = x->graphics == 2;
    int hi = mode & 16;
    *w = mono ? 720 : hi ? 640 : 320;
    *h = mono ? 348 : 200;
    u8 color = x->ports[0x3d9], bright = (color & 16) ? 8 : 0;
    u32 colors[] = {0x040d15, 0x52e6ea, 0xff65cd, 0xffffff};
    if (x->firmware) {
      colors[0] = hi ? 0 : palette[color & 15];
      colors[1] = hi ? palette[color & 15]
                     : palette[bright + ((mode & 4 || color & 32) ? 3 : 2)];
      colors[2] = palette[bright + (!(mode & 4) && color & 32 ? 5 : 4)];
      colors[3] = palette[bright + ((mode & 4 || color & 32) ? 7 : 6)];
    }
    for (int y = 0; y < *h; y++)
      for (int col = 0; col < *w; col++) {
        if (mono) {
          int a = ((mode & 128) && (config & 2) ? 0xb8000 : 0xb0000) +
                  8192 * (y % 4) + 90 * (y / 4) + col / 8;
          *p++ = x->m[a] & (128 >> (col % 8)) ? 0xffba54 : 0x160c03;
        } else {
          int a = 0xb8000 + 8192 * (y % 2) + 80 * (y / 2);
          *p++ = hi ? colors[(x->m[a + col / 8] >> (7 - col % 8)) & 1]
                    : colors[(x->m[a + col / 4] >> (6 - 2 * (col % 4))) & 3];
        }
      }
    return;
  }
  int gw = mono ? 9 : 8, gh = mono ? 14 : 8;
  int cols = !mono && x->firmware && x->m[0x44a] == 40 ? 40 : 80;
  int page = x->m[0x44e] | x->m[0x44f] << 8;
  if (!x->firmware || page > 0x3000)
    page = 0;
  int base = (mono && x->firmware ? 0xb0000 : 0xb8000) + page;
  int cur = 0x450 + 2 * (x->m[0x462] & 7);
  int pos = x->firmware ? x->m[cur] + cols * x->m[cur + 1] : x->cursor;
  *w = cols * gw;
  *h = 25 * gh;
  for (int y = 0; y < *h; y++)
    for (int col = 0; col < cols; col++) {
      int i = y / gh * cols + col, c = x->m[base + 2 * i],
          attr = x->m[base + 2 * i + 1];
      u8 row = font[(mono ? 4096 : 0) + 16 * c + y % gh];
      int cursor = blink && i == pos && y % gh == gh - 1 && !(x->m[0x461] & 32);
      u32 fg = mono ? (attr & 8   ? 0xffdc8c
                       : attr & 7 ? 0xffbc59
                                  : 0x160e06)
                    : palette[attr & 15],
          bg = mono ? 0x160e06 : palette[attr >> 4 & 7];
      if (mono && (attr & 112) == 112) {
        fg = 0x160e06;
        bg = 0xffbc59;
      }
      if (!x->firmware && !mono) {
        fg = 0xd9eaff;
        bg = 0x07121b;
      }
      if (mono && (attr & 7) == 1 && y % gh == gh - 2)
        row = 255;
      if (!blink && (attr & 128))
        row = 0;
      for (int b = 0; b < gw; b++) {
        int lit =
            b == 8 ? (c >= 192 && c <= 223 && (row & 1)) : (row & (128 >> b));
        *p++ = lit || cursor ? fg : bg;
      }
    }
}
