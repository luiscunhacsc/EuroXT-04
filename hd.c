#include "xt.h"
// XT hard disk interface. Transfers access a private in-memory copy only.
static void finish(XT *x, int err) {
  x->herr = err ? 2 : 0;
  if (err)
    x->hsense = err;
  x->phase = 15;
  if (x->hmask & 2) {
    x->hirq = 32;
    x->pending |= 32;
  }
}
void hd_tick(XT *x) {
  if (x->phase != 8)
    return;
  int write = x->hcmd[0] == 10 || x->hcmd[0] == 15;
  if ((x->dmamask & 8) || (x->dmode[3] & 12) != (write ? 8 : 4))
    return;
  while (x->left) {
    u32 address = ((x->ports[130] & 15) << 16) | x->dma[6]++;
    if (write)
      x->hd[x->pos] = x->m[address];
    else if (address < 0xf8000)
      x->m[address] = x->hd[x->pos];
    x->pos++;
    x->left--;
    if (x->dma[7]-- == 0) {
      x->tc |= 8;
      break;
    }
  }
  if (write)
    x->writes++;
  else
    x->reads++;
  finish(x, 0);
}
static void command(XT *x) {
  u8 *c = x->hcmd;
  int op = c[0], head = c[1] & 31, t = ((c[2] & 192) << 2) | c[3],
      s = c[2] & 63;
  if (op == 3) {
    finish(x, 0);
    x->phase = 11;
    x->left = 4;
    return;
  }
  if (op == 12) {
    x->phase = 9;
    x->hn = 0;
    return;
  }
  if (c[1] & 32) {
    finish(x, 4);
    return;
  }
  if (op == 8 || op == 9 || op == 10 || op == 14 || op == 15) {
    x->pos = ((t * 4 + head) * 17 + s) * 512;
    x->left = (c[4] ? c[4] : 256) * 512;
    if (head >= 4 || s >= 17 || x->pos + x->left > 21411840) {
      finish(x, 20);
      return;
    }
    if (op == 9) {
      finish(x, 0);
      return;
    }
    if (x->hmask & 1) {
      x->phase = 8;
      hd_tick(x);
      return;
    }
    if (op == 8 || op == 14) {
      finish(x, 0);
      x->phase = 11;
      return;
    }
  }
  finish(x,
         op == 0 || op == 1 || op == 5 || op == 11 || (op >= 224 && op <= 231)
             ? 0
             : 32);
}
u8 hd_read(XT *x, u16 p) {
  hd_tick(x);
  if (p == 0x322)
    return 240;
  if (p == 0x321)
    return x->phase | x->hirq;
  if (p == 0x320) {
    if (x->phase == 11 && x->left) {
      u8 v = x->hcmd[0] == 3 ? (x->left == 4 ? x->hsense : 0) : x->hd[x->pos++];
      if (!--x->left)
        x->phase = 15;
      return v;
    }
    if (x->phase == 15) {
      x->phase = x->hirq = 0;
      return x->herr;
    }
  }
  return 0;
}
void hd_write(XT *x, u16 p, u8 v) {
  if (p == 0x321 || p == 0x322) {
    x->phase = p == 0x322 ? 13 : 0;
    x->hn = x->hirq = 0;
  } else if (p == 0x323)
    x->hmask = v;
  else if (x->phase == 13) {
    x->hcmd[x->hn++] = v;
    if (x->hn == 6)
      command(x);
  } else if (x->phase == 9 && ++x->hn == 8)
    finish(x, 0);
}
