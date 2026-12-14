#include "xt.h"
// Models binary PIT channels with a shared input clock. All phase positions
// are in PIT ticks, independent of the display refresh and audio buffers.
static u32 period(const Channel *c) { return c->reload ? c->reload : 65536; }
static int output(const Channel *c) {
  if (!c->running)
    return c->mode != 0;
  u32 n = period(c);
  switch (c->mode) {
  case 0:
  case 1:
    return c->pos >= n;
  case 2:
    return c->pos + 1 != n;
  case 3:
    return c->pos < (n + 1) / 2;
  default:
    return c->pos != n;
  }
}
static u16 counter(Channel *c) {
  u32 n = period(c), i = c->pos;
  if (c->mode == 3) {
    if (i >= (n + 1) / 2)
      return (n & ~1u) - 2 * (i - (n + 1) / 2);
    return n - 2 * i + ((n & 1) && i ? 1 : 0);
  }
  return n - i;
}
void pit_init(XT *x) {
  for (int i = 0; i < 3; i++) {
    Channel *c = x->ch + i;
    c->access = 3;
    c->mode = 3;
    c->running = i != 2;
  }
}
void pit_write(XT *x, int reg, u8 v) {
  if (reg == 3) {
    int k = v >> 6;
    if (k == 3)
      return;
    Channel *c = x->ch + k;
    int fmt = (v >> 4) & 3;
    if (!fmt) {
      if (!c->latched) {
        c->saved = counter(c);
        c->latched = 1;
        c->hi_read = 0;
      }
      return;
    }
    c->access = fmt;
    c->mode = (v >> 1) & 7;
    if (c->mode > 5)
      c->mode -= 4;
    c->hi_read = c->hi_write = c->latched = c->running = 0;
    c->pos = 0;
    return;
  }
  Channel *c = x->ch + reg;
  if (c->access == 3 && !c->hi_write) {
    c->lo = v;
    c->hi_write = 1;
    return;
  }
  c->reload = c->access == 1 ? v : c->access == 2 ? v << 8 : c->lo | (v << 8);
  c->hi_write = 0;
  c->pos = 0;
  c->running = 1;
}
u8 pit_read(XT *x, int k) {
  Channel *c = x->ch + k;
  u16 n = c->latched ? c->saved : counter(c);
  int high = c->access == 2 || (c->access == 3 && c->hi_read);
  if (c->access == 3)
    c->hi_read ^= 1;
  if (!c->hi_read)
    c->latched = 0;
  return high ? n >> 8 : n;
}
int pit_out2(const XT *x) { return output(&x->ch[2]); }
void pit_gate(XT *x, u8 old, u8 v) {
  if ((v & 1) && !(old & 1) && x->ch[2].mode != 0)
    x->ch[2].pos = 0;
}
static void tick(XT *x, int k, u32 count) {
  Channel *c = x->ch + k;
  if (!c->running)
    return;
  u32 n = period(c), p = c->pos + count;
  if (c->mode == 2 || c->mode == 3) {
    if (p >= n) {
      if (!k) {
        x->pending |= 1;
        x->pulses += p / n;
      }
      p %= n;
    }
  } else {
    u32 end = n + (c->mode >= 4);
    if (p >= end) {
      if (!k && c->pos < end) {
        x->pending |= 1;
        x->pulses++;
      }
      p = end;
    }
  }
  c->pos = p;
}
void pit_clock(XT *x, u32 ticks) {
  if (!ticks)
    return;
  x->pit_time += ticks;
  tick(x, 0, ticks);
  tick(x, 1, ticks);
  int gate = x->ports[0x61] & 1, enable = x->ports[0x61] & 2;
  if (!enable && !x->realtime) {
    if (gate)
      tick(x, 2, ticks);
    return;
  }
  // The PC speaker is connected to bit 1. Bit 0 gates channel 2.
  while (ticks) {
    u32 span = (PIT_HZ - x->sample_phase + SAMPLE_HZ - 1) / SAMPLE_HZ;
    if (span > ticks)
      span = ticks;
    if (gate)
      tick(x, 2, span);
    x->sample_phase += span * SAMPLE_HZ;
    ticks -= span;
    if (x->sample_phase >= PIT_HZ) {
      x->sample_phase -= PIT_HZ;
      int value = (enable && gate) ? (pit_out2(x) ? 4400 : -4400) : 0;
      if (value) {
        x->tone_samples++;
        x->last_divisor = period(&x->ch[2]);
      }
      if (x->pcm_count < PCM_CAP)
        x->pcm[(x->pcm_head + x->pcm_count++) % PCM_CAP] = value;
    }
  }
}
unsigned sound_take(XT *x, int16_t *buf, unsigned n) {
  if (n > x->pcm_count)
    n = x->pcm_count;
  for (unsigned i = 0; i < n; i++)
    buf[i] = x->pcm[(x->pcm_head + i) % PCM_CAP];
  x->pcm_head = (x->pcm_head + n) % PCM_CAP;
  x->pcm_count -= n;
  return n;
}
void pit_sync(XT *x) {
  uint64_t now = x->timed ? x->cycles : x->ticks;
  uint64_t elapsed = now - x->sync_at;
  x->sync_at = now;
  if (!x->clock_den)
    return;
  uint64_t q = x->remainder + elapsed * x->clock_num;
  x->remainder = q % x->clock_den;
  pit_clock(x, q / x->clock_den);
}
