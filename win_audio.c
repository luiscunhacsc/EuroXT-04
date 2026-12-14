#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "xt.h"
#include <mmsystem.h>
enum { BUFFERS = 16, SAMPLES = 1024 };
static HWAVEOUT device;
static WAVEHDR headers[BUFFERS];
static int16_t blocks[BUFFERS][SAMPLES];
int sound_open(void) {
  WAVEFORMATEX fmt = {WAVE_FORMAT_PCM, 1, SAMPLE_HZ, SAMPLE_HZ * 2, 2, 16, 0};
  return waveOutOpen(&device, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) ==
         MMSYSERR_NOERROR;
}
void sound_reset(void) {
  if (!device)
    return;
  waveOutReset(device);
  for (int i = 0; i < BUFFERS; i++)
    if (headers[i].dwFlags & WHDR_PREPARED)
      waveOutUnprepareHeader(device, headers + i, sizeof(WAVEHDR));
}
void sound_close(void) {
  if (!device)
    return;
  sound_reset();
  waveOutClose(device);
  device = NULL;
}
void sound_send(XT *x, int enabled) {
  if (!device || !enabled) {
    x->pcm_count = 0;
    return;
  }
  for (int i = 0; i < BUFFERS && x->pcm_count; i++) {
    WAVEHDR *h = headers + i;
    if (h->dwFlags & WHDR_INQUEUE)
      continue;
    if ((h->dwFlags & WHDR_PREPARED) &&
        waveOutUnprepareHeader(device, h, sizeof *h))
      continue;
    ZeroMemory(h, sizeof *h);
    h->lpData = (LPSTR)blocks[i];
    h->dwBufferLength = 2 * sound_take(x, blocks[i], SAMPLES);
    if (!waveOutPrepareHeader(device, h, sizeof *h))
      waveOutWrite(device, h, sizeof *h);
  }
}
