#include "xt.h"
// Optional estimated timing profile. Prefetched bytes retain their value
// across stores. A control transfer discards speculative bytes.
u8 queued(XT *x) {
  x->decoded++;
  u8 v;
  if (x->qlen) {
    v = x->queue[x->qhead];
    x->qhead = (x->qhead + 1) & 3;
    x->qlen--;
    x->hits++;
  } else {
    v = x->m[((x->s[CS] << 4) + x->ip) & 0xfffff];
    x->cycles += 4 - x->phase4;
    x->phase4 = 0;
  }
  x->ip++;
  return v;
}
static unsigned cost(const XT *x, int branch) {
  int op = x->opcode;
  if ((op >= 0x70 && op <= 0x7f) || (op >= 0xe0 && op <= 0xe3))
    return branch ? 16 : 4;
  if (op == 0xf6 || op == 0xf7) {
    int r = x->modrm >> 3 & 7;
    if (r >= 4)
      return (op & 1) ? (r >= 6 ? 162 : 127) : (r >= 6 ? 86 : 74);
  }
  if (op >= 0xd0 && op <= 0xd3)
    return (op & 2) ? 8 + 4 * x->oldcl : 2;
  if (op >= 0xd8 && op <= 0xdf)
    return 12;
  if (op >= 0xa4 && op <= 0xaf && op != 0xa8 && op != 0xa9)
    return op < 0xa8 ? 18 : 12;
  if (op >= 0xb0 && op <= 0xbf)
    return 4;
  if (op >= 0x40 && op <= 0x4f)
    return 3;
  if (op >= 0x50 && op <= 0x5f)
    return op < 0x58 ? 15 : 12;
  if (op == 0xcc || op == 0xcd)
    return 52;
  if (op == 0xcf)
    return 44;
  if (op == 0xe8 || op == 0x9a)
    return op == 0xe8 ? 23 : 36;
  if (branch)
    return 15;
  if ((op >= 0xe4 && op <= 0xe7) || (op >= 0xec && op <= 0xef))
    return (op & 1) ? 14 : 10;
  if (x->bus)
    return 5 + 4 * x->bus;
  return op == 0x90 ? 3 : op >= 0xf8 ? 2 : 4;
}
void timed_step(XT *x) {
  u16 cs = x->s[CS];
  x->decoded = x->bus = 0;
  x->oldcl = x->r[CX];
  step(x);
  int o = x->opcode;
  int transfer =
      x->ip != (u16)(x->start + x->decoded) || x->s[CS] != cs ||
      (o >= 0xe8 && o <= 0xeb) || o == 0x9a || o == 0xc3 || o == 0xcb ||
      o == 0xcf ||
      (o == 0xff && ((x->modrm >> 3) & 7) >= 2 && ((x->modrm >> 3) & 7) <= 5);
  if (transfer) {
    x->qlen = x->phase4 = 0;
    x->flushes++;
  }
  int n = cost(x, transfer), busy = x->bus * 4;
  if (n < busy)
    n = busy;
  x->cycles += n;
  // Approximate overlap of the execution unit with byte fetches on an 8-bit
  // bus.
  int free_time = n - busy + x->phase4;
  while (free_time >= 4 && x->qlen < 4) {
    u16 off = x->ip + x->qlen;
    x->queue[(x->qhead + x->qlen) & 3] =
        x->m[((x->s[CS] << 4) + off) & 0xfffff];
    x->qlen++;
    free_time -= 4;
  }
  x->phase4 = x->qlen == 4 ? 0 : free_time;
}
