#include "xt.h"
#include <math.h>
#include <string.h>
// Logical stack, synchronous execution. Reject unsupported encodings.
static int push(XT *x, long double v) {
  if (x->depth == 8)
    return 0;
  memmove(x->st + 1, x->st, x->depth++ * sizeof(long double));
  x->st[0] = v;
  return 1;
}
static void pop(XT *x) {
  --x->depth;
  memmove(x->st, x->st + 1, x->depth * sizeof(long double));
}
static void compare(XT *x, long double v) {
  x->status87 &= ~0x4500;
  long double a = x->st[0];
  x->status87 |= (isnan(a) || isnan(v)) ? 0x4500
                 : a < v                ? 0x100
                 : a == v               ? 0x4000
                                        : 0;
}
static long double rounded(XT *x, long double a) {
  switch (x->control >> 10 & 3) {
  case 1:
    return floorl(a);
  case 2:
    return ceill(a);
  case 3:
    return truncl(a);
  default:
    return nearbyintl(a);
  }
}
int esc87(XT *x, int op, int b, u32 a) {
  int i = b & 7, g = b >> 3 & 7;
  long double *s = x->st;
  if (op == 0xdb && b == 0xe3) {
    x->depth = 0;
    x->control = 0x37f;
    x->status87 = 0;
    return 1;
  }
  if (op == 0xd9 && b == 0xe8)
    return push(x, 1);
  if (op == 0xd9 && b == 0xee)
    return push(x, 0);
  if (op == 0xd9 && b == 0xeb)
    return push(x, 3.14159265358979323846L);

  u16 status = (x->status87 & ~0x3800) | (((-x->depth) & 7) << 11);
  if (op == 0xdb && b == 0xe2) {
    x->status87 &= 0x7f00;
    return 1;
  }
  if (op == 0xdb && (b == 0xe0 || b == 0xe1))
    return 1;
  if (op == 0xdf && b == 0xe0) {
    x->r[AX] = status;
    return 1;
  }

  if (b < 192 && !(op & 1)) {
    if (!x->depth)
      return 0;
    int n = op == 0xdc ? 8 : op == 0xde ? 2 : 4;
    uint64_t bits = 0;
    for (int j = 0; j < n; j++)
      bits |= (uint64_t)x->m[(a + j) & 0xfffff] << (8 * j);
    long double v;
    if (op == 0xdc) {
      double d;
      memcpy(&d, &bits, 8);
      v = d;
    } else if (op == 0xd8) {
      float f;
      u32 r = bits;
      memcpy(&f, &r, 4);
      v = f;
    } else
      v = op == 0xde ? (int16_t)bits : (int32_t)bits;
    switch (g) {
    case 0:
      *s += v;
      break;
    case 1:
      *s *= v;
      break;
    case 2:
    case 3:
      compare(x, v);
      if (g == 3)
        pop(x);
      break;
    case 4:
      *s -= v;
      break;
    case 5:
      *s = v - *s;
      break;
    case 6:
      if (!v)
        return 0;
      *s /= v;
      break;
    case 7:
      if (!*s)
        return 0;
      *s = v / *s;
      break;
    }
    return 1;
  }
  if (op == 0xdb && b < 192 && (g == 5 || g == 7) &&
      sizeof(long double) >= 10) {
    long double t = 0;
    if (g == 5) {
      for (int j = 0; j < 10; j++)
        ((u8 *)&t)[j] = x->m[(a + j) & 0xfffff];
      return push(x, t);
    }
    if (!x->depth)
      return 0;
    for (int j = 0; j < 10; j++) {
      u32 d = (a + j) & 0xfffff;
      if (d < 0xf8000)
        x->m[d] = ((u8 *)s)[j];
    }
    pop(x);
    return 1;
  }
  if (b < 192) {
    int size = op == 0xdf   ? 2
               : op == 0xdb ? 4
               : op == 0xd9 ? 4
               : op == 0xdd ? 8
                            : 0;
    if (op == 0xdf && (g == 5 || g == 7))
      size = 8;
    if (!size)
      return 0;
    if (op == 0xd9 && (g == 5 || g == 7))
      size = 2;
    if (op == 0xdd && g == 7)
      size = 2;
    uint64_t raw = 0;
    for (int j = 0; j < size; j++)
      raw |= (uint64_t)x->m[(a + j) & 0xfffff] << (8 * j);
    if (op == 0xdf && g == 5)
      return push(x, (int64_t)raw);
    if (op == 0xdf && g == 7 && x->depth) {
      long double v = rounded(x, *s);
      if (!(v >= -0x1p63L && v < 0x1p63L)) {
        x->status87 |= 1;
        raw = UINT64_C(1) << 63;
      } else
        raw = (int64_t)v;
      pop(x);
    } else if (op == 0xd9 && g == 5) {
      x->control = raw;
      return 1;
    } else if (g == 7 && (op == 0xdd || op == 0xd9))
      raw = op == 0xdd ? status : x->control;
    else if (g == 0) {
      if (op == 0xdf)
        return push(x, (int16_t)raw);
      if (op == 0xdb)
        return push(x, (int32_t)raw);
      if (op == 0xd9) {
        float f;
        u32 r = raw;
        memcpy(&f, &r, 4);
        return push(x, f);
      }
      double d;
      memcpy(&d, &raw, 8);
      return push(x, d);
    } else if ((g == 2 || g == 3) && x->depth) {
      if (op == 0xd9) {
        float f = *s;
        u32 r;
        memcpy(&r, &f, 4);
        raw = r;
      } else if (op == 0xdd) {
        double d = *s;
        memcpy(&raw, &d, 8);
      } else {
        long double v = rounded(x, *s);
        long double lim = size == 2 ? 32768.L : 2147483648.L;
        if (!(v >= -lim && v < lim)) {
          x->status87 |= 1;
          v = -lim;
        }
        raw = (int32_t)v;
      }
      if (g == 3)
        pop(x);
    } else
      return 0;
    for (int j = 0; j < size; j++) {
      u32 dest = (a + j) & 0xfffff;
      if (!x->firmware || dest < 0xf8000)
        x->m[dest] = raw >> (8 * j);
    }
    return 1;
  }
  if (op == 0xd9 && b == 0xe5) {
    int cls = !x->depth                        ? 0x4100
              : isnan(*s)                      ? 0x100
              : isinf(*s)                      ? 0x500
              : *s == 0                        ? 0x4000
              : fpclassify(*s) == FP_SUBNORMAL ? 0x4400
                                               : 0x400;
    x->status87 =
        (x->status87 & ~0x4700) | cls | ((x->depth && signbit(*s)) ? 512 : 0);
    return 1;
  }
  if (!x->depth)
    return 0;
  if (op == 0xd9 && b == 0xe0) {
    *s = -*s;
    return 1;
  }
  if (op == 0xd9 && b == 0xe1) {
    *s = fabsl(*s);
    return 1;
  }
  if (op == 0xd9 && b == 0xfa && *s >= 0) {
    *s = sqrtl(*s);
    return 1;
  }

  if (op == 0xd9) {
    switch (b) {
    case 0xe4:
      compare(x, 0);
      return 1;
    case 0xfc:
      *s = rounded(x, *s);
      return 1;
    case 0xf0:
      *s = exp2l(*s) - 1;
      return 1;
    case 0xf1:
    case 0xf9:
      if (x->depth < 2)
        return 0;
      s[1] *= log2l(*s + (b == 0xf9));
      pop(x);
      return 1;
    case 0xf2:
      if (x->depth == 8)
        return 0;
      *s = tanl(*s);
      return push(x, 1);
    case 0xf3:
      if (x->depth < 2)
        return 0;
      s[1] = atan2l(s[1], s[0]);
      pop(x);
      return 1;
    case 0xfd:
      if (x->depth < 2)
        return 0;
      *s *= exp2l(truncl(s[1]));
      return 1;
    case 0xf8:
      if (x->depth < 2 || !s[1])
        return 0;
      {
        long double q = truncl(*s / s[1]);
        int bits = isfinite(q) ? (int)fmodl(fabsl(q), 8) : 0;
        x->status87 = (x->status87 & ~0x4700) | ((bits & 4) << 6) |
                      ((bits & 2) << 13) | ((bits & 1) << 9);
        *s = fmodl(*s, s[1]);
      }
      return 1;
    }
  }
  if (op == 0xde && b == 0xd9 && x->depth >= 2) {
    compare(x, s[1]);
    pop(x);
    pop(x);
    return 1;
  }
  if (i >= x->depth)
    return 0;
  if (op == 0xd9 && g == 0)
    return push(x, s[i]);
  if (op == 0xd9 && g == 1) {
    long double t = *s;
    *s = s[i];
    s[i] = t;
    return 1;
  }
  if (op == 0xdd && (g == 2 || g == 3)) {
    s[i] = s[0];
    if (g == 3)
      pop(x);
    return 1;
  }
  if (op == 0xd8 && (g == 2 || g == 3)) {
    compare(x, s[i]);
    if (g == 3)
      pop(x);
    return 1;
  }
  if (op != 0xdc && op != 0xd8 && op != 0xde)
    return 0;
  long double a0 = s[0], ai = s[i], v;
  switch (g) {
  case 0:
    v = a0 + ai;
    break;
  case 1:
    v = a0 * ai;
    break;
  case 4:
    v = a0 - ai;
    break;
  case 5:
    v = ai - a0;
    break;
  case 6:
    if (!ai)
      return 0;
    v = a0 / ai;
    break;
  case 7:
    if (!a0)
      return 0;
    v = ai / a0;
    break;
  default:
    return 0;
  }
  s[op != 0xd8 ? i : 0] = v;
  if (op == 0xde)
    pop(x);
  return 1;
}
