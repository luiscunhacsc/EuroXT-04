#ifndef XT_H
#define XT_H
#include <stddef.h>
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
enum { AX, CX, DX, BX, SP, BP, SI, DI };
enum { ES, CS, SS, DS };
enum { RUN, KEY, HALTED, UNSUPPORTED };
enum { PIT_HZ = 1193182, SAMPLE_HZ = 44100, PCM_CAP = 32768 };
typedef struct {
  u16 reload, saved;
  u32 pos;
  u8 lo, mode, access, running, latched, hi_read, hi_write;
} Channel;
typedef struct {
  Channel ch[3];
  uint64_t pit_time, sync_at, remainder, clock_num, clock_den;
  u32 pulses, floppy_reads, last_divisor, tone_samples, sample_phase, pcm_count,
      pcm_head;
  int16_t pcm[PCM_CAP];
  u8 queue[4], qlen, qhead, phase4, decoded, modrm, oldcl, timed, was_timed;
  unsigned bus;
  uint64_t cycles, hits, flushes, target;
  u32 inhibit;
  int bat, coprocessor;
  u16 control, status87;
  u32 fpsteps;
  int realtime, firmware, shadow, trap, booted, auto_f1;
  u8 ports[65536], rtc[16], ri, rs, rh, monitor, status, mask, pending, isr,
      base, init, icw, readisr, auto_eoi;
  u8 keys[256], head, tail, latch, ready, flip, dmamask, tc, dmode[4];
  u16 dma[8];
  u8 cmd[10], nc, result[8], nr, sense[16], ns, cyl[4];
  u8 phase, hcmd[8], hn, hirq, herr, hsense, hmask;
  u32 pos, left, reads, writes, ticks, irq[8];
  u8 *hd;
  u16 r[8], s[4], ip, f;
  u8 m[1048576];
  long double st[8];
  int depth, state, cursor, mono, graphics;
  u8 drive, opcode;
  u16 start;
  const u8 *disk;
  size_t bytes;
  uint64_t steps;
} XT;
void pit_init(XT *);
void pit_write(XT *, int, u8);
u8 pit_read(XT *, int);
void pit_clock(XT *, u32);
void pit_sync(XT *);
int pit_out2(const XT *);
void pit_gate(XT *, u8, u8);
unsigned sound_take(XT *, int16_t *, unsigned);
int mount_a(XT *, const u8 *, size_t);
void hd_tick(XT *);
u8 hd_read(XT *, u16);
void hd_write(XT *, u16, u8);
void screen_text(const XT *, char *);
void slice(XT *, int, int, unsigned);
void session(XT *, int);
void setup(XT *);
void power(XT *, const u8 *, const u8 *, size_t, u8 *, int);
void timed_step(XT *);
u8 queued(XT *);
void irq(XT *, u8);
u8 in8(XT *, u16);
void out8(XT *, u16, u8);
void scan(XT *, u8);
void advance(XT *, int);
void boot(XT *, const u8 *, size_t, int, int);
void step(XT *);
void key(XT *, u16);
int esc87(XT *, int, int, u32);
void tube(const u32 *, int, int, u32 *, int);
void raster(const XT *, const u8 *, u32 *, int *, int *, int);
#endif
