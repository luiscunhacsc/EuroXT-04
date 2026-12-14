#include "xt.h"
#include <string.h>
#define P x->ports
void power(XT *x, const u8 *rom, const u8 *disk, size_t n, u8 *hd, int mono) {
  memset(x, 0, sizeof *x);
  x->firmware = 1;
  pit_init(x);
  x->coprocessor = 1;
  x->control = 0x37f;
  x->s[CS] = 0xffff;
  x->f = 2;
  memcpy(x->m + 0xf8000, rom, 32768);
  x->mono = mono;
  x->disk = disk;
  x->bytes = n;
  x->hd = hd;
  u8 rtc[] = {0, 0x20, 0x12, 0x13, 0x12, 0x26, 1, 0x51,
              0, 2,    0,    0x12, 2,    0,    0, 1};
  if (mono)
    rtc[11] = 3;
  rtc[11] |= 0x80;
  if (hd)
    rtc[9] |= 32;
  for (int i = 8; i < 13; i++)
    rtc[13] += rtc[i];
  memcpy(x->rtc, rtc, 16);
  x->mask = 255;
  x->base = 8;
  x->dmamask = 15;
}
void scan(XT *x, u8 k) {
  if ((u8)(x->tail + 1) != x->head)
    x->keys[x->tail++] = k;
}
static int first(int n) {
  int i = 0;
  while (i < 8 && !(n & (1 << i)))
    i++;
  return i;
}
void advance(XT *x, int count) {
  if (!x->realtime) {
    x->clock_num = 4;
    x->clock_den = 1;
    x->remainder = 0;
  }
  x->sync_at = x->timed ? x->cycles : x->ticks;
  while (count-- > 0 && x->state != UNSUPPORTED) {
    if (!(++x->ticks & 15))
      pit_sync(x);
    if (!x->ready && x->head != x->tail && x->ticks % 97 == 0) {
      x->ready = 1;
      x->latch = x->keys[x->head++];
      x->pending |= 2;
    }
    if (x->trap) {
      irq(x, 1);
      x->trap = 0;
    } else if ((x->f & 512) && !x->shadow && (x->pending & ~x->mask)) {
      int line = first(x->pending & ~x->mask);
      if (line < first(x->isr)) {
        x->pending &= ~(1 << line);
        if (!x->auto_eoi)
          x->isr |= 1 << line;
        x->irq[line]++;
        irq(x, x->base + line);
      }
    }
    if (x->state == HALTED) {
      if (x->timed) {
        x->cycles += 4;
        if (x->cycles >= x->target)
          break;
      }
      continue;
    }
    if (x->s[CS] * 16 + x->ip == 0x7c00)
      x->booted = 1;
    int trap = x->f & 256;
    if (x->timed)
      timed_step(x);
    else
      step(x);
    x->trap = trap && (x->f & 256);
    if (x->timed && x->cycles >= x->target)
      break;
  }
  pit_sync(x);
}
int mount_a(XT *x, const u8 *d, size_t n) {
  if (!x->firmware || x->nc || x->nr || (!d && n) ||
      (d && n != 737280 && n != 368640))
    return 0;
  x->disk = d;
  x->bytes = n;
  x->cyl[0] = 0;
  return 1;
}
static void sense(XT *x, int a, int b) {
  if (x->ns < 16) {
    x->sense[x->ns++] = a;
    x->sense[x->ns++] = b;
  }
}
static void floppy(XT *x) {
  u8 *c = x->cmd;
  int op = c[0] & 31, unit = c[1] & 3;
  x->nc = 0;
  x->nr = 0;
  if (op == 3 || op == 19)
    return;
  if (op == 4) {
    x->result[x->nr++] = 0x60 | (x->cyl[unit] ? 0 : 16) | (c[1] & 7);
    return;
  }
  if (op == 8 && x->ns) {
    x->nr = 2;
    memcpy(x->result, x->sense, 2);
    x->ns -= 2;
    memmove(x->sense, x->sense + 2, x->ns);
    return;
  }
  if (op == 7 || op == 15) {
    x->cyl[unit] = op == 7 ? 0 : c[2];
    sense(x, 32 | (c[1] & 7), x->cyl[unit]);
  } else if (op == 6 || op == 12 || op == 10 || op == 5 || op == 9 ||
             op == 13) {
    int t = c[2], h = c[3], r = c[4], err = 0;
    if (op == 10) {
      t = x->cyl[unit];
      h = (c[1] >> 2) & 1;
      r = 1;
    } else if (op != 6 && op != 12)
      err = 2;
    else if (!x->disk || unit || c[5] != 2 || t >= 80 || h > 1 || r < 1 ||
             r > 9 || c[6] < r)
      err = 4;
    else if ((x->dmamask & 4) || (x->dmode[2] & 12) != 4)
      err = 16;
    else {
      for (;;) {
        size_t start = ((t * 2 + h) * 9 + r - 1) * 512;
        if (start + 512 > x->bytes) {
          err = 4;
          break;
        }
        x->reads++;
        x->floppy_reads++;
        for (int i = 0; i < 512; i++) {
          u32 a = ((P[129] & 15) << 16) | x->dma[4]++;
          if (a < 0xf8000)
            x->m[a] = x->disk[start + i];
          if (x->dma[5]-- == 0) {
            x->tc |= 4;
            break;
          }
        }
        if (x->dma[5] == 65535)
          break;
        if (r < c[6] && r < 9)
          r++;
        else if (!h && (c[0] & 128)) {
          h = 1;
          r = 1;
        } else
          break;
      }
    }
    u8 result[] = {unit | (h << 2) | (err ? 64 : 0), err, 0, t, h, r, 2};
    memcpy(x->result, result, 7);
    x->nr = 7;
  } else {
    x->result[x->nr++] = 128;
    return;
  }
  if (P[0x3f2] & 8)
    x->pending |= 64;
}
u8 in8(XT *x, u16 p) {
  if (x->hd && p >= 0x320 && p <= 0x323)
    return hd_read(x, p);
  if (p <= 7) {
    u8 v = x->dma[p] >> (8 * x->flip);
    x->flip ^= 1;
    return v;
  }
  switch (p) {
  case 8: {
    u8 v = x->tc;
    x->tc = 0;
    return v;
  }
  case 32:
    return x->readisr ? x->isr : x->pending;
  case 33:
    return x->mask;
  case 0x40:
  case 0x41:
  case 0x42:
    pit_sync(x);
    return pit_read(x, p - 64);
  case 0x60:
    x->ready = 0;
    return x->latch;
  case 0x62:
    pit_sync(x);
    return (P[p] & ~32) | (pit_out2(x) << 5);
  case 0x25a:
    if (!x->rs)
      return 0;
    x->rs = (x->rs + 1) % 3;
    return (x->rtc[x->ri] >> (x->rs == 2 ? 4 : 0)) & 15;
  case 0x2e0: {
    int k = x->monitor;
    x->monitor = (k + 1) % 3;
    return k == 0 ? 0 : k == 1 ? 128 : x->mono ? 0x90 : 0x87;
  }
  case 0x3ba:
  case 0x3da:
    return x->status ^= 9;
  case 0x3f4:
    return !(P[0x3f2] & 4) ? 0 : x->nr ? 0xd0 : x->nc ? 0x90 : 0x80;
  case 0x3f5:
    if (x->nr) {
      u8 v = x->result[0];
      x->nr--;
      memmove(x->result, x->result + 1, x->nr);
      return v;
    }
    return 0;
  case 0x3f7:
    return 0;
  default:
    return P[p];
  }
}
void out8(XT *x, u16 p, u8 v) {
  if (x->hd && p >= 0x320 && p <= 0x323) {
    hd_write(x, p, v);
    return;
  }
  u8 old = P[p];
  if (p >= 64 && p <= 67) {
    pit_sync(x);
    pit_write(x, p - 64, v);
    P[p] = v;
    return;
  }
  if (p == 0x61) {
    pit_sync(x);
    pit_gate(x, old, v);
    if (!(v & 64))
      x->inhibit = x->ticks;
    else if (!(old & 64) && x->ticks - x->inhibit >= 10000) {
      scan(x, 0xaa);
      x->bat++;
    }
  }
  P[p] = v;
  if (p < 8) {
    x->dma[p] = (x->dma[p] & (x->flip ? 255 : 65280)) | (v << (8 * x->flip));
    x->flip ^= 1;
    return;
  }
  switch (p) {
  case 10:
    if (v & 4)
      x->dmamask |= 1 << (v & 3);
    else
      x->dmamask &= ~(1 << (v & 3));
    break;
  case 11:
    x->dmode[v & 3] = v;
    break;
  case 12:
    x->flip = 0;
    break;
  case 13:
    x->flip = x->tc = 0;
    x->dmamask = 15;
    break;
  case 14:
    x->dmamask = 0;
    break;
  case 15:
    x->dmamask = v & 15;
    break;
  case 32:
    if (v & 16) {
      x->init = 2;
      x->icw = v;
      x->isr = x->mask = x->pending = 0;
    } else if (v & 8) {
      if (v & 2)
        x->readisr = v & 1;
    } else if (v & 32)
      x->isr &= ~(1 << (v & 64 ? v & 7 : first(x->isr)));
    break;
  case 33:
    if (x->init == 2) {
      x->base = v & 248;
      x->init = x->icw & 2 ? (x->icw & 1 ? 4 : 0) : 3;
    } else if (x->init == 3)
      x->init = x->icw & 1 ? 4 : 0;
    else if (x->init == 4) {
      x->auto_eoi = v & 2;
      x->init = 0;
    } else
      x->mask = v;
    break;
  case 0x252:
    if (v & 128)
      x->monitor = 0;
    break;
  case 0x25a:
    if (!x->rs)
      x->ri = v & 15;
    else if (x->rs == 1)
      x->rh = v << 4;
    else
      x->rtc[x->ri] = x->rh | (v & 15);
    x->rs = (x->rs + 1) % 3;
    break;
  case 0x3b8:
    if (!x->firmware || x->mono)
      x->graphics = v & 2;
    break;
  case 0x3f2:
    if (!(v & 4))
      x->ns = x->nc = x->nr = 0;
    else if (!(old & 4)) {
      x->ns = 0;
      for (int i = 0; i < 4; i++)
        sense(x, 192 + i, x->cyl[i]);
      if (v & 8)
        x->pending |= 64;
    }
    break;
  case 0x3f5:
    if (P[0x3f2] & 4) {
      static const u8 size[32] = {
          [3] = 3,  [4] = 2,  [5] = 9,  [6] = 9,  [7] = 2,  [8] = 1,  [9] = 9,
          [10] = 2, [12] = 9, [13] = 6, [15] = 3, [16] = 1, [17] = 9, [19] = 4};
      x->cmd[x->nc++] = v;
      if (x->nc >= size[x->cmd[0] & 31])
        floppy(x);
    }
    break;
  }
  if (x->hd && p <= 15)
    hd_tick(x);
}
