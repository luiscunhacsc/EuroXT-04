#include "xt.h"
#include <string.h>
enum {
  CF = 1,
  PF = 4,
  AF = 16,
  ZF = 64,
  SF = 128,
  IFL = 512,
  DF = 1024,
  OF = 2048
};
#define R x->r
#define F x->f
#define M(a) x->m[(a) & 0xfffff]
static u32 lin(u16 seg, u16 off) { return ((seg << 4) + off) & 0xfffff; }
static u16 readm(XT *x, u32 a, int w) {
  if (x->timed)
    x->bus += 1 + w;
  return M(a) | (w ? M(a + 1) << 8 : 0);
}
static void writem(XT *x, u32 a, int w, u16 v) {
  if (x->timed)
    x->bus += 1 + w;
  if (!x->firmware || (a & 0xfffff) < 0xf8000)
    M(a) = v;
  if (w && (!x->firmware || ((a + 1) & 0xfffff) < 0xf8000))
    M(a + 1) = v >> 8;
}
static u16 get(XT *x, int i, int w) {
  return w ? R[i] : (R[i & 3] >> (i & 4 ? 8 : 0)) & 255;
}
static void set(XT *x, int i, int w, u16 v) {
  if (w)
    R[i] = v;
  else {
    int n = i & 4 ? 8 : 0;
    R[i & 3] = (R[i & 3] & ~(255 << n)) | ((v & 255) << n);
  }
}
static u8 fetch(XT *x) {
  if (x->timed)
    return queued(x);
  return M(lin(x->s[CS], x->ip++));
}
static u16 imm(XT *x, int w) {
  u16 n = fetch(x);
  if (w)
    n |= fetch(x) << 8;
  return n;
}
static void push(XT *x, u16 v) {
  R[SP] -= 2;
  writem(x, lin(x->s[SS], R[SP]), 1, v);
}
static u16 pop(XT *x) {
  u16 v = readm(x, lin(x->s[SS], R[SP]), 1);
  R[SP] += 2;
  return v;
}
static u16 offset(XT *x, int b, int *seg) {
  int i = b & 7, m = b >> 6;
  if (!m && i == 6)
    return imm(x, 1);
  if (i == 2 || i == 3 || i == 6)
    *seg = SS;
  u16 v[] = {R[BX] + R[SI], R[BX] + R[DI], R[BP] + R[SI], R[BP] + R[DI],
             R[SI],         R[DI],         R[BP],         R[BX]};
  return v[i] + (m == 1 ? (int8_t)fetch(x) : m == 2 ? imm(x, 1) : 0);
}
static u16 alu(XT *x, int g, int w, u16 a, u16 b) {
  unsigned mask = w ? 65535 : 255, sign = (mask + 1) / 2, c = F & CF, t;
  a &= mask;
  b &= mask;
  F &= ~(CF | PF | AF | ZF | SF | OF);
  if (g == 1 || g == 4 || g == 6)
    t = g == 1 ? a | b : g == 4 ? a & b : a ^ b;
  else {
    int sub = g == 3 || g == 5 || g == 7;
    unsigned k = b + ((g == 2 || g == 3) ? c : 0);
    t = sub ? a - k : a + k;
    if (t > mask)
      F |= CF;
    if ((a ^ b ^ t) & 16)
      F |= AF;
    if (((sub ? (a ^ b) : ~(a ^ b)) & (a ^ t) & sign))
      F |= OF;
  }
  t &= mask;
  if (!t)
    F |= ZF;
  if (t & sign)
    F |= SF;
  unsigned p = (t ^ (t >> 4)) & 15;
  if ((0x9669 >> p) & 1)
    F |= PF;
  return t;
}
static int cond(XT *x, int i) {
  int s = !!(F & SF) != !!(F & OF);
  int v[] = {F & OF, F & CF, F & ZF, F & (CF | ZF),
             F & SF, F & PF, s,      s || (F & ZF)};
  return (!!v[i >> 1]) ^ (i & 1);
}
static void clear(XT *x) {
  x->cursor = 0;
  for (int i = 0; i < 2000; i++)
    writem(x, 0xb8000 + i * 2, 1, 0x0720);
}
static void put(XT *x, u8 c) {
  if (c == 13)
    x->cursor -= x->cursor % 80;
  else if (c == 10)
    x->cursor += 80;
  else if (c == 8) {
    if (x->cursor)
      x->cursor--;
  } else
    writem(x, 0xb8000 + 2 * x->cursor++, 1, 0x0700 + c);
  if (x->cursor >= 2000) {
    memmove(x->m + 0xb8000, x->m + 0xb80a0, 3840);
    x->cursor -= 80;
    for (int i = 1920; i < 2000; i++)
      writem(x, 0xb8000 + i * 2, 1, 0x720);
  }
}
static int service(XT *x, u8 n) {
  int h = R[AX] >> 8;
  if (n == 0x10 && R[AX] == 4) {
    x->graphics = 1;
    return 1;
  }
  if (n == 0x10 && h == 0 && (u8)R[AX] == 3) {
    clear(x);
    return 1;
  }
  if (n == 0x10 && h == 14) {
    put(x, R[AX]);
    return 1;
  }
  if (n == 0x12) {
    R[AX] = 640;
    return 1;
  }
  if (n == 0x16 && !h) {
    x->state = KEY;
    return 1;
  }
  if (n == 0x13 && h == 2) {
    int heads = x->drive ? 4 : 2, spt = x->drive ? 17 : 9;
    int cyl = (R[CX] >> 8) | ((R[CX] & 192) << 2), head = R[DX] >> 8,
        sec = R[CX] & 63;
    size_t pos = ((cyl * heads + head) * spt + sec - 1) * 512;
    int len = (u8)R[AX] * 512;
    if ((u8)R[DX] != x->drive || !len || head >= heads || !sec || sec > spt ||
        pos + len > x->bytes || R[BX] + len > 65536) {
      F |= CF;
      R[AX] = 0x400;
      return 1;
    }
    for (int j = 0; j < len; j++)
      M(lin(x->s[ES], R[BX]) + j) = x->disk[pos + j];
    F &= ~CF;
    R[AX] &= 255;
    return 1;
  }
  return 0;
}
void boot(XT *x, const u8 *d, size_t bytes, int hd, int mono) {
  memset(x, 0, sizeof *x);
  x->disk = d;
  x->bytes = bytes;
  x->mono = mono;
  R[DX] = x->drive = hd ? 128 : 0;
  x->ip = 0x7c00;
  F = 2;
  clear(x);
  if (bytes < 512 || d[510] != 85 || d[511] != 170) {
    x->state = UNSUPPORTED;
    return;
  }
  x->m[0x449] = mono ? 7 : 3;
  memcpy(x->m + 0x7c00, d, 512);
}
void key(XT *x, u16 k) {
  if (x->state == KEY) {
    R[AX] = k;
    x->state = RUN;
  }
}

void irq(XT *x, u8 n) {
  x->qlen = x->phase4 = 0;
  push(x, F | 0xf002);
  push(x, x->s[CS]);
  push(x, x->ip);
  F &= ~0x300;
  x->ip = readm(x, 4 * n, 1);
  x->s[CS] = readm(x, 4 * n + 2, 1);
  x->state = RUN;
}
static u16 shift(XT *x, int r, int w, u16 l, int count) {
  int sign = w ? 32768 : 128, mask = 2 * sign - 1;
  if (!count)
    return l;
  int old = l;
  unsigned c = F & 1;
  while (count--) {
    unsigned low = l & 1, high = !!(l & sign);
    if (r == 0 || r == 2 || r == 4 || r == 6) {
      l = ((l << 1) | (r == 0 ? high : r == 2 ? c : 0)) & mask;
      c = high;
    } else {
      l = (l >> 1) | ((r == 1 ? low : r == 3 ? c : r == 7 ? high : 0) * sign);
      c = low;
    }
  }
  if (r >= 4)
    alu(x, 4, w, l, l);
  F = (F & ~(CF | OF)) | c;
  if ((r == 1 || r == 3) ? ((l ^ (l << 1)) & sign) : ((l ^ old) & sign))
    F |= OF;
  return l;
}
void step(XT *x) {
  x->shadow = 0;

  if (x->state != RUN)
    return;
  x->start = x->ip;
  x->steps++;
  int o, rep = 0, over = -1;
  for (int j = 0;; j++) {
    if (j >= 15)
      goto bad;
    o = x->opcode = fetch(x);
    if (o == 0xf0)
      continue;
    if (o == 0xf3 || o == 0xf2)
      rep = o;
    else if ((o & 0xe7) == 0x26)
      over = (o >> 3) & 3;
    else
      break;
  }
  int w = o & 1, i = o & 7, g = o >> 3 & 7, seg = DS;
  u16 v, d;
  if (o < 0x20 && i >= 6) {
    int sr = o >> 3;
    if (i == 6)
      push(x, x->s[sr]);
    else {
      x->s[sr] = pop(x);
      if (sr == SS)
        x->shadow = 1;
    }
    return;
  }
  if (o >= 0x91 && o <= 0x97) {
    v = R[i];
    R[i] = R[AX];
    R[AX] = v;
    return;
  }
  if ((o >= 0xe4 && o <= 0xe7) || (o >= 0xec && o <= 0xef)) {
    u16 p = o & 8 ? R[DX] : fetch(x);
    if (o & 2) {
      out8(x, p, R[AX]);
      if (w)
        out8(x, p + 1, R[AX] >> 8);
    } else {
      v = in8(x, p);
      if (w)
        v |= in8(x, p + 1) << 8;
      set(x, 0, w, v);
    }
    return;
  }
  if (o >= 0xb0 && o < 0xc0) {
    w = o >= 0xb8;
    set(x, i, w, imm(x, w));
    return;
  }
  if (o >= 0x40 && o < 0x50) {
    int c = F & 1;
    R[i] = alu(x, o & 8 ? 5 : 0, 1, R[i], 1);
    F = (F & ~1) | c;
    return;
  }
  if (o >= 0x50 && o < 0x58) {
    push(x, R[i] - (i == SP ? 2 : 0));
    return;
  }
  if (o >= 0x58 && o < 0x60) {
    R[i] = pop(x);
    return;
  }
  if (o >= 0x70 && o < 0x80) {
    d = (int8_t)fetch(x);
    if (cond(x, o & 15))
      x->ip += d;
    return;
  }
  if (o < 0x40 && (i == 4 || i == 5)) {
    v = alu(x, g, w, get(x, 0, w), imm(x, w));
    if (g != 7)
      set(x, 0, w, v);
    return;
  }
  if ((o < 0x40 && i < 4) || (o >= 0x80 && o <= 0x8f) || (o & 0xfe) == 0xf6 ||
      o >= 0xfe || (o & 0xfc) == 0xd0 || o == 0xc4 || o == 0xc5 || o == 0xc6 ||
      o == 0xc7 || (o >= 0xd8 && o <= 0xdf)) {
    int b = x->modrm = fetch(x), r = b >> 3 & 7, k = b & 7, reg = b >= 192;
    u16 off = reg ? 0 : offset(x, b, &seg);
    u32 a = lin(x->s[over < 0 ? seg : over], off);
    if (o >= 0xd8 && o <= 0xdf) {
      if (x->firmware && !x->coprocessor)
        return;
      x->fpsteps++;
      if (!esc87(x, o, b, a))
        goto bad;
      return;
    }
    if (o == 0x8c || o == 0x8e || o == 0xc4)
      w = 1;
    u16 l = reg ? get(x, k, w) : readm(x, a, w), h = get(x, r, w);
    if (o == 0x8d) {
      if (reg)
        goto bad;
      R[r] = off;
      return;
    }
    if (o == 0x8e) {
      if (r > 3 || r == CS)
        goto bad;
      x->s[r] = l;
      if (r == SS)
        x->shadow = 1;
      return;
    }

    if (o == 0xc4 || o == 0xc5) {
      if (reg)
        goto bad;
      R[r] = l;
      x->s[o == 0xc4 ? ES : DS] = readm(x, a + 2, 1);
      return;
    }
    if (o == 0x8f) {
      if (r)
        goto bad;
      v = pop(x);
    } else if (o >= 0xfe) {
      if (r < 2) {
        int c = F & 1;
        v = alu(x, r ? 5 : 0, w, l, 1);
        F = (F & ~1) | c;
      } else if (!w || r == 7)
        goto bad;
      else if (r == 6) {
        push(x, l - (reg && k == SP ? 2 : 0));
        return;
      } else {
        u16 cs = x->s[CS];
        if (r & 1) {
          if (reg)
            goto bad;
          cs = readm(x, a + 2, 1);
          if (r == 3)
            push(x, x->s[CS]);
        }
        if (r <= 3)
          push(x, x->ip);
        x->ip = l;
        x->s[CS] = cs;
        return;
      }
    } else if ((o & 0xfc) == 0xd0) {
      v = shift(x, r, w, l, o & 2 ? (u8)R[CX] : 1);
    } else if (o == 0x8c) {
      if (r > 3)
        goto bad;
      v = x->s[r];
    } else if ((o & 0xfe) == 0xf6) {
      if (r < 2) {
        alu(x, 4, w, l, imm(x, w));
        return;
      }
      if (r == 2)
        v = ~l;
      else if (r == 3)
        v = alu(x, 5, w, 0, l);
      else {
        int64_t operand = (r & 1) ? (w ? (int16_t)l : (int8_t)l) : l;
        int64_t acc = get(x, 0, w);
        if (r < 6) {
          if (r & 1)
            acc = w ? (int16_t)acc : (int8_t)acc;
          int64_t product = acc * operand;
          R[AX] = product;
          if (w)
            R[DX] = (uint32_t)product >> 16;
          int overflow =
              (r & 1) ? product != (w ? (int16_t)product : (int8_t)product)
                      : product > (w ? 65535 : 255);
          F = (F & ~(CF | OF)) | (overflow ? CF | OF : 0);
          return;
        }
        int64_t n = w ? ((u32)R[DX] << 16) | R[AX] : R[AX];
        if (r & 1)
          n = w ? (int32_t)n : (int16_t)n;
        int64_t q = operand ? n / operand : 0;
        if (!operand || q < ((r & 1) ? (w ? -32768 : -128) : 0) ||
            q > ((r & 1) ? (w ? 32767 : 127) : (w ? 65535 : 255))) {
          irq(x, 0);
          return;
        }
        set(x, 0, w, q);
        set(x, w ? DX : 4, w, n % operand);
        return;
      }
    } else if (o == 0xc6 || o == 0xc7) {
      if (r)
        goto bad;
      v = imm(x, w);
    } else if (o == 0x84 || o == 0x85) {
      alu(x, 4, w, l, h);
      return;
    } else if (o == 0x86 || o == 0x87) {
      set(x, r, w, l);
      v = h;
    } else if (o == 0x88 || o == 0x89)
      v = h;
    else if (o == 0x8a || o == 0x8b) {
      set(x, r, w, l);
      return;
    } else if (o >= 0x80) {
      v = alu(x, r, w, l, o == 0x83 ? (u16)(int8_t)fetch(x) : imm(x, w));
      if (r == 7)
        return;
    } else if (o & 2) {
      v = alu(x, g, w, h, l);
      if (g != 7)
        set(x, r, w, v);
      return;
    } else {
      v = alu(x, g, w, l, h);
      if (g == 7)
        return;
    }
    if (reg)
      set(x, k, w, v);
    else
      writem(x, a, w, v);
    return;
  }
  u16 ds = x->s[over < 0 ? DS : over];
  switch (o) {

  case 0x27:
  case 0x2f: {
    int old = (u8)R[AX], al = old, flags = 0;
    if ((old & 15) > 9 || (F & AF)) {
      flags |= AF;
      al += o == 0x27 ? 6 : -6;
      if (al < 0)
        flags |= CF;
    }
    if (old > 0x99 || (F & CF)) {
      flags |= CF;
      al += o == 0x27 ? 96 : -96;
    }
    set(x, 0, 0, alu(x, 4, 0, al, al));
    F |= flags;
    return;
  }
  case 0x37:
  case 0x3f:
    if ((R[AX] & 15) > 9 || (F & AF)) {
      int dir = o == 0x37 ? 1 : -1;
      set(x, 0, 0, R[AX] + dir * 6);
      R[AX] += dir * 256;
      F |= AF | CF;
    } else
      F &= ~(CF | AF);
    R[AX] &= 0xff0f;
    return;
  case 0x98:
    R[AX] = (int8_t)R[AX];
    return;
  case 0x99:
    R[DX] = (int16_t)R[AX] < 0 ? 65535 : 0;
    return;
  case 0x9a:
    d = imm(x, 1);
    v = imm(x, 1);
    push(x, x->s[CS]);
    push(x, x->ip);
    x->ip = d;
    x->s[CS] = v;
    return;
  case 0x9e:
    F = (F & 0xff00) | ((R[AX] >> 8) & 0xd5) | 2;
    return;
  case 0x9f:
    set(x, 4, 0, F | 2);
    return;
  case 0xa8:
  case 0xa9:
    alu(x, 4, w, R[AX], imm(x, w));
    return;
  case 0xa6:
  case 0xa7:
  case 0xae:
  case 0xaf: {
    if (rep && !R[CX])
      return;
    int delta = F & DF ? -1 - w : 1 + w;
    v = R[AX];
    if (!(o & 8)) {
      v = readm(x, lin(ds, R[SI]), w);
      R[SI] += delta;
    }
    alu(x, 7, w, v, readm(x, lin(x->s[ES], R[DI]), w));
    R[DI] += delta;
    if (rep && --R[CX] && ((rep == 0xf3) == !!(F & ZF)))
      x->ip = x->start;
    return;
  }
  case 0xc2:
  case 0xca:
  case 0xcb:
    d = w ? 0 : imm(x, 1);
    x->ip = pop(x);
    if (o & 8)
      x->s[CS] = pop(x);
    R[SP] += d;
    return;
  case 0xcc:
    irq(x, 3);
    return;
  case 0xce:
    if (F & OF)
      irq(x, 4);
    return;
  case 0xcf:
    x->ip = pop(x);
    x->s[CS] = pop(x);
    F = (pop(x) & 0xfd5) | 2;
    return;
  case 0xd4:
  case 0xd5:
    d = fetch(x);
    v = (u8)R[AX];
    if (o == 0xd4) {
      if (!d) {
        irq(x, 0);
        return;
      }
      R[AX] = (v / d << 8) | (v % d);
    } else
      R[AX] = (u8)(v + (R[AX] >> 8) * d);
    alu(x, 4, 0, R[AX], R[AX]);
    return;
  case 0xd7:
    set(x, 0, 0, M(lin(ds, R[BX] + (u8)R[AX])));
    return;
  case 0xe0:
  case 0xe1:
    d = (int8_t)fetch(x);
    if (--R[CX] && !!(F & ZF) == w)
      x->ip += d;
    return;
  case 0xf5:
    F ^= CF;
    return;
  case 0x90:
  case 0x9b:
    return;
  case 0xfa:
    F &= ~IFL;
    return;
  case 0xfb:
    F |= IFL;
    x->shadow = 1;
    return;
  case 0xfc:
    F &= ~DF;
    return;
  case 0xfd:
    F |= DF;
    return;
  case 0xf8:
    F &= ~CF;
    return;
  case 0xf9:
    F |= CF;
    return;
  case 0xf4:
    x->state = HALTED;
    return;
  case 0x9c:
    push(x, F | 0xf000);
    return;
  case 0x9d:
    F = (pop(x) & 0xfd5) | 2;
    return;
  case 0xa0:
  case 0xa1:
  case 0xa2:
  case 0xa3: {
    u32 a = lin(ds, imm(x, 1));
    if (o & 2)
      writem(x, a, w, R[AX]);
    else
      set(x, 0, w, readm(x, a, w));
    return;
  }
  case 0xa4:
  case 0xa5:
  case 0xaa:
  case 0xab:
  case 0xac:
  case 0xad: {
    int delta = (F & DF) ? -1 - w : 1 + w;
    if (rep && !R[CX])
      return;
    v = R[AX];
    if ((o & 0xfe) != 0xaa) {
      v = readm(x, lin(ds, R[SI]), w);
      R[SI] += delta;
    }
    if ((o & 0xfe) == 0xac)
      set(x, 0, w, v);
    else {
      writem(x, lin(x->s[ES], R[DI]), w, v);
      R[DI] += delta;
    }
    if (rep && --R[CX])
      x->ip = x->start;
    return;
  }
  case 0xc3:
    x->ip = pop(x);
    return;
  case 0xcd:
    v = fetch(x);
    if (x->firmware) {
      irq(x, v);
      return;
    }
    if (!service(x, v))
      goto bad;
    return;
  case 0xe2:
  case 0xe3:
    d = (int8_t)fetch(x);
    if (o == 0xe2 ? --R[CX] != 0 : !R[CX])
      x->ip += d;
    return;
  case 0xe8:
  case 0xe9:
  case 0xeb:
    d = o == 0xeb ? (u16)(int8_t)fetch(x) : imm(x, 1);
    if (o == 0xe8)
      push(x, x->ip);
    x->ip += d;
    return;
  case 0xea:
    d = imm(x, 1);
    x->s[CS] = imm(x, 1);
    x->ip = d;
    return;
  default:
    break;
  }
bad:
  x->state = UNSUPPORTED;
}
