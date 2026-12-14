#include "xt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static XT x;
static u8 rom[32768], a[737280], hd[21411840];
static char s[2001];
static void load(const char *name, u8 *p, size_t n) {
  FILE *f = fopen(name, "rb");
  if (!f || fread(p, 1, n, f) != n || fgetc(f) != EOF) {
    fprintf(stderr, "Invalid %s\n", name);
    exit(1);
  }
  fclose(f);
}
static void tap(u8 code) {
  scan(&x, code);
  scan(&x, code | 128);
  session(&x, 30000);
}
static void type(const char *text) {
  const char *map =
      "..1234567890-=.\tqwertyuiop[]\n.asdfghjkl;'...zxcvbnm,./... ";
  for (; *text; text++) {
    const char *p = strchr(map, *text);
    if (*text == ':') {
      scan(&x, 42);
      tap(39);
      scan(&x, 170);
    } else if (*text == '>') {
      scan(&x, 42);
      tap(52);
      scan(&x, 170);
    } else if (*text == '.')
      tap(52);
    else if (p)
      tap(p - map);
    else
      exit(2);
  }
  session(&x, 350000);
}
static void dump(void) {
  printf("mode=%d page=%d modeports=%x %x cfg=%x\n", x.m[0x449], x.m[0x462],
         x.ports[0x3d8], x.ports[0x3b8], x.ports[0x3bf]);
  screen_text(&x, s);
  for (int j = 0; j < 25; j++)
    printf("%.80s\n", s + j * 80);
  printf("state=%d %04x:%04x op=%02x steps=%llu reads=%u writes=%u irq1=%u\n",
         x.state, x.s[CS], x.start, x.opcode, (unsigned long long)x.steps,
         x.reads, x.writes, x.irq[1]);
}
static void expect(const char *word) {
  for (int i = 0; i < 180; i++) {
    session(&x, 100000);
    screen_text(&x, s);
    if (strstr(s, word)) {
      printf("OK %s (%llu)\n", word, (unsigned long long)x.steps);
      return;
    }
    if (x.state == UNSUPPORTED)
      break;
  }
  dump();
  fprintf(stderr, "Missing %s\n", word);
  exit(1);
}
int main(int argc, char **argv) {
  load("bios.bin", rom, sizeof rom);
  load("a.img", a, sizeof a);
  for (int m = 0; m < 2; m++) {
    printf("%s\n", m ? "Hercules" : "CGA");
    power(&x, rom, a, sizeof a, NULL, m);
    step(&x);
    if (x.s[CS] != 0xf000 || x.ip != 0xe05b)
      return 3;
    expect("sector 2 read OK");
    type("luis");
    expect("> luis");
    load("hdtest.img", hd, sizeof hd);
    power(&x, rom, NULL, 0, hd, m);
    expect("HD20 SECTOR 2 OK");
    load("biblioteca.img", hd, sizeof hd);
    power(&x, rom, NULL, 0, hd, m);
    clock_t t = clock();
    for (int j = 0; j < 45 && !x.realtime; j++)
      slice(&x, 1, 1, 16);
    if (!x.realtime)
      return 6;
    if (getenv("EUROXT_PCM") && !m) {
      FILE *f = fopen("POST.raw", "wb");
      if (!f)
        return 19;
      fwrite(x.pcm, 2, x.pcm_count, f);
      fclose(f);
    }
    unsigned prev = x.pulses;
    printf("POST PIT divisor %u, %u samples\n", x.last_divisor, x.tone_samples);
    if (!x.tone_samples || x.last_divisor != 1331 || x.rtc[11] >> 6 != 2)
      return 14;
    for (int j = 0; j < 100; j++)
      slice(&x, 1, 1, 10);
    if (!x.hits || x.cycles < 9540000 || x.cycles > 9542000)
      return 9;
    printf("cycles=%llu queue hits=%llu\n", (unsigned long long)x.cycles,
           (unsigned long long)x.hits);
    if (x.pulses - prev < 18 || x.pulses - prev > 19)
      return 7;
    x.realtime = 0;
    expect("C:\\>");
    printf("CPU boot + pace test %.3fs\n",
           (double)(clock() - t) / CLOCKS_PER_SEC);
    if (argc > 1) {
      if (!strcmp(argv[1], "sky c") && m)
        continue;
      if (!strcmp(argv[1], "sky h") && !m)
        continue;
      type(argv[1]);
      tap(28);
      static u32 pixels[720 * 350];
      static u8 font[8192];
      load("crt/EuroXT_Caracteres.rom", font, sizeof font);
      for (int j = 0; j < 2200; j++) {
        x.realtime = 1;
        slice(&x, 1, 1, 16);
      }
      int w, h;
      raster(&x, font, pixels, &w, &h, 1);
      int lit = 0;
      for (int j = 0; j < w * h; j++)
        lit += pixels[j] != pixels[0];
      printf("raster=%dx%d variation=%d\n", w, h, lit);
      if (x.state == UNSUPPORTED) {
        dump();
        return 8;
      }
      screen_text(&x, s);
      if (lit < 500 || (!strcmp(argv[1], "sky c") && (w != 640 || h != 200)) ||
          (!strcmp(argv[1], "sky h") && (w != 720 || h != 348)) ||
          (!strcmp(argv[1], "works") && !strstr(s, "Microsoft (R) Works")) ||
          (!strcmp(argv[1], "derive") && !strstr(s, "Derive Algebra")) ||
          (!strcmp(argv[1], "qbasic") && !strstr(s, "Welcome to MS-DOS"))) {
        dump();
        return 11;
      }
      dump();
      continue;
    }
    if (!x.bat || x.auto_f1 || !(x.m[0x410] & 2) ||
        strstr(s, "keyboard error")) {
      dump();
      return 10;
    }
    puts("OK keyboard BAT, no F1, BIOS detects 8087");
    type("test87\n");
    expect("8087 OK");
    static u8 media[737280];
    load("Demo1.img", media, sizeof media);
    if (!mount_a(&x, media, sizeof media))
      return 20;
    type("type a:ola.txt\n");
    expect("COIMBRA - Drive A OK");
    if (!mount_a(&x, NULL, 0))
      return 21;
    load("Demo2.img", media, sizeof media);
    if (!mount_a(&x, media, sizeof media))
      return 22;
    type("type a:ola.txt\n");
    expect("SCHNEIDER - Drive A OK");
    if (!mount_a(&x, NULL, 0))
      return 23;
    type("echo euroxt>check.txt\n");
    if (!x.writes) {
      dump();
      return 4;
    }
    power(&x, rom, NULL, 0, hd, m);
    expect("C:\\>");
    type("type check.txt\n");
    expect("euroxt");
    setup(&x);
    expect("SETUP Ver 1.40");
    expect("9.54 MHz");
    for (int i = 0; i < 7; i++)
      tap(0x50);
    tap(0x51);
    expect("7.15 MHz");
    tap(0x51);
    expect("4.77 MHz");
    tap(0x49);
    expect("7.15 MHz");
    tap(0x49);
    expect("9.54 MHz");
    tap(28);
    session(&x, 300000);
    if ((x.rtc[11] >> 6) != 2) {
      dump();
      return 5;
    }
    puts("OK SETUP RAM");
    power(&x, rom, NULL, 0, hd, m);
    x.coprocessor = 0;
    expect("C:\\>");
    type("test87\n");
    expect("8087 absent");
  }
}
