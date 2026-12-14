#ifdef NDEBUG
#undef NDEBUG
#endif
#include "xt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
static XT x;
static u32 rgb[720 * 350];
static u8 font[8192];
static u8 disk[737280];
static size_t load(const char *name, u8 *p, size_t n) {
  FILE *f = fopen(name, "rb");
  assert(f);
  size_t got = fread(p, 1, n, f);
  fclose(f);
  return got;
}
static void run(int n) {
  while (n-- && x.state == RUN)
    step(&x);
  if (x.state == UNSUPPORTED)
    printf("Stop %04x op %02x\n", x.start, x.opcode);
  assert(x.state != UNSUPPORTED);
}
static void screen(const char *expected) {
  char s[2001] = {0};
  for (int i = 0; i < 2000; i++)
    s[i] = x.m[0xb8000 + 2 * i];
  assert(strstr(s, expected));
  printf("OK  %s\n", expected);
}
// Independent byte arithmetic oracle. Cover all inputs, including carry.
static void arithmetic(void) {
  for (int g = 0; g < 8; g++)
    for (int a = 0; a < 256; a++)
      for (int b = 0; b < 256; b++)
        for (int carry = 0; carry < 2; carry++) {
          x.ip = 0;
          x.f = 2 | carry;
          x.r[AX] = a;
          x.m[0] = g * 8 + 4;
          x.m[1] = b;
          int k = (g == 2 || g == 3) ? carry : 0,
              sub = g == 3 || g == 5 || g == 7;
          int total = sub ? a - b - k : a + b + k;
          int signed_total =
              sub ? (int8_t)a - (int8_t)b - k : (int8_t)a + (int8_t)b + k;
          int logical = g == 1 || g == 4 || g == 6;
          u8 v = g == 1 ? a | b : g == 4 ? a & b : g == 6 ? a ^ b : total;
          int parity = 1;
          for (int j = 0; j < 8; j++)
            parity ^= (v >> j) & 1;
          int flags = 2 | parity * 4 | (!v) * 64 | (v & 128);
          if (!logical) {
            if (total < 0 || total > 255)
              flags |= 1;
            if (signed_total < -128 || signed_total > 127)
              flags |= 2048;
            if (sub ? (a & 15) < (b & 15) + k : (a & 15) + (b & 15) + k > 15)
              flags |= 16;
          }
          step(&x);
          assert(x.r[AX] == (g == 7 ? a : v) && x.ip == 2 && x.state == RUN);
          assert((x.f & (logical ? 0xfef : 0xfff)) == flags);
        }
  puts("OK  1048576 ALU cases");
}

static void timing_tests(void) {
  memset(&x, 0, sizeof x);
  x.timed = 1;
  // A zero displacement jump flushes even with the same next address.
  x.m[0] = 0xeb;
  x.m[1] = 0;
  x.m[2] = 0x90;
  x.m[3] = 0xeb;
  x.m[4] = 0;
  timed_step(&x);
  assert(x.qlen == 3 && x.flushes == 1);
  x.m[2] = 0xf4;
  timed_step(&x);
  assert(x.state == RUN && x.opcode == 0x90 && x.hits == 1);
  x.m[5] = 0xf4;
  timed_step(&x);
  timed_step(&x);
  assert(x.state == HALTED && x.flushes == 2);
  puts("OK  FIFO, retained code and branch flush");
  for (int speed = 0; speed < 3; speed++) {
    memset(&x, 0, sizeof x);
    x.realtime = 1;
    x.rtc[11] = speed << 6;
    x.m[0] = 0x90;
    x.m[1] = 0xeb;
    x.m[2] = 0xfd;
    for (int i = 0; i < 100; i++)
      slice(&x, 1, 1, 10);
    unsigned goal = (unsigned[]){4770000, 7150000, 9540000}[speed];
    assert(x.cycles >= goal && x.cycles - goal < 40 && x.qlen <= 4);
    printf("OK  %u cycles target: %llu simulated\n", goal,
           (unsigned long long)x.cycles);
  }
  memset(&x, 0, sizeof x);
  x.depth = 2;
  x.st[0] = 17;
  x.st[1] = 5;
  x.status87 = 0x400;
  assert(esc87(&x, 0xd9, 0xf8, 0) && x.st[0] == 2 && !(x.status87 & 0x400));
  puts("OK  FPREM and C2");
  memset(&x, 0, sizeof x);
}

static void timer_tests(void) {
  memset(&x, 0, sizeof x);
  pit_init(&x);
  pit_write(&x, 3, 0x34);
  pit_write(&x, 0, 0x34);
  pit_write(&x, 0, 0x12);
  pit_clock(&x, 0x34);
  pit_write(&x, 3, 0);
  assert(pit_read(&x, 0) == 0);
  pit_clock(&x, 0x101);
  assert(pit_read(&x, 0) == 0x12);
  pit_clock(&x, 0x10ff);
  assert(x.pending == 1 && x.pulses == 1);
  pit_write(&x, 3, 0x36);
  pit_write(&x, 0, 0);
  pit_write(&x, 0, 0);
  pit_clock(&x, 65535);
  assert(x.pulses == 1);
  pit_clock(&x, 1);
  assert(x.pulses == 2);
  pit_write(&x, 3, 0xb6);
  pit_write(&x, 2, 0x33);
  pit_write(&x, 2, 5);
  out8(&x, 97, 3);
  pit_clock(&x, PIT_HZ / 4);
  static int16_t samples[PCM_CAP];
  unsigned count = sound_take(&x, samples, PCM_CAP);
  assert(count == 11024 || count == 11025);
  int rises = 0;
  for (unsigned i = 1; i < count; i++)
    rises += samples[i] > 0 && samples[i - 1] < 0;
  assert(rises >= 223 && rises <= 225);
  out8(&x, 97, 0);
  pit_clock(&x, 119318);
  assert(!x.pcm_count);
  puts("OK  PIT latch, IRQ0, divisor 65536, 896 Hz tone, speaker off");
  memset(&x, 0, sizeof x);
}

int main(void) {
  timer_tests();
  timing_tests();
  arithmetic();
  int w, h;
  assert(load("crt/EuroXT_Caracteres.rom", font, sizeof font) == 8192);
  size_t n = load("a.img", disk, sizeof disk);
  boot(&x, disk, n, 0, 0);
  run(10000);
  assert(x.state == KEY);
  screen("640 KiB");
  for (int m = 0; m < 2; m++) {
    x.mono = m;
    raster(&x, font, rgb, &w, &h, 0);
    assert(w == (m ? 720 : 640) && h == (m ? 350 : 200));
    int lit = 0;
    for (int j = 0; j < w * h; j++)
      lit += rgb[j] == (m ? 0xffbc59 : 0xd9eaff);
    assert(lit > 500);
    static u32 glass[1440 * 700];
    tube(rgb, w, h, glass, 1);
    int varied = 0;
    for (int k = 0; k < 4 * w * h; k++)
      varied += glass[k] != glass[0];
    assert(varied > 500);
  }
  screen("sector 2 read OK");
  key(&x, 'X');
  run(100);
  screen("> X");
  disk[512] = 0;
  boot(&x, disk, n, 0, 0);
  run(10000);
  screen("sector 2 read FAILED");
  n = load("hd.bin", disk, sizeof disk);
  boot(&x, disk, n, 1, 1);
  run(6000);
  screen("HD20 SECTOR 2 OK");
  memset(disk, 0, sizeof disk);
  assert(load("mbr_hd20.bin", disk, 446) == 446);
  disk[510] = 85;
  disk[511] = 170;
  load("math.bin", disk + 17 * 512, 512);
  boot(&x, disk, 18 * 512, 1, 0);
  run(5000);
  assert(x.state == HALTED && x.m[0x500] == 42 && x.depth == 0);
  screen("6 x 7 = 42");
  load("video_test.bin", disk, 512);
  for (int m = 0; m < 2; m++) {
    boot(&x, disk, 512, 0, m);
    run(40000);
    assert(x.graphics == 1 + m);
    int a = m ? 0xb0000 : 0xb8000;
    for (int i = 0; i < (m ? 32768 : 16384); i++)
      assert(x.m[a + i] == (m ? 0xa5 : 0x1b));
    raster(&x, font, rgb, &w, &h, 0);
    assert(w == (m ? 720 : 320) && h == (m ? 348 : 200));
    assert(rgb[0] == (m ? 0xffba54 : 0x040d15) &&
           rgb[1] == (m ? 0x160c03 : 0x52e6ea));
    puts(m ? "OK  Hercules" : "OK  CGA");
  }
  disk[0] = 0x60;
  boot(&x, disk, 512, 0, 0);
  step(&x);
  assert(x.state == UNSUPPORTED);

  double times[9];
  for (int j = 0; j < 9; j++) {
    struct timespec begin, end;
    timespec_get(&begin, TIME_UTC);
    boot(&x, disk, 512, 0, 0);
    x.s[CS] = 0xffff;
    x.ip = 0;
    memset(x.m + 0xffff0, 0x90, 8);
    x.m[0xffff8] = 0xeb;
    x.m[0xffff9] = 0xf6;
    run(2000000);
    timespec_get(&end, TIME_UTC);
    assert(x.steps == 2000000 && x.ip == 2);
    double t = end.tv_sec - begin.tv_sec + (end.tv_nsec - begin.tv_nsec) * 1e-9;
    int i = j;
    while (i > 0 && times[i - 1] > t) {
      times[i] = times[i - 1];
      --i;
    }
    times[i] = t;
  }
  printf("8 NOP/JMP 2M median: %.6f s\n", times[4]);
}
