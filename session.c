#include "xt.h"
#include <string.h>
void screen_text(const XT *x, char *s) {
  int page = x->m[0x44e] | x->m[0x44f] << 8;
  if (page > 0x3000)
    page = 0;
  for (int i = 0; i < 2000; i++) {
    int c = x->m[(x->mono ? 0xb0000 : 0xb8000) + page + i * 2];
    s[i] = c >= 32 && c < 127 ? c : 32;
  }
  s[2000] = 0;
}
void setup(XT *x) {
  const u8 codes[] = {56, 29, 1, 129, 157, 184};
  for (int i = 0; i < 6; i++)
    scan(x, codes[i]);
}
void session(XT *x, int count) {
  advance(x, count);
  if (!x->booted && !x->auto_f1) {
    char s[2001];
    screen_text(x, s);
    if (strstr(s, "press function key F1")) {
      scan(x, 59);
      scan(x, 187);
      x->auto_f1 = 1;
    }
  }
}

void slice(XT *x, int dos, int limited, unsigned dt) {
  if (!x->realtime) {
    session(x, 500000);
    if (x->booted) {
      char s[2001];
      screen_text(x, s);
      if (!dos || strstr(s, "C:\\>") || x->steps > 18000000)
        x->realtime = 1;
    }
  } else {
    int speed = x->rtc[11] >> 6;
    if (speed > 2)
      speed = 0;
    if (!dt)
      return;
    if (!x->was_timed || !limited)
      x->remainder = 0;
    if (limited) {
      static const unsigned khz[] = {4770, 7150, 9540};
      if (!x->was_timed) {
        x->qlen = x->phase4 = 0;
        x->target = x->cycles;
      }
      x->timed = 1;
      x->clock_num = PIT_HZ;
      x->clock_den = khz[speed] * 1000;
      x->target += (uint64_t)dt * khz[speed];
      if (x->cycles < x->target)
        session(x, 1000000);
      x->timed = 0;
      x->was_timed = 1;
    } else {
      x->was_timed = 0;
      x->clock_num = (uint64_t)dt * PIT_HZ;
      x->clock_den = 400000000;
      session(x, 400000);
    }
  }
}
