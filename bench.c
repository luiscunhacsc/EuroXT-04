#include "xt.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
// Compare ROM and HD20 through first appearance of the same text.
static XT x;
static u8 rom[32768], hd[21411840];
int main(void) {
  FILE *f = fopen("bios.bin", "rb");
  if (!f || fread(rom, 1, sizeof rom, f) != sizeof rom)
    return 1;
  fclose(f);
  f = fopen("hdtest.img", "rb");
  if (!f || fread(hd, 1, sizeof hd, f) != sizeof hd)
    return 1;
  fclose(f);
  for (int j = 0; j < 5; j++) {
    char s[2001];
    struct timespec t, u;
    timespec_get(&t, TIME_UTC);
    power(&x, rom, NULL, 0, hd, 1);
    do {
      session(&x, 25000);
      screen_text(&x, s);
      if (x.state == UNSUPPORTED || x.ticks > 15000000)
        return 2;
    } while (!strstr(s, "HD20 SECTOR 2 OK"));
    timespec_get(&u, TIME_UTC);
    printf("C %.6f s, %llu steps\n",
           u.tv_sec - t.tv_sec + (u.tv_nsec - t.tv_nsec) * 1e-9,
           (unsigned long long)x.steps);
  }
}
